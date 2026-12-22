#pragma once

/// @file
/// In-house subset of C++23 `std::expected`.
///
/// The names and semantics below mirror `std::expected` so that a later
/// C++23 migration is an alias change with no call-site edits:
///
///     template <class T, class E = Error>
///     using Expected = std::expected<T, E>;
///     template <class E> using Unexpected = std::unexpected<E>;
///     using std::unexpect_t; using std::unexpect;
///
/// Differences from `std::expected` (all intentional):
/// - No exceptions. Calling value(), operator* or operator-> on
///   an error, or error() on a value, is a precondition violation that
///   CPLOTPLOT_ASSERT reports (file:line on stderr) before std::abort(), in
///   every build. `std::expected::value()` would throw
///   `bad_expected_access` instead, and its other accessors have UB.
///   Accessors are therefore noexcept.
/// - The std class template `std::unexpected<E>` is spelled Unexpected<E>,
///   and unexpected(e) is a factory function returning
///   `Unexpected<std::decay_t<E>>`. `unexpected(e)` call sites stay valid
///   after migration (via CTAD); do not pass explicit template arguments
///   to unexpected(), write `Unexpected<E>{...}` instead.
/// - Expected and Unexpected are `[[nodiscard]]` types, so an ignored
///   result is a compiler warning (an error under -Werror).
/// - Omitted std members: converting construction/assignment from another
///   Expected<U, G>, emplace(), swap(), error_or(), or_else(),
///   transform_error(), and the operator== between Expecteds of different
///   error types. They can be added later without breaking callers.

#include <cplotplot/assert.hpp>
#include <cplotplot/error.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

namespace cplotplot {

template <class E>
class Unexpected;
template <class T, class E>
class Expected;

namespace detail {

template <class>
inline constexpr bool is_unexpected_v = false;
template <class E>
inline constexpr bool is_unexpected_v<Unexpected<E>> = true;

template <class>
inline constexpr bool is_expected_v = false;
template <class T, class E>
inline constexpr bool is_expected_v<Expected<T, E>> = true;

// Valid error type: a non-array, non-cv object type that is not itself an
// Unexpected (as required for std::unexpected).
template <class E>
inline constexpr bool is_valid_error_v =
    std::is_object_v<E> && !std::is_array_v<E> && !std::is_const_v<E> &&
    !std::is_volatile_v<E> && !is_unexpected_v<E>;

}  // namespace detail

/// Tag type selecting the error-constructing overloads of Expected.
struct unexpect_t {
    /// Explicit default constructor, as for std::unexpect_t.
    explicit unexpect_t() = default;
};

/// Tag value selecting the error-constructing overloads of Expected.
inline constexpr unexpect_t unexpect{};

/// Wrapper marking a value as the error of an Expected.
///
/// @tparam E Error type (non-array, non-cv object type).
template <class E>
class [[nodiscard]] Unexpected {
    static_assert(detail::is_valid_error_v<E>,
                  "Unexpected<E>: E must be a non-cv, non-array object "
                  "type and not an Unexpected");

public:
    /// Copy constructor.
    constexpr Unexpected(const Unexpected&) = default;
    /// Move constructor.
    constexpr Unexpected(Unexpected&&) = default;

    /// Construct from an error value.
    /// @param err Value used to construct the error.
    template <class Err = E>
        requires(!std::is_same_v<std::remove_cvref_t<Err>, Unexpected> &&
                 !std::is_same_v<std::remove_cvref_t<Err>, std::in_place_t> &&
                 std::is_constructible_v<E, Err>)
    constexpr explicit Unexpected(Err&& err)
        : error_(std::forward<Err>(err)) {}

    /// Construct the error in place.
    /// @param args Constructor arguments of E.
    template <class... Args>
        requires std::is_constructible_v<E, Args...>
    constexpr explicit Unexpected(std::in_place_t, Args&&... args)
        : error_(std::forward<Args>(args)...) {}

    /// Copy assignment.
    /// @return *this.
    constexpr Unexpected& operator=(const Unexpected&) = default;
    /// Move assignment.
    /// @return *this.
    constexpr Unexpected& operator=(Unexpected&&) = default;

    /// Access the error. @return Reference to the error.
    [[nodiscard]] constexpr E& error() & noexcept { return error_; }
    /// Access the error. @return Reference to the error.
    [[nodiscard]] constexpr const E& error() const& noexcept { return error_; }
    /// Access the error. @return Rvalue reference to the error.
    [[nodiscard]] constexpr E&& error() && noexcept {
        return std::move(error_);
    }
    /// Access the error. @return Rvalue reference to the error.
    [[nodiscard]] constexpr const E&& error() const&& noexcept {
        return std::move(error_);
    }

    /// Compare the wrapped errors.
    /// @param x Left operand.
    /// @param y Right operand.
    /// @return x.error() == y.error().
    template <class E2>
    friend constexpr bool operator==(const Unexpected& x,
                                     const Unexpected<E2>& y) {
        return x.error() == y.error();
    }

private:
    E error_;
};

/// Deduce Unexpected<E> from an error value.
template <class E>
Unexpected(E) -> Unexpected<E>;

/// Wrap an error so it can initialise or be assigned to an Expected.
///
/// @param error Error value (copied or moved into the result).
/// @return Unexpected<std::decay_t<E>> holding @p error.
template <class E>
[[nodiscard]] constexpr Unexpected<std::decay_t<E>> unexpected(E&& error) {
    return Unexpected<std::decay_t<E>>(std::forward<E>(error));
}

/// Either a value of type T or an error of type E (no exceptions).
///
/// Subset of `std::expected<T, E>` with identical names and semantics,
/// except that precondition violations abort (see the file comment).
/// Copyable iff T and E are, movable iff T and E are; works with
/// move-only T. Storage is a `std::variant<T, E>` (alternative 0 = value,
/// 1 = error); like std::expected it never holds neither, except if a
/// constructor throws `std::bad_alloc` mid-assignment, after which the
/// object may only be destroyed or assigned.
///
/// @tparam T Value type (non-reference, non-array object type), or void.
/// @tparam E Error type, Error by default.
template <class T, class E = Error>
class [[nodiscard]] Expected {
    static_assert(std::is_object_v<T> && !std::is_array_v<T>,
                  "Expected<T, E>: T must be void or a non-array object type");
    static_assert(!std::is_same_v<std::remove_cv_t<T>, std::in_place_t> &&
                      !std::is_same_v<std::remove_cv_t<T>, unexpect_t> &&
                      !detail::is_unexpected_v<std::remove_cv_t<T>>,
                  "Expected<T, E>: T must not be a tag or an Unexpected");
    static_assert(detail::is_valid_error_v<E>,
                  "Expected<T, E>: E must be a valid Unexpected error type");

public:
    using value_type = T;                ///< Value type.
    using error_type = E;                ///< Error type.
    using unexpected_type = Unexpected<E>;  ///< Wrapped error type.
    /// The same Expected with another value type.
    template <class U>
    using rebind = Expected<U, E>;

    /// Construct holding a value-initialised T.
    constexpr Expected()
        requires std::is_default_constructible_v<T>
        : storage_(std::in_place_index<0>) {}

    /// Copy constructor (deleted unless T and E are copyable).
    constexpr Expected(const Expected&) = default;
    /// Move constructor (deleted unless T and E are movable).
    constexpr Expected(Expected&&) = default;

    /// Construct holding a value converted from @p v.
    /// @param v Value used to construct T.
    template <class U = T>
        requires(!std::is_same_v<std::remove_cvref_t<U>, std::in_place_t> &&
                 !std::is_same_v<std::remove_cvref_t<U>, Expected> &&
                 !std::is_same_v<std::remove_cvref_t<U>, unexpect_t> &&
                 !detail::is_unexpected_v<std::remove_cvref_t<U>> &&
                 std::is_constructible_v<T, U>)
    constexpr explicit(!std::is_convertible_v<U, T>) Expected(U&& v)
        : storage_(std::in_place_index<0>, std::forward<U>(v)) {}

    /// Construct holding an error copied from @p u.
    /// @param u Wrapped error.
    template <class G>
        requires std::is_constructible_v<E, const G&>
    constexpr explicit(!std::is_convertible_v<const G&, E>)
        Expected(const Unexpected<G>& u)
        : storage_(std::in_place_index<1>, u.error()) {}

    /// Construct holding an error moved from @p u.
    /// @param u Wrapped error.
    template <class G>
        requires std::is_constructible_v<E, G>
    constexpr explicit(!std::is_convertible_v<G, E>)
        Expected(Unexpected<G>&& u)
        : storage_(std::in_place_index<1>, std::move(u).error()) {}

    /// Construct the value in place.
    /// @param args Constructor arguments of T.
    template <class... Args>
        requires std::is_constructible_v<T, Args...>
    constexpr explicit Expected(std::in_place_t, Args&&... args)
        : storage_(std::in_place_index<0>, std::forward<Args>(args)...) {}

    /// Construct the error in place.
    /// @param args Constructor arguments of E.
    template <class... Args>
        requires std::is_constructible_v<E, Args...>
    constexpr explicit Expected(unexpect_t, Args&&... args)
        : storage_(std::in_place_index<1>, std::forward<Args>(args)...) {}

    /// Copy assignment. @return *this.
    constexpr Expected& operator=(const Expected&) = default;
    /// Move assignment. @return *this.
    constexpr Expected& operator=(Expected&&) = default;

    /// Assign a value, replacing any error.
    /// @param v Value used to assign or construct T.
    /// @return *this.
    template <class U = T>
        requires(!std::is_same_v<std::remove_cvref_t<U>, Expected> &&
                 !detail::is_unexpected_v<std::remove_cvref_t<U>> &&
                 std::is_constructible_v<T, U> &&
                 std::is_assignable_v<T&, U>)
    constexpr Expected& operator=(U&& v) {
        if (has_value()) {
            std::get<0>(storage_) = std::forward<U>(v);
        } else {
            // Build first: @p v may alias the error being replaced.
            T tmp(std::forward<U>(v));
            storage_.template emplace<0>(std::move(tmp));
        }
        return *this;
    }

    /// Assign an error (copied), replacing any value.
    /// @param u Wrapped error.
    /// @return *this.
    template <class G>
        requires(std::is_constructible_v<E, const G&> &&
                 std::is_assignable_v<E&, const G&>)
    constexpr Expected& operator=(const Unexpected<G>& u) {
        assign_error(u.error());
        return *this;
    }

    /// Assign an error (moved), replacing any value.
    /// @param u Wrapped error.
    /// @return *this.
    template <class G>
        requires(std::is_constructible_v<E, G> && std::is_assignable_v<E&, G>)
    constexpr Expected& operator=(Unexpected<G>&& u) {
        assign_error(std::move(u).error());
        return *this;
    }

    /// Whether a value is held. @return True iff a value is held.
    [[nodiscard]] constexpr bool has_value() const noexcept {
        return storage_.index() == 0;
    }
    /// Whether a value is held. @return has_value().
    constexpr explicit operator bool() const noexcept { return has_value(); }

    /// Access the value; aborts if an error is held.
    /// @return Reference to the value.
    [[nodiscard]] constexpr T& value() & noexcept { return checked_value(); }
    /// Access the value; aborts if an error is held.
    /// @return Reference to the value.
    [[nodiscard]] constexpr const T& value() const& noexcept {
        return checked_value();
    }
    /// Access the value; aborts if an error is held.
    /// @return Rvalue reference to the value.
    [[nodiscard]] constexpr T&& value() && noexcept {
        return std::move(checked_value());
    }
    /// Access the value; aborts if an error is held.
    /// @return Rvalue reference to the value.
    [[nodiscard]] constexpr const T&& value() const&& noexcept {
        return std::move(checked_value());
    }

    /// Access the value; aborts if an error is held.
    /// @return Reference to the value.
    [[nodiscard]] constexpr T& operator*() & noexcept {
        return checked_value();
    }
    /// Access the value; aborts if an error is held.
    /// @return Reference to the value.
    [[nodiscard]] constexpr const T& operator*() const& noexcept {
        return checked_value();
    }
    /// Access the value; aborts if an error is held.
    /// @return Rvalue reference to the value.
    [[nodiscard]] constexpr T&& operator*() && noexcept {
        return std::move(checked_value());
    }
    /// Access the value; aborts if an error is held.
    /// @return Rvalue reference to the value.
    [[nodiscard]] constexpr const T&& operator*() const&& noexcept {
        return std::move(checked_value());
    }

    /// Access a value member; aborts if an error is held.
    /// @return Pointer to the value.
    [[nodiscard]] constexpr T* operator->() noexcept {
        return std::addressof(checked_value());
    }
    /// Access a value member; aborts if an error is held.
    /// @return Pointer to the value.
    [[nodiscard]] constexpr const T* operator->() const noexcept {
        return std::addressof(checked_value());
    }

    /// Access the error; aborts if a value is held.
    /// @return Reference to the error.
    [[nodiscard]] constexpr E& error() & noexcept { return checked_error(); }
    /// Access the error; aborts if a value is held.
    /// @return Reference to the error.
    [[nodiscard]] constexpr const E& error() const& noexcept {
        return checked_error();
    }
    /// Access the error; aborts if a value is held.
    /// @return Rvalue reference to the error.
    [[nodiscard]] constexpr E&& error() && noexcept {
        return std::move(checked_error());
    }
    /// Access the error; aborts if a value is held.
    /// @return Rvalue reference to the error.
    [[nodiscard]] constexpr const E&& error() const&& noexcept {
        return std::move(checked_error());
    }

    /// The value if held, otherwise @p fallback converted to T.
    /// @param fallback Value returned when an error is held.
    /// @return A copy of the value, or T(fallback).
    template <class U>
    [[nodiscard]] constexpr T value_or(U&& fallback) const& {
        static_assert(std::is_copy_constructible_v<T>,
                      "value_or() const& requires a copyable T");
        static_assert(std::is_convertible_v<U, T>,
                      "value_or(): U must convert to T");
        if (has_value()) {
            return **this;
        }
        return static_cast<T>(std::forward<U>(fallback));
    }
    /// The value if held (moved out), otherwise @p fallback converted to T.
    /// @param fallback Value returned when an error is held.
    /// @return The moved value, or T(fallback).
    template <class U>
    [[nodiscard]] constexpr T value_or(U&& fallback) && {
        static_assert(std::is_move_constructible_v<T>,
                      "value_or() && requires a movable T");
        static_assert(std::is_convertible_v<U, T>,
                      "value_or(): U must convert to T");
        if (has_value()) {
            return std::move(**this);
        }
        return static_cast<T>(std::forward<U>(fallback));
    }

    /// Chain an operation that may fail.
    ///
    /// If a value is held, returns `f(value)`, which must be an
    /// Expected<U, E>; otherwise propagates the error.
    /// @param f Callable taking the value.
    /// @return f's result, or an Expected<U, E> holding the error.
    template <class F>
    constexpr auto and_then(F&& f) & {
        return and_then_impl(*this, std::forward<F>(f));
    }
    /// @copydoc and_then(F&&) &
    template <class F>
    constexpr auto and_then(F&& f) const& {
        return and_then_impl(*this, std::forward<F>(f));
    }
    /// @copydoc and_then(F&&) &
    template <class F>
    constexpr auto and_then(F&& f) && {
        return and_then_impl(std::move(*this), std::forward<F>(f));
    }
    /// @copydoc and_then(F&&) &
    template <class F>
    constexpr auto and_then(F&& f) const&& {
        return and_then_impl(std::move(*this), std::forward<F>(f));
    }

    /// Map the value through an operation that cannot fail.
    ///
    /// If a value is held, returns an Expected<U, E> holding `f(value)`
    /// (Expected<void, E> if f returns void); otherwise propagates the
    /// error.
    /// @param f Callable taking the value.
    /// @return The mapped Expected.
    template <class F>
    constexpr auto transform(F&& f) & {
        return transform_impl(*this, std::forward<F>(f));
    }
    /// @copydoc transform(F&&) &
    template <class F>
    constexpr auto transform(F&& f) const& {
        return transform_impl(*this, std::forward<F>(f));
    }
    /// @copydoc transform(F&&) &
    template <class F>
    constexpr auto transform(F&& f) && {
        return transform_impl(std::move(*this), std::forward<F>(f));
    }
    /// @copydoc transform(F&&) &
    template <class F>
    constexpr auto transform(F&& f) const&& {
        return transform_impl(std::move(*this), std::forward<F>(f));
    }

    /// Compare with another Expected of the same error type: equal iff both
    /// hold equal values or both hold equal errors.
    /// @param x Left operand.
    /// @param y Right operand.
    /// @return Whether they are equal.
    template <class T2>
        requires(!std::is_void_v<T2>)
    friend constexpr bool operator==(const Expected& x,
                                     const Expected<T2, E>& y) {
        if (x.has_value() != y.has_value()) {
            return false;
        }
        return x.has_value() ? *x == *y : x.error() == y.error();
    }

    /// Compare with a value: equal iff a value is held and equals @p v.
    /// @param x Expected operand.
    /// @param v Value operand.
    /// @return Whether they are equal.
    template <class T2>
        requires(!detail::is_expected_v<T2> && !detail::is_unexpected_v<T2>)
    friend constexpr bool operator==(const Expected& x, const T2& v) {
        return x.has_value() && *x == v;
    }

    /// Compare with an error: equal iff an error is held and equals it.
    /// @param x Expected operand.
    /// @param e Wrapped error operand.
    /// @return Whether they are equal.
    template <class E2>
    friend constexpr bool operator==(const Expected& x,
                                     const Unexpected<E2>& e) {
        return !x.has_value() && x.error() == e.error();
    }

private:
    constexpr T& checked_value() noexcept {
        CPLOTPLOT_ASSERT(has_value(), "Expected: value accessed on an error");
        return std::get<0>(storage_);
    }
    constexpr const T& checked_value() const noexcept {
        CPLOTPLOT_ASSERT(has_value(), "Expected: value accessed on an error");
        return std::get<0>(storage_);
    }
    constexpr E& checked_error() noexcept {
        CPLOTPLOT_ASSERT(!has_value(), "Expected: error() accessed on a value");
        return std::get<1>(storage_);
    }
    constexpr const E& checked_error() const noexcept {
        CPLOTPLOT_ASSERT(!has_value(), "Expected: error() accessed on a value");
        return std::get<1>(storage_);
    }

    template <class G>
    constexpr void assign_error(G&& err) {
        if (!has_value()) {
            std::get<1>(storage_) = std::forward<G>(err);
        } else {
            // Build first: @p err may alias the value being replaced.
            E tmp(std::forward<G>(err));
            storage_.template emplace<1>(std::move(tmp));
        }
    }

    template <class Self, class F>
    static constexpr auto and_then_impl(Self&& self, F&& f) {
        using Ref = decltype(*std::forward<Self>(self));
        using R = std::remove_cvref_t<std::invoke_result_t<F, Ref>>;
        static_assert(detail::is_expected_v<R>,
                      "and_then(): f must return an Expected");
        static_assert(std::is_same_v<typename R::error_type, E>,
                      "and_then(): f must return the same error type");
        if (self.has_value()) {
            return std::invoke(std::forward<F>(f), *std::forward<Self>(self));
        }
        return R(unexpect, std::forward<Self>(self).error());
    }

    template <class Self, class F>
    static constexpr auto transform_impl(Self&& self, F&& f) {
        using Ref = decltype(*std::forward<Self>(self));
        using U = std::remove_cv_t<std::invoke_result_t<F, Ref>>;
        using R = Expected<U, E>;
        if (!self.has_value()) {
            return R(unexpect, std::forward<Self>(self).error());
        }
        if constexpr (std::is_void_v<U>) {
            std::invoke(std::forward<F>(f), *std::forward<Self>(self));
            return R();
        } else {
            return R(std::in_place, std::invoke(std::forward<F>(f),
                                                *std::forward<Self>(self)));
        }
    }

    std::variant<T, E> storage_;
};

/// Either success (no value) or an error of type E.
///
/// Specialization of Expected for operations with no result; mirrors
/// `std::expected<void, E>` with the same abort-on-misuse difference.
///
/// @tparam E Error type, Error by default.
template <class E>
class [[nodiscard]] Expected<void, E> {
    static_assert(detail::is_valid_error_v<E>,
                  "Expected<void, E>: E must be a valid Unexpected error type");

public:
    using value_type = void;                ///< Value type.
    using error_type = E;                   ///< Error type.
    using unexpected_type = Unexpected<E>;  ///< Wrapped error type.
    /// The same Expected with another value type.
    template <class U>
    using rebind = Expected<U, E>;

    /// Construct holding success.
    constexpr Expected() noexcept = default;
    /// Copy constructor (deleted unless E is copyable).
    constexpr Expected(const Expected&) = default;
    /// Move constructor (deleted unless E is movable).
    constexpr Expected(Expected&&) = default;

    /// Construct holding an error copied from @p u.
    /// @param u Wrapped error.
    template <class G>
        requires std::is_constructible_v<E, const G&>
    constexpr explicit(!std::is_convertible_v<const G&, E>)
        Expected(const Unexpected<G>& u)
        : error_(std::in_place, u.error()) {}

    /// Construct holding an error moved from @p u.
    /// @param u Wrapped error.
    template <class G>
        requires std::is_constructible_v<E, G>
    constexpr explicit(!std::is_convertible_v<G, E>)
        Expected(Unexpected<G>&& u)
        : error_(std::in_place, std::move(u).error()) {}

    /// Construct holding success (as the default constructor).
    constexpr explicit Expected(std::in_place_t) noexcept {}

    /// Construct the error in place.
    /// @param args Constructor arguments of E.
    template <class... Args>
        requires std::is_constructible_v<E, Args...>
    constexpr explicit Expected(unexpect_t, Args&&... args)
        : error_(std::in_place, std::forward<Args>(args)...) {}

    /// Copy assignment. @return *this.
    constexpr Expected& operator=(const Expected&) = default;
    /// Move assignment. @return *this.
    constexpr Expected& operator=(Expected&&) = default;

    /// Assign an error (copied).
    /// @param u Wrapped error.
    /// @return *this.
    template <class G>
        requires(std::is_constructible_v<E, const G&> &&
                 std::is_assignable_v<E&, const G&>)
    constexpr Expected& operator=(const Unexpected<G>& u) {
        error_ = u.error();
        return *this;
    }

    /// Assign an error (moved).
    /// @param u Wrapped error.
    /// @return *this.
    template <class G>
        requires(std::is_constructible_v<E, G> && std::is_assignable_v<E&, G>)
    constexpr Expected& operator=(Unexpected<G>&& u) {
        error_ = std::move(u).error();
        return *this;
    }

    /// Whether success is held. @return True iff no error is held.
    [[nodiscard]] constexpr bool has_value() const noexcept {
        return !error_.has_value();
    }
    /// Whether success is held. @return has_value().
    constexpr explicit operator bool() const noexcept { return has_value(); }

    /// Check for success; aborts if an error is held.
    constexpr void operator*() const noexcept { check_value(); }
    /// Check for success; aborts if an error is held.
    constexpr void value() const& noexcept { check_value(); }
    /// Check for success; aborts if an error is held.
    constexpr void value() && noexcept { check_value(); }

    /// Access the error; aborts if success is held.
    /// @return Reference to the error.
    [[nodiscard]] constexpr E& error() & noexcept { return checked_error(); }
    /// Access the error; aborts if success is held.
    /// @return Reference to the error.
    [[nodiscard]] constexpr const E& error() const& noexcept {
        return checked_error();
    }
    /// Access the error; aborts if success is held.
    /// @return Rvalue reference to the error.
    [[nodiscard]] constexpr E&& error() && noexcept {
        return std::move(checked_error());
    }
    /// Access the error; aborts if success is held.
    /// @return Rvalue reference to the error.
    [[nodiscard]] constexpr const E&& error() const&& noexcept {
        return std::move(checked_error());
    }

    /// Chain an operation that may fail.
    ///
    /// On success returns `f()`, which must be an Expected<U, E>;
    /// otherwise propagates the error.
    /// @param f Callable taking no arguments.
    /// @return f's result, or an Expected<U, E> holding the error.
    template <class F>
    constexpr auto and_then(F&& f) & {
        return and_then_impl(*this, std::forward<F>(f));
    }
    /// @copydoc and_then(F&&) &
    template <class F>
    constexpr auto and_then(F&& f) const& {
        return and_then_impl(*this, std::forward<F>(f));
    }
    /// @copydoc and_then(F&&) &
    template <class F>
    constexpr auto and_then(F&& f) && {
        return and_then_impl(std::move(*this), std::forward<F>(f));
    }
    /// @copydoc and_then(F&&) &
    template <class F>
    constexpr auto and_then(F&& f) const&& {
        return and_then_impl(std::move(*this), std::forward<F>(f));
    }

    /// Produce a value from an operation that cannot fail.
    ///
    /// On success returns an Expected<U, E> holding `f()` (Expected<void,
    /// E> if f returns void); otherwise propagates the error.
    /// @param f Callable taking no arguments.
    /// @return The mapped Expected.
    template <class F>
    constexpr auto transform(F&& f) & {
        return transform_impl(*this, std::forward<F>(f));
    }
    /// @copydoc transform(F&&) &
    template <class F>
    constexpr auto transform(F&& f) const& {
        return transform_impl(*this, std::forward<F>(f));
    }
    /// @copydoc transform(F&&) &
    template <class F>
    constexpr auto transform(F&& f) && {
        return transform_impl(std::move(*this), std::forward<F>(f));
    }
    /// @copydoc transform(F&&) &
    template <class F>
    constexpr auto transform(F&& f) const&& {
        return transform_impl(std::move(*this), std::forward<F>(f));
    }

    /// Compare with another Expected<void, E>: equal iff both hold success
    /// or both hold equal errors.
    /// @param x Left operand.
    /// @param y Right operand.
    /// @return Whether they are equal.
    friend constexpr bool operator==(const Expected& x, const Expected& y) {
        if (x.has_value() != y.has_value()) {
            return false;
        }
        return x.has_value() || x.error() == y.error();
    }

    /// Compare with an error: equal iff an error is held and equals it.
    /// @param x Expected operand.
    /// @param e Wrapped error operand.
    /// @return Whether they are equal.
    template <class E2>
    friend constexpr bool operator==(const Expected& x,
                                     const Unexpected<E2>& e) {
        return !x.has_value() && x.error() == e.error();
    }

private:
    constexpr void check_value() const noexcept {
        CPLOTPLOT_ASSERT(has_value(), "Expected<void>: value() on an error");
    }
    constexpr E& checked_error() noexcept {
        CPLOTPLOT_ASSERT(!has_value(), "Expected<void>: error() on success");
        return *error_;
    }
    constexpr const E& checked_error() const noexcept {
        CPLOTPLOT_ASSERT(!has_value(), "Expected<void>: error() on success");
        return *error_;
    }

    template <class Self, class F>
    static constexpr auto and_then_impl(Self&& self, F&& f) {
        using R = std::remove_cvref_t<std::invoke_result_t<F>>;
        static_assert(detail::is_expected_v<R>,
                      "and_then(): f must return an Expected");
        static_assert(std::is_same_v<typename R::error_type, E>,
                      "and_then(): f must return the same error type");
        if (self.has_value()) {
            return std::invoke(std::forward<F>(f));
        }
        return R(unexpect, std::forward<Self>(self).error());
    }

    template <class Self, class F>
    static constexpr auto transform_impl(Self&& self, F&& f) {
        using U = std::remove_cv_t<std::invoke_result_t<F>>;
        using R = Expected<U, E>;
        if (!self.has_value()) {
            return R(unexpect, std::forward<Self>(self).error());
        }
        if constexpr (std::is_void_v<U>) {
            std::invoke(std::forward<F>(f));
            return R();
        } else {
            return R(std::in_place, std::invoke(std::forward<F>(f)));
        }
    }

    std::optional<E> error_;  // Empty iff success is held.
};

}  // namespace cplotplot

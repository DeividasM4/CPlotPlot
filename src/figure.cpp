#include <cplotplot/figure.hpp>

#include <cplotplot/error.hpp>

#include "figure_data.hpp"
#include "layout.hpp"
#include "show.hpp"
#include "writer_common.hpp"

#include <algorithm>
#include <fstream>
#include <system_error>
#include <utility>

namespace cplotplot {

namespace {

std::vector<double> copy(std::span<const double> v) {
    return {v.begin(), v.end()};
}

Series curve(std::span<const double> x, std::span<const double> y,
             const PlotOptions& o) {
    Series s;
    s.x = copy(x);
    s.y = copy(y);
    s.label = o.label;
    s.color = o.color;
    s.line_width_pt = o.line_width_pt;
    s.dash = o.dash;
    s.marker = o.marker;
    s.marker_size_pt = o.marker_size_pt;
    s.opacity = o.opacity;
    s.hollow = o.hollow;
    return s;
}

Series points(std::span<const double> x, std::span<const double> y,
              const ScatterOptions& o) {
    Series s;
    s.x = copy(x);
    s.y = copy(y);
    s.label = o.label;
    s.color = o.color;
    s.marker = o.marker;
    s.marker_size_pt = o.marker_size_pt;
    s.opacity = o.opacity;
    s.hollow = o.hollow;
    s.line = false;
    return s;
}

Series bars(std::span<const double> at, const std::vector<std::string>& names,
            std::span<const double> values, const BarOptions& o,
            bool horizontal) {
    Series s;
    s.kind = SeriesKind::Bars;
    s.x = copy(at);
    s.names = names;
    s.y = copy(values);
    s.label = o.label;
    s.color = o.color;
    s.width = o.width;
    s.stacked = o.stacked;
    s.opacity = o.opacity;
    s.horizontal = horizontal;
    return s;
}

Series rule(double at, const LineOptions& o, bool horizontal) {
    Series s;
    s.kind = SeriesKind::Rule;
    (horizontal ? s.y : s.x).push_back(at);
    s.label = o.label;
    s.color = o.color;
    s.line_width_pt = o.line_width_pt;
    s.dash = o.dash;
    s.opacity = o.opacity;
    s.text = o.text;
    s.horizontal = horizontal;
    return s;
}

Series band(double first, double last, const SpanOptions& o,
            bool horizontal) {
    Series s;
    s.kind = SeriesKind::Band;
    (horizontal ? s.y : s.x) = {first, last};
    s.label = o.label;
    s.color = o.color;
    s.opacity = o.opacity;
    s.horizontal = horizontal;
    return s;
}

/// Sizes beyond an int match nothing and are reported on save.
int count(std::size_t n) {
    return static_cast<int>(std::min<std::size_t>(n, 1u << 30));
}

ImagePlot mesh(std::span<const double> x, std::span<const double> y,
               std::span<const double> values, int rows, int columns,
               bool slanted, const MeshOptions& o) {
    ImagePlot im;
    im.values = copy(values);
    im.rows = rows;
    im.columns = columns;
    im.options.cmap = o.cmap;
    im.options.scale = o.scale;
    im.options.opacity = o.opacity;
    im.mesh = true;
    im.slanted = slanted;
    im.x = copy(x);
    im.y = copy(y);
    return im;
}

/// The path as UTF-8 for a message.
std::string name(const std::filesystem::path& p) {
    const std::u8string s = p.u8string();
    return {s.begin(), s.end()};
}

Expected<void> write_file(const std::filesystem::path& path,
                          const std::string& bytes) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (f) f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    f.close();
    if (!f) {
        return unexpected(Error{code::kIoFailed,
                                "cannot write the file " + name(path)});
    }
    return {};
}

Expected<std::string> png_bytes(const Figure& figure,
                                const SaveOptions& options) {
    const Expected<Image> image = figure.render(options);
    if (!image) return unexpected(image.error());
    return write_png(*image, options.dpi);
}

}  // namespace

Axes::Axes() : data_(std::make_unique<Data>()) {}
Axes::~Axes() = default;

void Axes::plot(std::span<const double> x, std::span<const double> y,
                const PlotOptions& o) {
    data_->series.push_back(curve(x, y, o));
}

void Axes::scatter(std::span<const double> x, std::span<const double> y,
                   const ScatterOptions& o) {
    data_->series.push_back(points(x, y, o));
}

void Axes::bar(const std::vector<std::string>& names,
               std::span<const double> values, const BarOptions& o) {
    data_->series.push_back(bars({}, names, values, o, false));
}
void Axes::bar(std::span<const double> x, std::span<const double> values,
               const BarOptions& o) {
    data_->series.push_back(bars(x, {}, values, o, false));
}
void Axes::barh(const std::vector<std::string>& names,
                std::span<const double> values, const BarOptions& o) {
    data_->series.push_back(bars({}, names, values, o, true));
}
void Axes::barh(std::span<const double> y, std::span<const double> values,
                const BarOptions& o) {
    data_->series.push_back(bars(y, {}, values, o, true));
}

void Axes::hist(std::span<const double> values, const HistOptions& o) {
    Series s;
    s.kind = SeriesKind::Histogram;
    s.y = copy(values);
    s.label = o.label;
    s.color = o.color;
    s.bins = o.bins;
    s.density = o.density;
    s.outline = o.style == HistStyle::Step;
    s.opacity = o.opacity.value_or(1.0);
    s.own_opacity = o.opacity.has_value();
    data_->series.push_back(std::move(s));
}

void Axes::axvline(double x, const LineOptions& o) {
    data_->series.push_back(rule(x, o, false));
}
void Axes::axhline(double y, const LineOptions& o) {
    data_->series.push_back(rule(y, o, true));
}

void Axes::axvspan(double first, double last, const SpanOptions& o) {
    data_->series.push_back(band(first, last, o, false));
}
void Axes::axhspan(double first, double last, const SpanOptions& o) {
    data_->series.push_back(band(first, last, o, true));
}

void Axes::imshow(std::span<const double> values, int rows, int columns,
                  const ImageOptions& options) {
    data_->images.push_back({copy(values), rows, columns, options});
}

void Axes::pcolormesh(std::span<const double> x, std::span<const double> y,
                      std::span<const double> values, const MeshOptions& o) {
    // One value fewer than edges in both directions, else centres.
    const bool edges = x.size() > 1 && y.size() > 1 &&
                       values.size() == (x.size() - 1) * (y.size() - 1);
    const std::size_t less = edges ? 1 : 0;
    data_->images.push_back(mesh(x, y, values, count(y.size() - less),
                                 count(x.size() - less), false, o));
}
void Axes::pcolormesh(std::span<const double> x, std::span<const double> y,
                      std::span<const double> values, int rows, int columns,
                      const MeshOptions& o) {
    data_->images.push_back(mesh(x, y, values, rows, columns, true, o));
}

void Axes::colorbar(const ColorbarOptions& options) {
    data_->colorbar = options;
}

void Axes::set_xlim(double first, double last) {
    data_->x.limits.emplace(first, last);
}
void Axes::set_ylim(double first, double last) {
    data_->y.limits.emplace(first, last);
}
void Axes::set_xscale(Scale scale) { data_->x.scale = scale; }
void Axes::set_yscale(Scale scale) { data_->y.scale = scale; }
void Axes::set_xticks(std::vector<double> values,
                      std::vector<std::string> labels) {
    data_->x.ticks = std::move(values);
    data_->x.tick_labels = std::move(labels);
}
void Axes::set_yticks(std::vector<double> values,
                      std::vector<std::string> labels) {
    data_->y.ticks = std::move(values);
    data_->y.tick_labels = std::move(labels);
}
void Axes::set_xlabel(std::string text) { data_->x.label = std::move(text); }
void Axes::set_ylabel(std::string text) { data_->y.label = std::move(text); }
void Axes::set_title(std::string text) { data_->title = std::move(text); }
void Axes::set_aspect(Aspect aspect) { data_->aspect = aspect; }
void Axes::grid(bool visible) { data_->grid = visible; }
void Axes::legend(const LegendOptions& options) { data_->legend = options; }

PolarAxes::PolarAxes() : plot_(std::make_unique<PolarPlot>()) {}
PolarAxes::~PolarAxes() = default;

void PolarAxes::plot(std::span<const double> theta, std::span<const double> r,
                     const PlotOptions& o) {
    plot_->series.push_back(curve(theta, r, o));
}
void PolarAxes::scatter(std::span<const double> theta,
                        std::span<const double> r, const ScatterOptions& o) {
    plot_->series.push_back(points(theta, r, o));
}
void PolarAxes::pcolormesh(std::span<const double> theta,
                           std::span<const double> r,
                           std::span<const double> values,
                           const MeshOptions& o) {
    const bool edges = theta.size() > 1 && r.size() > 1 &&
                       values.size() == (theta.size() - 1) * (r.size() - 1);
    const std::size_t less = edges ? 1 : 0;
    plot_->images.push_back(mesh(r, theta, values,
                                 count(theta.size() - less),
                                 count(r.size() - less), false, o));
}
void PolarAxes::set_rlim(double centre, double edge) {
    plot_->r.limits.emplace(centre, edge);
}
void PolarAxes::set_rticks(std::vector<double> values,
                           std::vector<std::string> labels) {
    plot_->r.ticks = std::move(values);
    plot_->r.tick_labels = std::move(labels);
}
void PolarAxes::set_rlabel_position_deg(double angle) {
    plot_->number_angle = angle;
}
void PolarAxes::set_rlabels_above(bool above) {
    plot_->numbers_above = above;
}
void PolarAxes::set_thetaticks_deg(std::vector<double> angles,
                                   std::vector<std::string> labels) {
    plot_->angles = std::move(angles);
    plot_->angle_labels = std::move(labels);
}
void PolarAxes::set_theta_zero(ThetaZero zero) { plot_->zero = zero; }
void PolarAxes::set_theta_direction(ThetaDirection direction) {
    plot_->direction = direction;
}
void PolarAxes::set_title(std::string text) {
    plot_->title = std::move(text);
}
void PolarAxes::grid(bool visible) { plot_->grid = visible; }
void PolarAxes::legend(const LegendOptions& options) {
    plot_->legend = options;
}

Axes3D::Axes3D() : plot_(std::make_unique<SpacePlot>()) {}
Axes3D::~Axes3D() = default;

void Axes3D::plot_surface(std::span<const double> x,
                          std::span<const double> y,
                          std::span<const double> z,
                          const SurfaceOptions& o) {
    plot_->surfaces.push_back({copy(x), copy(y), copy(z), count(y.size()),
                               count(x.size()), true, o});
}
void Axes3D::plot_surface(std::span<const double> x,
                          std::span<const double> y,
                          std::span<const double> z, int rows, int columns,
                          const SurfaceOptions& o) {
    plot_->surfaces.push_back({copy(x), copy(y), copy(z), rows, columns,
                               false, o});
}
void Axes3D::colorbar(const ColorbarOptions& options) {
    plot_->colorbar = options;
}
void Axes3D::view_init(const View& view) { plot_->view = view; }
void Axes3D::set_box_aspect(double x, double y, double z) {
    plot_->aspect = {x, y, z};
}
void Axes3D::set_xlim(double first, double last) {
    plot_->axes[0].limits.emplace(first, last);
}
void Axes3D::set_ylim(double first, double last) {
    plot_->axes[1].limits.emplace(first, last);
}
void Axes3D::set_zlim(double first, double last) {
    plot_->axes[2].limits.emplace(first, last);
}
void Axes3D::set_xticks(std::vector<double> values,
                        std::vector<std::string> labels) {
    plot_->axes[0].ticks = std::move(values);
    plot_->axes[0].tick_labels = std::move(labels);
}
void Axes3D::set_yticks(std::vector<double> values,
                        std::vector<std::string> labels) {
    plot_->axes[1].ticks = std::move(values);
    plot_->axes[1].tick_labels = std::move(labels);
}
void Axes3D::set_zticks(std::vector<double> values,
                        std::vector<std::string> labels) {
    plot_->axes[2].ticks = std::move(values);
    plot_->axes[2].tick_labels = std::move(labels);
}
void Axes3D::set_xlabel(std::string text) {
    plot_->axes[0].label = std::move(text);
}
void Axes3D::set_ylabel(std::string text) {
    plot_->axes[1].label = std::move(text);
}
void Axes3D::set_zlabel(std::string text) {
    plot_->axes[2].label = std::move(text);
}
void Axes3D::set_title(std::string text) { plot_->title = std::move(text); }
void Axes3D::grid(bool visible) { plot_->grid = visible; }

Figure::Figure(FigureOptions options) : data_(std::make_unique<Data>()) {
    data_->options = std::move(options);
}
Figure::~Figure() = default;
Figure::Figure(Figure&&) noexcept = default;
Figure& Figure::operator=(Figure&&) noexcept = default;

void Figure::gridspec(int rows, int columns, const GridOptions& options) {
    if (data_->rows != 0 && (rows != data_->rows ||
                             columns != data_->columns)) {
        data_->bad_grid = true;
    }
    data_->rows = rows;
    data_->columns = columns;
    data_->share = options;
    if (rows < 1 || columns < 1) data_->bad_grid = true;
}

Axes& Figure::subplot(const Cell& cell, const SubplotOptions& options) {
    Axes* found = nullptr;
    for (const auto& a : data_->axes) {
        if (a->data_->cell == cell) found = a.get();
    }
    if (found == nullptr) {
        data_->axes.push_back(std::unique_ptr<Axes>(new Axes));
        found = data_->axes.back().get();
        found->data_->cell = cell;
    }
    if (options.share_x != nullptr) found->data_->share_x = options.share_x;
    if (options.share_y != nullptr) found->data_->share_y = options.share_y;
    return *found;
}

Cell Figure::place(int rows, int columns, int index) {
    if (data_->rows == 0) {
        data_->rows = rows;
        data_->columns = columns;
    }
    if (rows != data_->rows || columns != data_->columns || rows < 1 ||
        columns < 1 || index < 0 || index >= rows * columns) {
        data_->bad_grid = true;
        return {.row = -1, .column = index};
    }
    return {.row = index / columns, .column = index % columns};
}

Axes& Figure::subplot(int rows, int columns, int index) {
    return subplot(place(rows, columns, index));
}

PolarAxes& Figure::polar(int rows, int columns, int index) {
    return polar(place(rows, columns, index));
}

PolarAxes& Figure::polar(const Cell& cell) {
    for (const auto& a : data_->polar) {
        if (a->plot_->cell == cell) return *a;
    }
    data_->polar.push_back(std::unique_ptr<PolarAxes>(new PolarAxes));
    data_->polar.back()->plot_->cell = cell;
    return *data_->polar.back();
}

Axes3D& Figure::axes3d(int rows, int columns, int index) {
    return axes3d(place(rows, columns, index));
}

Axes3D& Figure::axes3d(const Cell& cell) {
    for (const auto& a : data_->space) {
        if (a->plot_->cell == cell) return *a;
    }
    data_->space.push_back(std::unique_ptr<Axes3D>(new Axes3D));
    data_->space.back()->plot_->cell = cell;
    return *data_->space.back();
}

void Figure::readout(const Cell& cell, std::vector<Readout> values) {
    data_->readouts.emplace_back(cell, std::move(values));
}

AxesGrid Figure::subplots(int rows, int columns, const GridOptions& options) {
    data_->share = options;
    AxesGrid grid;
    grid.columns_ = std::max(columns, 1);
    const int n = std::max(rows, 1) * grid.columns_;
    for (int i = 0; i < n; ++i) {
        grid.axes_.push_back(&subplot(rows, columns, i));
    }
    return grid;
}

void Figure::legend(const FigureLegendOptions& options) {
    data_->legend = options;
}

void Figure::suptitle(std::string text) {
    data_->suptitle = std::move(text);
}
void Figure::note(std::string text) { data_->note = std::move(text); }

Expected<Sheet> Figure::to_sheet() const { return FigureLayout::run(*this); }

Expected<std::string> Figure::to_svg(const SaveOptions& options) const {
    const Expected<Sheet> sheet = to_sheet();
    if (!sheet) return unexpected(sheet.error());
    return write_svg(*sheet, {.text = options.svg_text});
}

Expected<std::string> Figure::to_pdf(const SaveOptions& options) const {
    Expected<Sheet> sheet = to_sheet();
    if (!sheet) return unexpected(sheet.error());
    std::vector<Sheet> pages;
    pages.push_back(std::move(*sheet));
    return write_pdf(pages, options.pdf);
}

Expected<Image> Figure::render(const SaveOptions& options) const {
    const Expected<Sheet> sheet = to_sheet();
    if (!sheet) return unexpected(sheet.error());
    return render_image(*sheet, options.dpi);
}

Expected<void> Figure::save(const std::filesystem::path& path,
                            const SaveOptions& options) const {
    std::string ending = name(path.extension());
    for (char& c : ending) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    if (ending != ".svg" && ending != ".pdf" && ending != ".png") {
        return unexpected(Error{code::kFormatUnsupported,
                                "the file name must end in .svg, .pdf or "
                                ".png: " + name(path)});
    }
    const Expected<std::string> bytes = ending == ".svg" ? to_svg(options)
                                        : ending == ".pdf"
                                            ? to_pdf(options)
                                            : png_bytes(*this, options);
    if (!bytes) return unexpected(bytes.error());
    return write_file(path, *bytes);
}

Expected<void> Figure::show(const SaveOptions& options) const {
    const Expected<std::string> bytes = png_bytes(*this, options);
    if (!bytes) return unexpected(bytes.error());
    std::error_code ec;
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path(ec);
    if (ec) {
        return unexpected(Error{code::kIoFailed,
                                "there is no temporary folder"});
    }
    // Named after its content: the same figure uses the same file.
    static constexpr char kHex[] = "0123456789abcdef";
    std::string file = "cplotplot-";
    const auto digest = detail::sha256(*bytes);
    for (std::size_t i = 0; i < 8; ++i) {
        file.push_back(kHex[digest[i] >> 4]);
        file.push_back(kHex[digest[i] & 0xFu]);
    }
    const std::filesystem::path path = folder / (file + ".png");
    if (Expected<void> ok = write_file(path, *bytes); !ok) return ok;
    return detail::open_in_viewer(path);
}

}  // namespace cplotplot

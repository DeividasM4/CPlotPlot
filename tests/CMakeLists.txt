# Threads: pdf_test writes from several threads at once.
find_package(Threads REQUIRED)
foreach(_t sheet font font_subset pdf svg colormap)
    add_executable(cplotplot_test_${_t} ${_t}_test.cpp main.cpp)
    target_link_libraries(cplotplot_test_${_t} PRIVATE
        CPlotPlot::cplotplot Threads::Threads)
    # The private helpers of src/ are tested directly.
    target_include_directories(cplotplot_test_${_t} PRIVATE
        "${PROJECT_SOURCE_DIR}/src")
    target_include_directories(cplotplot_test_${_t} SYSTEM PRIVATE
        "${PROJECT_SOURCE_DIR}/third_party/doctest")
    # doctest otherwise forward-declares std::ostream, which MSVC rejects.
    target_compile_definitions(cplotplot_test_${_t} PRIVATE
        DOCTEST_CONFIG_USE_STD_HEADERS)
    cplotplot_warnings(cplotplot_test_${_t})
    add_test(NAME ${_t} COMMAND cplotplot_test_${_t})
endforeach()
# The published colour tables the built-in ones are compared with.
target_compile_definitions(cplotplot_test_colormap PRIVATE
    CPLOTPLOT_COLORMAP_DIR="${PROJECT_SOURCE_DIR}/third_party/colormaps")

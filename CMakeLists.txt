cmake_minimum_required(VERSION 3.24)
project(CPlotPlot VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

option(CPLOTPLOT_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(CPLOTPLOT_BUILD_EXAMPLES "Build the examples" ${PROJECT_IS_TOP_LEVEL})
option(CPLOTPLOT_WERROR "Treat compiler warnings as errors" OFF)

# The fonts are compiled in, so nothing is looked up at run time.
set(_font_cpp "")
function(cplotplot_embed_font file symbol sha256)
    set(_ttf "${PROJECT_SOURCE_DIR}/third_party/dejavu/${file}.ttf")
    set(_cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/${symbol}.cpp")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
    add_custom_command(
        OUTPUT "${_cpp}"
        COMMAND ${CMAKE_COMMAND} "-DINPUT=${_ttf}" "-DOUTPUT=${_cpp}"
            -DNAMESPACE=cplotplot::detail -DSYMBOL=${symbol}
            -DSHA256=${sha256}
            -P "${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake"
        DEPENDS "${_ttf}" "${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake"
        COMMENT "Embedding ${file}.ttf"
        VERBATIM)
    set(_font_cpp ${_font_cpp} "${_cpp}" PARENT_SCOPE)
endfunction()
cplotplot_embed_font(DejaVuSans kDejaVuSansTtf
    7da195a74c55bef988d0d48f9508bd5d849425c1770dba5d7bfc6ce9ed848954)
cplotplot_embed_font(DejaVuSans-Bold kDejaVuSansBoldTtf
    e6476c1b80502924294eed40894c5b18e06c181444ca953e5334262df9c27724)

add_library(cplotplot STATIC
    src/bars.cpp src/base.cpp src/colorbar.cpp src/colormap.cpp src/curve.cpp
    src/deflate.cpp src/figure.cpp src/font.cpp src/font_subset.cpp
    src/glyph_outline.cpp src/histogram.cpp
    src/layout.cpp src/mesh.cpp src/pdf.cpp src/png.cpp src/polar.cpp
    src/raster.cpp src/sheet.cpp
    src/show.cpp src/space.cpp src/stored_image.cpp src/surface.cpp
    src/svg.cpp src/theme.cpp
    src/ticks.cpp src/wrap.cpp src/writer_common.cpp ${_font_cpp})
add_library(CPlotPlot::cplotplot ALIAS cplotplot)
target_compile_features(cplotplot PUBLIC cxx_std_20)
target_include_directories(cplotplot PUBLIC "${PROJECT_SOURCE_DIR}/include")
# miniz is compiled into src/deflate.cpp under other names.
target_include_directories(cplotplot SYSTEM PRIVATE
    "${PROJECT_SOURCE_DIR}/third_party/miniz")
target_compile_definitions(cplotplot PRIVATE
    CPLOTPLOT_VERSION="${PROJECT_VERSION}")
if(WIN32)
    target_link_libraries(cplotplot PRIVATE shell32)  # show()
endif()
set_target_properties(cplotplot PROPERTIES
    POSITION_INDEPENDENT_CODE ON)

function(cplotplot_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive-)
        if(CPLOTPLOT_WERROR)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic
            -Wconversion -Wsign-conversion -Wshadow)
        if(CPLOTPLOT_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()
cplotplot_warnings(cplotplot)
# Same bytes from every compiler: a multiplication and an addition are not
# merged into one rounding (MSVC does not do it in its default mode).
if(NOT MSVC)
    target_compile_options(cplotplot PRIVATE -ffp-contract=off)
endif()

if(CPLOTPLOT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(CPLOTPLOT_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

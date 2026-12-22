cmake_minimum_required(VERSION 3.24)
project(CPlotPlot VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

option(CPLOTPLOT_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(CPLOTPLOT_WERROR "Treat compiler warnings as errors" OFF)

# The font is compiled in, so nothing is looked up at run time.
set(_ttf "${PROJECT_SOURCE_DIR}/third_party/dejavu/DejaVuSans.ttf")
set(_font_cpp "${CMAKE_CURRENT_BINARY_DIR}/generated/dejavu_sans_ttf.cpp")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(
    OUTPUT "${_font_cpp}"
    COMMAND ${CMAKE_COMMAND} "-DINPUT=${_ttf}" "-DOUTPUT=${_font_cpp}"
        -DNAMESPACE=cplotplot::detail -DSYMBOL=kDejaVuSansTtf
        -DSHA256=7da195a74c55bef988d0d48f9508bd5d849425c1770dba5d7bfc6ce9ed848954
        -P "${PROJECT_SOURCE_DIR}/cmake/EmbedFile.cmake"
    DEPENDS "${_ttf}" cmake/EmbedFile.cmake
    COMMENT "Embedding DejaVuSans.ttf"
    VERBATIM)

add_library(cplotplot STATIC
    src/base.cpp src/colormap.cpp src/font.cpp src/font_subset.cpp
    src/pdf.cpp src/sheet.cpp src/svg.cpp src/writer_common.cpp
    "${_font_cpp}")
add_library(CPlotPlot::cplotplot ALIAS cplotplot)
target_compile_features(cplotplot PUBLIC cxx_std_20)
target_include_directories(cplotplot PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_compile_definitions(cplotplot PRIVATE
    CPLOTPLOT_VERSION="${PROJECT_VERSION}")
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

if(CPLOTPLOT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

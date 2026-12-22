# cplotplot_reference_figures DIR draws the figures of docs/style/.
add_executable(cplotplot_reference_figures reference_figures.cpp)
target_link_libraries(cplotplot_reference_figures PRIVATE
    CPlotPlot::cplotplot)
cplotplot_warnings(cplotplot_reference_figures)

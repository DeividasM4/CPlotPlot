#include <cplotplot/style.hpp>

namespace cplotplot::themes {

// The colours are those of docs/style/light.mplstyle and dark.mplstyle.

Theme light() {
    Theme t;
    t.background = rgb(0xFFFFFF);
    t.panel = rgb(0xFFFFFF);
    t.text = rgb(0x22262B);
    t.tick_text = rgb(0x3D434A);
    t.muted = rgb(0x5B626B);
    t.frame = rgb(0x8A9099);
    t.grid = rgb(0xE3E6EA);
    t.legend_background = rgb(0xFFFFFF);
    t.legend_background.a = 235;  // 92 %
    t.cycle = {rgb(0x4C72B0), rgb(0xC96A28), rgb(0x2F9E8F),
               rgb(0x7C63B8), rgb(0xB83A44), rgb(0xC263AC)};
    return t;
}

Theme dark() {
    Theme t;
    t.background = rgb(0x17181A);
    t.panel = rgb(0x101113);
    t.text = rgb(0xE6E8EB);
    t.tick_text = rgb(0xC3C8CE);
    t.muted = rgb(0xA7ADB5);
    t.frame = rgb(0x5A5F68);
    t.grid = rgb(0x2B2E33);
    t.legend_background = rgb(0x17181A);
    t.legend_background.a = 235;  // 92 %
    t.cycle = {rgb(0x5B8AD0), rgb(0xD98243), rgb(0x35A897),
               rgb(0x8F78CC), rgb(0xC64A4A), rgb(0xCC78C4)};
    return t;
}

}  // namespace cplotplot::themes

// 主题的唯一控件色板，以及布局、字体、阴影和动效规格。
#pragma once

namespace rail::ui::tokens {

inline constexpr char background[] = "#0B1220";
inline constexpr char sidebar[] = "#101A2B";
inline constexpr char panel[] = "#152238";
inline constexpr char hovered[] = "#1C2D47";
inline constexpr char cyan[] = "#36D9FF";
inline constexpr char blue[] = "#638CFF";
inline constexpr char violet[] = "#9A83FF";
inline constexpr char success[] = "#37D99A";
inline constexpr char warning[] = "#FFBD59";
inline constexpr char error[] = "#FF647C";
inline constexpr char text[] = "#EDF4FF";
inline constexpr char secondary[] = "#9EADC3";
inline constexpr char muted[] = "#8394AE";
inline constexpr char outline[] = "#263650";
inline constexpr char selected[] = "#143750";
inline constexpr char shadow[] = "#50030A16";

inline constexpr int unit = 4;
inline constexpr int small = 2 * unit;
inline constexpr int medium = 3 * unit;
inline constexpr int gap = 4 * unit;
inline constexpr int large = 6 * unit;
inline constexpr int gutter = 8 * unit;
inline constexpr int radius = 16;
inline constexpr int controlRadius = 10;
inline constexpr int shadowBlur = 18;
inline constexpr int shadowOffset = 4;
inline constexpr int caption = 13;
inline constexpr int body = 15;
inline constexpr int heading = 20;
inline constexpr int display = 36;
inline constexpr int transitionMs = 240;
inline constexpr int sidebarWidth = 222;
inline constexpr int compactWidth = 76;

} // namespace rail::ui::tokens

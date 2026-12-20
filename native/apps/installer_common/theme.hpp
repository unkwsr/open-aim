#pragma once
#include <windows.h>

namespace av::installer::theme {
// Port: open-aim app/theme-esports.css:12-30 @ f74986c5b731826985c9a325efd165d404b0d5b8
inline constexpr auto background = RGB(9, 11, 15);
inline constexpr auto panel = RGB(16, 19, 26);
inline constexpr auto raised = RGB(23, 27, 35);
inline constexpr auto hover = RGB(30, 35, 45);
inline constexpr auto border = RGB(52, 59, 74);
inline constexpr auto text = RGB(244, 245, 247);
inline constexpr auto muted = RGB(154, 161, 174);
// Native equivalents of .es-amber, .es-rank-platinum and .es-green in data/ui/theme.rcss.
inline constexpr auto amber = RGB(255, 210, 63);
inline constexpr auto platinum = RGB(63, 182, 200);
inline constexpr auto green = RGB(74, 222, 128);
inline constexpr auto dim = RGB(107, 114, 128);
inline constexpr auto accent = RGB(255, 70, 85);
inline constexpr auto accent_hover = RGB(255, 107, 119);
inline constexpr auto pressed = RGB(196, 47, 60);
inline constexpr auto face = L"Bahnschrift";
inline constexpr int body = 15;
inline constexpr int heading = 32;
}

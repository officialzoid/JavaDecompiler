#pragma once

#include <lattice/lattice.h>

namespace theme {
constexpr LatColor BACKGROUND = lat_rgb(0x0A0A0A);
constexpr LatColor HAIRLINE = lat_rgb(0x252525);
constexpr LatColor SURFACE = lat_rgb(0x141414);
constexpr LatColor TAB_ACTIVE = lat_rgb(0x050505);
constexpr LatColor HOVER = lat_rgb(0x1E1E1E);
constexpr LatColor TEXT = lat_rgb(0xE8E8EC);
constexpr LatColor MUTED = lat_rgb(0x77777D);
constexpr LatColor DISABLED = lat_rgb(0x45454A);
constexpr LatColor PANEL = lat_rgb(0x121212);
constexpr LatColor SYNTAX[] = {lat_rgb(0xBCBEC4), lat_rgb(0xCF8E6D), lat_rgb(0x6AAB73), lat_rgb(0x2AACB8),
                               lat_rgb(0x7A7E85), lat_rgb(0xB3AE60), lat_rgb(0x56A8F5), lat_rgb(0xC77DBB)};
constexpr LatColor SELECTION = lat_rgb(0x214283);
constexpr LatColor MATCH = lat_rgb(0x32593D);
constexpr LatColor MATCH_CURRENT = lat_rgb(0x8A6A1F);
constexpr float SEARCH_H = 76.0f;
constexpr float BAR_H = 38.0f;
constexpr float PROJECT_SEARCH_HALF_H = BAR_H * 1.25f;
constexpr float PROJECT_SEARCH_H = BAR_H * 2.5f;
constexpr float CARD_HEADER_H = BAR_H;
constexpr float CARD_PAD_X = 12.0f;
constexpr LatColor SCROLL = lat_rgb(0x303033);
constexpr LatColor SCROLL_HOVER = lat_rgb(0x3D3D41);
constexpr float SCROLL_W = 14.0f;
constexpr float RADIUS = 6.0f;
constexpr float CAPTION_W = 46.0f;
constexpr float TAB_W = 180.0f;
constexpr float TABS_X = 72.0f;
constexpr float MIN_SIDEBAR = 160.0f;
constexpr float ROW_H = 28.0f;
constexpr float LINE_H = 18.0f;
constexpr float TREE_TOP = BAR_H + 1;
constexpr float TOP = BAR_H * 2 + 1;
}


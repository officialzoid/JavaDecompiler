#include "app.h"

#include <algorithm>

namespace {

float track_start(const App& a, bool horizontal) { return horizontal ? tab_bar_x(a) : code_top(a); }

float track_length(const App& a, bool horizontal) {
  float end = horizontal ? a.gfx.width_dip() : a.gfx.height_dip();
  float corner = horizontal && max_scroll(a, false) > 0 ? theme::SCROLL_W : 0.0f;
  return end - track_start(a, horizontal) - corner;
}

}

float code_top(const App& a) {
  if (is_search_tab(a)) { return theme::TOP + project_search_h(a); }
  return theme::TOP + (a.search_open ? theme::SEARCH_H : 0.0f);
}

float max_scroll(const App& a, bool horizontal) {
  if (a.active < 0) { return 0.0f; }
  if (is_search_tab(a)) { return horizontal ? 0.0f : std::max(0.0f, a.ps.total_h + 16.0f - view_h(a)); }
  const auto& lines = tab_file(a, a.active).lines;
  if (!horizontal) { return std::max(0.0f, lines.size() * line_height(a) + 16 - view_h(a)); }
  size_t columns = 0;
  for (const Line& line : lines) {
    if (!line.empty()) { columns = std::max(columns, line.back().column + line.back().text.size()); }
  }
  float view = a.gfx.width_dip() - code_left(a) - 16;
  return std::max(0.0f, (columns + 2) * a.char_w - view);
}

Rect thumb_rect(const App& a, bool horizontal) {
  float max = max_scroll(a, horizontal);
  if (max <= 0) { return {}; }
  float start = track_start(a, horizontal);
  float track = track_length(a, horizontal);
  float view = horizontal ? track : view_h(a);
  float size = std::max(32.0f, track * view / (view + max));
  float at = start + (track - size) * (horizontal ? a.code_scroll_x : a.code_scroll) / max;
  if (horizontal) { return {at, a.gfx.height_dip() - theme::SCROLL_W + 1 / a.dpi, size, theme::SCROLL_W - 1 / a.dpi}; }
  return {a.gfx.width_dip() - theme::SCROLL_W + 1 / a.dpi, at, theme::SCROLL_W - 1 / a.dpi, size};
}

bool on_track(const App& a, bool horizontal, float x, float y) {
  if (max_scroll(a, horizontal) <= 0) { return false; }
  if (horizontal) { return x >= tab_bar_x(a) && y >= a.gfx.height_dip() - theme::SCROLL_W; }
  return y >= code_top(a) && x >= a.gfx.width_dip() - theme::SCROLL_W;
}

void drag_bar(App& a, bool horizontal, float x, float y) {
  Rect thumb = thumb_rect(a, horizontal);
  float start = track_start(a, horizontal);
  float travel = std::max(1.0f, track_length(a, horizontal) - (horizontal ? thumb.w : thumb.h));
  float max = max_scroll(a, horizontal);
  float value = ((horizontal ? x : y) - a.grab - start) / travel * max;
  (horizontal ? a.code_scroll_x : a.code_scroll) = std::clamp(value, 0.0f, max);
}

void press_bar(App& a, bool horizontal, float x, float y) {
  Rect thumb = thumb_rect(a, horizontal);
  float at = horizontal ? x : y;
  float from = horizontal ? thumb.x : thumb.y;
  float size = horizontal ? thumb.w : thumb.h;
  a.grab = at >= from && at < from + size ? at - from : size * 0.5f;
  drag_bar(a, horizontal, x, y);
}

void draw_bars(App& a) {
  float w = a.gfx.width_dip(), h = a.gfx.height_dip();
  float line = 1 / a.dpi, size = theme::SCROLL_W;
  bool vertical = max_scroll(a, false) > 0;
  bool sideways = max_scroll(a, true) > 0;

  if (sideways) {
    a.gfx.draw_rect(tab_bar_x(a), h - size, w - tab_bar_x(a), size, theme::BACKGROUND);
    a.gfx.draw_rect(tab_bar_x(a), h - size, w - tab_bar_x(a), line, theme::HAIRLINE);
  }
  if (vertical) {
    a.gfx.draw_rect(w - size, code_top(a), size, h - code_top(a), theme::BACKGROUND);
    a.gfx.draw_rect(w - size, code_top(a), line, h - code_top(a), theme::HAIRLINE);
  }

  for (bool horizontal : {false, true}) {
    Rect r = thumb_rect(a, horizontal);
    if (r.w <= 0) { continue; }
    bool hot = a.pressed == Target{Part::Bar, int(horizontal)} || a.hover == Target{Part::Bar, int(horizontal)};
    a.gfx.draw_rect(r.x, r.y, r.w, r.h, hot ? theme::SCROLL_HOVER : theme::SCROLL);
  }
}

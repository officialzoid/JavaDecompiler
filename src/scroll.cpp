#include "app.h"

#include <algorithm>

float code_top(const App& a) { return theme::TOP + (a.search_open ? theme::SEARCH_H : 0.0f); }

float max_scroll(const App& a, bool horizontal) {
  if (a.active < 0) { return 0.0f; }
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
  float start = horizontal ? code_left(a) : code_top(a);
  float track = (horizontal ? a.gfx.width_dip() : a.gfx.height_dip()) - start - 18;
  float view = horizontal ? track : view_h(a);
  float size = std::max(32.0f, track * view / (view + max));
  float at = start + (track - size) * (horizontal ? a.code_scroll_x : a.code_scroll) / max;
  if (horizontal) { return {at, a.gfx.height_dip() - 14, size, 6}; }
  return {a.gfx.width_dip() - 14, at, 6, size};
}

bool on_track(const App& a, bool horizontal, float x, float y) {
  if (max_scroll(a, horizontal) <= 0) { return false; }
  if (horizontal) { return x >= code_left(a) && y >= a.gfx.height_dip() - 18; }
  return y >= code_top(a) && x >= a.gfx.width_dip() - 18;
}

void drag_bar(App& a, bool horizontal, float x, float y) {
  Rect thumb = thumb_rect(a, horizontal);
  float start = horizontal ? code_left(a) : code_top(a);
  float track = (horizontal ? a.gfx.width_dip() : a.gfx.height_dip()) - start - 18;
  float travel = std::max(1.0f, track - (horizontal ? thumb.w : thumb.h));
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
  for (bool horizontal : {false, true}) {
    bool dragging = a.pressed == Target{Part::Bar, int(horizontal)};
    if (!horizontal && !dragging && !a.show_code_scroll && !a.near_code_scroll) { continue; }
    Rect r = thumb_rect(a, horizontal);
    if (r.w <= 0) { continue; }
    bool hot = dragging || a.hover == Target{Part::Bar, int(horizontal)};
    a.gfx.draw_rect(r.x, r.y, r.w, r.h, theme::MUTED.opacity(hot ? 0.8f : 0.45f), 3);
  }
}

#include "app.h"

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace {

std::wstring line_text(const Line& line) {
  std::wstring text;
  for (const Span& span : line) { text += span.text; }
  return text;
}

bool before(const Pos& a, const Pos& b) {
  return a.line != b.line ? a.line < b.line : a.column < b.column;
}

bool is_word(wchar_t c) { return std::iswalnum(c) || c == L'_'; }

}

float line_height(const App& a) { return std::round(theme::LINE_H * a.zoom); }
float code_left(const App& a) { return tab_bar_x(a) + 60 * a.zoom; }

Pos position_at(const App& a, float x, float y) {
  const auto& lines = tab_file(a, a.active).lines;
  if (lines.empty()) { return {}; }
  int line = int(std::floor((y - code_top(a) + a.code_scroll) / line_height(a)));
  line = std::clamp(line, 0, int(lines.size()) - 1);
  int column = int(std::round((x - code_left(a) + a.code_scroll_x) / a.char_w));
  return {line, std::clamp(column, 0, int(line_text(lines[line]).size()))};
}

void select_at(App& a, Pos pos, int clicks, bool extend) {
  a.clicks = clicks;
  if (!extend) { a.press = pos; }
  if (extend) { a.caret = pos; }
  else { drag_to(a, pos); }
}

void drag_to(App& a, Pos pos) {
  const auto& lines = tab_file(a, a.active).lines;
  if (lines.empty()) { return; }
  auto unit = [&](Pos at) {
    std::wstring text = line_text(lines[at.line]);
    int from = at.column, to = at.column;
    if (a.clicks == 2) {
      while (from > 0 && is_word(text[from - 1])) { --from; }
      while (to < int(text.size()) && is_word(text[to])) { ++to; }
    } else if (a.clicks == 3) {
      from = 0;
      to = int(text.size());
    }
    return std::pair<Pos, Pos>{{at.line, from}, {at.line, to}};
  };
  auto pressed = unit(a.press);
  auto current = unit(pos);
  bool backward = before(pos, a.press);
  a.anchor = backward ? pressed.second : pressed.first;
  a.caret = backward ? current.first : current.second;
}

void select_all(App& a) {
  const auto& lines = tab_file(a, a.active).lines;
  if (lines.empty()) { return; }
  a.anchor = {};
  a.caret = {int(lines.size()) - 1, int(line_text(lines.back()).size())};
}

void copy_selection(const App& a) {
  Pos from = a.anchor, to = a.caret;
  if (before(to, from)) { std::swap(from, to); }
  if (a.active < 0 || !before(from, to)) { return; }
  const auto& lines = tab_file(a, a.active).lines;
  std::wstring out;
  for (int i = from.line; i <= to.line; ++i) {
    std::wstring text = line_text(lines[i]);
    size_t start = i == from.line ? from.column : 0;
    size_t end = i == to.line ? to.column : text.size();
    out += text.substr(start, end - start);
    if (i != to.line) { out += L"\r\n"; }
  }
  set_clipboard(a.hwnd, out);
}

void set_clipboard(HWND hwnd, const std::wstring& out) {
  if (!OpenClipboard(hwnd)) { return; }
  EmptyClipboard();
  size_t bytes = (out.size() + 1) * sizeof(wchar_t);
  if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
    memcpy(GlobalLock(memory), out.c_str(), bytes);
    GlobalUnlock(memory);
    if (!SetClipboardData(CF_UNICODETEXT, memory)) { GlobalFree(memory); }
  }
  CloseClipboard();
}

void draw_selection(App& a) {
  Pos from = a.anchor, to = a.caret;
  if (before(to, from)) { std::swap(from, to); }
  if (!before(from, to)) { return; }
  const auto& lines = tab_file(a, a.active).lines;
  float height = line_height(a);
  float previous_left = 0, previous_right = 0;
  int first = std::max(from.line, int(a.code_scroll / height) - 1);
  for (int i = first; i <= to.line && i < int(lines.size()); ++i) {
    float y = code_top(a) + i * height - a.code_scroll;
    if (y > a.gfx.height_dip()) { break; }
    int start = i == from.line ? from.column : 0;
    float end = i == to.line ? float(to.column) : line_text(lines[i]).size() + 0.6f;
    float left = code_left(a) - a.code_scroll_x + start * a.char_w;
    float right = code_left(a) - a.code_scroll_x + end * a.char_w;
    a.gfx.draw_rect(left, y, right - left, height, theme::SELECTION, 4);
    float join_left = std::max(left, previous_left);
    float join_right = std::min(right, previous_right);
    if (i > first && join_right > join_left) {
      a.gfx.draw_rect(join_left, y - 4, join_right - join_left, 8, theme::SELECTION);
    }
    previous_left = left;
    previous_right = right;
  }
}

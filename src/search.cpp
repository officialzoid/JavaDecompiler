#include "app.h"

#include <algorithm>
#include <cwctype>
#include <regex>

namespace {

Rect box_rect(const App& a) {
  float left = tab_bar_x(a) + 12;
  float width = std::clamp(a.gfx.width_dip() - left - 190, 160.0f, 440.0f);
  return {left, theme::TOP + theme::BAR_H + 4, width, 28};
}

Rect button_rect(const App& a, int i) {
  Rect box = box_rect(a);
  if (i <= 3) { return {box.x + box.w - 78 + (i - 1) * 25, box.y + 3, 22, 22}; }
  if (i <= 5) { return {box.x + box.w + 8 + (i - 4) * 26, box.y + 2, 24, 24}; }
  return {a.gfx.width_dip() - 40, box.y + 2, 24, 24};
}

std::wstring lowered(std::wstring text) {
  for (wchar_t& c : text) { c = wchar_t(std::towlower(c)); }
  return text;
}

bool is_word(wchar_t c) { return std::iswalnum(c) || c == L'_'; }

int index_at(App& a, float x) {
  float start = box_rect(a).x + 10;
  int best = 0;
  float distance = 1e9f;
  for (int i = 0; i <= int(a.query.size()); ++i) {
    float d = std::fabs(start + a.gfx.measure_text(a.query.substr(0, i), 12.5f) - x);
    if (d < distance) {
      distance = d;
      best = i;
    }
  }
  return best;
}

void reveal(App& a) {
  if (a.current < 0) { return; }
  const Match& m = a.matches[a.current];
  float y = m.line * line_height(a);
  if (y < a.code_scroll || y > a.code_scroll + view_h(a) - 2 * line_height(a)) {
    a.code_scroll = std::clamp(y - view_h(a) * 0.4f, 0.0f, max_scroll(a, false));
  }
  float view = a.gfx.width_dip() - code_left(a) - 24;
  float from = m.from * a.char_w, to = m.to * a.char_w;
  if (from < a.code_scroll_x || to > a.code_scroll_x + view) {
    a.code_scroll_x = std::clamp(from - view * 0.3f, 0.0f, max_scroll(a, true));
  }
}

void replace_selection(App& a, const std::wstring& text) {
  int from = std::min(a.query_anchor, a.query_caret);
  int to = std::max(a.query_anchor, a.query_caret);
  a.query.replace(from, to - from, text);
  a.query_anchor = a.query_caret = from + int(text.size());
  find_matches(a);
}

}

void find_matches(App& a) {
  a.matches.clear();
  a.current = -1;
  a.bad_regex = false;
  a.dirty = true;
  if (!a.search_open || a.active < 0 || a.query.empty()) { return; }

  std::wregex pattern;
  if (a.use_regex) {
    try {
      auto flags = std::regex::ECMAScript;
      if (!a.match_case) { flags |= std::regex::icase; }
      pattern.assign(a.query, flags);
    } catch (const std::regex_error&) {
      a.bad_regex = true;
      return;
    }
  }

  const auto& lines = tab_file(a, a.active).lines;
  std::wstring needle = a.match_case ? a.query : lowered(a.query);
  for (int i = 0; i < int(lines.size()) && a.matches.size() < 10000; ++i) {
    std::wstring text;
    for (const Span& span : lines[i]) { text += span.text; }
    auto add = [&](size_t from, size_t length) {
      size_t to = from + length;
      bool joined = (from > 0 && is_word(text[from - 1])) || (to < text.size() && is_word(text[to]));
      if (length > 0 && !(a.whole_word && joined)) { a.matches.push_back({i, int(from), int(to)}); }
    };
    if (a.use_regex) {
      try {
        for (std::wsregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it) {
          add(size_t(it->position()), size_t(it->length()));
        }
      } catch (const std::regex_error&) {
        a.bad_regex = true;
        return;
      }
    } else {
      std::wstring hay = a.match_case ? text : lowered(text);
      for (size_t at = hay.find(needle); at != std::wstring::npos; at = hay.find(needle, at + needle.size())) {
        add(at, needle.size());
      }
    }
  }
  if (!a.matches.empty()) { a.current = 0; }
  reveal(a);
}

void step_match(App& a, int direction) {
  int count = int(a.matches.size());
  if (count == 0) { return; }
  a.current = (a.current + direction + count) % count;
  reveal(a);
  a.dirty = true;
}

void open_search(App& a) {
  if (a.active < 0) { return; }
  a.search_open = a.search_focus = true;
  a.query_anchor = 0;
  a.query_caret = int(a.query.size());
  find_matches(a);
}

void close_search(App& a) {
  a.search_open = a.search_focus = false;
  find_matches(a);
}

int search_hit(const App& a, float x, float y) {
  if (!a.search_open || a.active < 0) { return -1; }
  for (int i = 1; i <= 6; ++i) {
    if (button_rect(a, i).contains(x, y)) { return i; }
  }
  return box_rect(a).contains(x, y) ? 0 : -1;
}

void press_search(App& a, float x, bool extend) {
  a.search_focus = true;
  a.query_caret = index_at(a, x);
  if (!extend) { a.query_anchor = a.query_caret; }
}

void activate_search(App& a, int i) {
  if (i == 1) { a.match_case = !a.match_case; }
  if (i == 2) { a.whole_word = !a.whole_word; }
  if (i == 3) { a.use_regex = !a.use_regex; }
  if (i >= 1 && i <= 3) { find_matches(a); }
  if (i == 4) { step_match(a, -1); }
  if (i == 5) { step_match(a, 1); }
  if (i == 6) { close_search(a); }
}

void search_char(App& a, wchar_t c) {
  if (c >= 32 && c != 127) { replace_selection(a, std::wstring(1, c)); }
}

void search_key(App& a, WPARAM key) {
  bool ctrl = GetKeyState(VK_CONTROL) < 0;
  bool shift = GetKeyState(VK_SHIFT) < 0;
  bool selected = a.query_anchor != a.query_caret;
  int size = int(a.query.size());
  int from = std::min(a.query_anchor, a.query_caret);
  int to = std::max(a.query_anchor, a.query_caret);
  auto move = [&](int target) {
    a.query_caret = std::clamp(target, 0, size);
    if (!shift) { a.query_anchor = a.query_caret; }
  };

  if (key == VK_RETURN) { step_match(a, shift ? -1 : 1); }
  else if (key == VK_LEFT) { move(a.query_caret - 1); }
  else if (key == VK_RIGHT) { move(a.query_caret + 1); }
  else if (key == VK_HOME) { move(0); }
  else if (key == VK_END) { move(size); }
  else if (key == VK_BACK || key == VK_DELETE) {
    if (!selected) { a.query_anchor = std::clamp(a.query_caret + (key == VK_BACK ? -1 : 1), 0, size); }
    replace_selection(a, L"");
  } else if (ctrl && key == 'A') {
    a.query_anchor = 0;
    a.query_caret = size;
  } else if (ctrl && (key == 'C' || key == 'X') && selected) {
    set_clipboard(a.hwnd, a.query.substr(from, to - from));
    if (key == 'X') { replace_selection(a, L""); }
  } else if (ctrl && key == 'V' && OpenClipboard(a.hwnd)) {
    std::wstring text;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
      if (auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
        text = chars;
        GlobalUnlock(data);
      }
    }
    CloseClipboard();
    replace_selection(a, text.substr(0, text.find_first_of(L"\r\n")));
  }
  a.dirty = true;
}

void draw_search(App& a) {
  if (!a.search_open || a.active < 0) { return; }
  float left = tab_bar_x(a);
  float width = a.gfx.width_dip() - left;
  a.gfx.draw_rect(left + 1, theme::TOP, width, theme::SEARCH_H, theme::BACKGROUND);
  a.gfx.draw_text(tab_file(a, a.active).name, left + 14, theme::TOP, width - 28, theme::BAR_H, 12.5f, theme::MUTED);
  a.gfx.draw_rect(left, theme::TOP + theme::SEARCH_H - 1, width, 1 / a.dpi, theme::HAIRLINE);

  Rect box = box_rect(a);
  a.gfx.draw_rect(box.x, box.y, box.w, box.h, a.search_focus ? theme::MUTED : theme::HAIRLINE, theme::RADIUS);
  a.gfx.draw_rect(box.x + 1, box.y + 1, box.w - 2, box.h - 2, theme::BACKGROUND, theme::RADIUS - 1);
  a.gfx.push_clip(box.x + 8, box.y, box.w - 90, box.h);
  float caret = box.x + 10 + a.gfx.measure_text(a.query.substr(0, a.query_caret), 12.5f);
  float anchor = box.x + 10 + a.gfx.measure_text(a.query.substr(0, a.query_anchor), 12.5f);
  if (a.search_focus && caret != anchor) {
    a.gfx.draw_rect(std::min(caret, anchor), box.y + 6, std::fabs(caret - anchor), 16, theme::SELECTION, 3);
  }
  bool empty = a.query.empty();
  a.gfx.draw_text(empty ? L"Search..." : a.query, box.x + 10, box.y, 0, box.h, 12.5f, empty ? theme::MUTED : theme::TEXT);
  if (a.search_focus) { a.gfx.draw_rect(caret, box.y + 7, 1, 14, theme::TEXT); }
  a.gfx.pop_clip();

  const std::string* icons[] = {&a.icons.match_case, &a.icons.whole_word, &a.icons.regex,
                                &a.icons.left, &a.icons.right, &a.icons.close};
  bool toggled[] = {a.match_case, a.whole_word, a.use_regex};
  for (int i = 1; i <= 6; ++i) {
    Rect r = button_rect(a, i);
    bool enabled = (i != 4 && i != 5) || !a.matches.empty();
    if (i <= 3 && toggled[i - 1]) { a.gfx.draw_rect(r.x, r.y, r.w, r.h, theme::SELECTION, theme::RADIUS); }
    else if (enabled && a.hover == Target{Part::Search, i}) { a.gfx.draw_rect(r.x, r.y, r.w, r.h, theme::HOVER, theme::RADIUS); }
    a.gfx.draw_svg(icons[i - 1]->c_str(), r.x + (r.w - 15) * 0.5f, r.y + (r.h - 15) * 0.5f, 15,
                   enabled ? theme::TEXT : theme::DISABLED);
  }
  std::wstring count = a.bad_regex ? L"Bad regex"
                                   : std::to_wstring(a.current + 1) + L"/" + std::to_wstring(a.matches.size());
  a.gfx.draw_text(count, box.x + box.w + 66, box.y, 90, box.h, 12.0f, theme::MUTED);
}

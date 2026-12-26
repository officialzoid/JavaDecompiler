#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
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
  if (!a.search_open || a.active < 0 || is_search_tab(a)) { return; }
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

namespace {

constexpr size_t MAX_PROJECT_MATCHES = 10000;
constexpr float PS_BOX_H = 28.0f;

std::string to_utf8(const std::wstring& s) {
  if (s.empty()) { return {}; }
  int size = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
  std::string out(size_t(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), size, nullptr, nullptr);
  return out;
}

std::string lower_ascii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') { c = char(c + 32); }
  }
  return s;
}

const uint8_t* lower_lut() {
  static uint8_t lut[256] = {};
  static bool init = false;
  if (!init) {
    for (int i = 0; i < 256; ++i) { lut[i] = uint8_t(i >= 'A' && i <= 'Z' ? i + 32 : i); }
    init = true;
  }
  return lut;
}

bool is_ascii(const std::string& s) {
  for (unsigned char c : s) {
    if (c >= 0x80) { return false; }
  }
  return true;
}

bool is_word_byte(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

int utf8_to_col(const std::string& text, size_t start, size_t pos) {
  int col = 0;
  for (size_t i = start; i < pos; ++i) {
    unsigned char c = static_cast<unsigned char>(text[i]);
    if ((c & 0xC0) != 0x80) { col += c >= 0xF0 ? 2 : 1; }
  }
  return col;
}

bool glob_match(const std::string& pat, const std::string& str) {
  size_t pn = pat.size(), sn = str.size();
  std::vector<uint8_t> prev(sn + 1, 0), cur(sn + 1, 0);
  prev[0] = 1;
  for (size_t i = 0; i < pn;) {
    std::fill(cur.begin(), cur.end(), 0);
    if (i + 2 < pn && pat[i] == '*' && pat[i + 1] == '*' && pat[i + 2] == '/') {
      for (size_t j = 0; j <= sn; ++j) {
        if (prev[j]) {
          cur[j] = 1;
          for (size_t k = j; k < sn; ++k) {
            if (str[k] == '/') { cur[k + 1] = 1; }
          }
        }
      }
      i += 3;
    } else if (i + 1 < pn && pat[i] == '*' && pat[i + 1] == '*') {
      bool seen = false;
      for (size_t j = 0; j <= sn; ++j) {
        if (prev[j]) { seen = true; }
        if (seen) { cur[j] = 1; }
      }
      i += 2;
    } else if (pat[i] == '*') {
      for (size_t j = 0; j <= sn; ++j) {
        if (prev[j]) { cur[j] = 1; }
        else if (j > 0 && cur[j - 1] && str[j - 1] != '/') { cur[j] = 1; }
      }
      ++i;
    } else if (pat[i] == '?') {
      for (size_t j = 1; j <= sn; ++j) {
        if (prev[j - 1] && str[j - 1] != '/') { cur[j] = 1; }
      }
      ++i;
    } else {
      char pc = pat[i];
      for (size_t j = 1; j <= sn; ++j) {
        if (prev[j - 1] && str[j - 1] == pc) { cur[j] = 1; }
      }
      ++i;
    }
    prev.swap(cur);
  }
  return prev[sn] != 0;
}

std::vector<std::string> parse_globs(const std::wstring& raw) {
  std::string s = lower_ascii(to_utf8(raw));
  std::replace(s.begin(), s.end(), '\\', '/');
  std::vector<std::string> out;
  for (size_t p = 0; p < s.size();) {
    size_t q = s.find_first_of(",; \t", p);
    std::string tok = q == std::string::npos ? s.substr(p) : s.substr(p, q - p);
    if (!tok.empty()) { out.push_back(std::move(tok)); }
    if (q == std::string::npos) { break; }
    p = q + 1;
  }
  return out;
}

bool match_pattern(const std::string& pat, const IndexedFile& f) {
  if (pat.find_first_of("*?") == std::string::npos) {
    return f.path_lower.find(pat) != std::string::npos;
  }
  if (pat.find('/') != std::string::npos) {
    return glob_match(pat, f.path_lower);
  }
  return glob_match(pat, f.name_lower);
}

bool file_allowed(const IndexedFile& f, const std::vector<std::string>& includes, const std::vector<std::string>& excludes) {
  if (!includes.empty()) {
    bool ok = false;
    for (const auto& p : includes) {
      if (match_pattern(p, f)) { ok = true; break; }
    }
    if (!ok) { return false; }
  }
  for (const auto& p : excludes) {
    if (match_pattern(p, f)) { return false; }
  }
  return true;
}

IndexedFile build_indexed_file(const SourceFile& src, int index) {
  IndexedFile f;
  f.file = index;
  f.path_lower = lower_ascii(src.path);
  std::replace(f.path_lower.begin(), f.path_lower.end(), '\\', '/');
  size_t slash = f.path_lower.rfind('/');
  f.name_lower = slash == std::string::npos ? f.path_lower : f.path_lower.substr(slash + 1);
  size_t est = 0;
  for (const Line& line : src.lines) {
    for (const Span& span : line) { est += span.text.size(); }
    ++est;
  }
  f.text.reserve(est);
  f.line_starts.reserve(src.lines.size() + 1);
  for (const Line& line : src.lines) {
    f.line_starts.push_back(uint32_t(f.text.size()));
    for (const Span& span : line) { f.text += to_utf8(span.text); }
    f.text.push_back('\n');
  }
  f.line_starts.push_back(uint32_t(f.text.size()));
  return f;
}

void ensure_index(App& a) {
  if (a.ps.indexed) { return; }
  a.ps.index.clear();
  a.ps.index.reserve(a.project.files.size());
  for (int i = 0; i < int(a.project.files.size()); ++i) {
    if (a.project.files[i].loaded && !a.project.files[i].is_bytecode && !a.project.files[i].lines.empty()) {
      a.ps.index.push_back(build_indexed_file(a.project.files[i], i));
    }
  }
  a.ps.indexed = true;
}

Rect ps_query_rect(const App& a) {
  float left = tab_bar_x(a) + 12.0f;
  float width = std::clamp(a.gfx.width_dip() - left - 191.0f, 160.0f, 620.0f);
  return {left, theme::TOP + 10.0f, width, PS_BOX_H};
}

Rect ps_field_rect(const App& a, int field) {
  Rect q = ps_query_rect(a);
  if (field == 0) { return q; }
  float gap = 8.0f;
  float half = (q.w - gap) * 0.5f;
  float y = theme::TOP + 52.0f;
  return field == 1 ? Rect{q.x, y, half, PS_BOX_H} : Rect{q.x + half + gap, y, half, PS_BOX_H};
}

Rect ps_button_rect(const App& a, int i) {
  Rect box = ps_query_rect(a);
  if (i <= 3) { return {box.x + box.w - 78 + (i - 1) * 25, box.y + 3, 22, 22}; }
  if (i == 4) { return {box.x + box.w + 8, box.y + 1, 26, 26}; }
  if (i == 5) { return {box.x + box.w + 51, box.y + 2, 24, 24}; }
  return {box.x + box.w + 77, box.y + 2, 24, 24};
}

int ps_field_to_id(int field) { return field == 0 ? 0 : field == 1 ? 7 : 8; }

int ps_index_at(App& a, int field, float x) {
  Rect r = ps_field_rect(a, field);
  float start = r.x + 10.0f - a.ps.scroll_x[field];
  const std::wstring& text = a.ps.fields[field];
  int best = 0;
  float distance = 1e9f;
  for (int i = 0; i <= int(text.size()); ++i) {
    float d = std::fabs(start + a.gfx.measure_text(text.substr(0, i), 12.5f) - x);
    if (d < distance) {
      distance = d;
      best = i;
    }
  }
  return best;
}

void ps_keep_caret_visible(App& a, int field) {
  Rect r = ps_field_rect(a, field);
  float avail = r.w - (field == 0 ? 94.0f : 20.0f);
  float cx = a.gfx.measure_text(a.ps.fields[field].substr(0, a.ps.caret[field]), 12.5f);
  if (cx < a.ps.scroll_x[field]) { a.ps.scroll_x[field] = cx; }
  else if (cx > a.ps.scroll_x[field] + avail) { a.ps.scroll_x[field] = cx - avail; }
  a.ps.scroll_x[field] = std::max(0.0f, a.ps.scroll_x[field]);
}

void ps_replace_selection(App& a, int field, const std::wstring& text) {
  std::wstring& s = a.ps.fields[field];
  int from = std::min(a.ps.anchor[field], a.ps.caret[field]);
  int to = std::max(a.ps.anchor[field], a.ps.caret[field]);
  s.replace(from, to - from, text);
  a.ps.anchor[field] = a.ps.caret[field] = from + int(text.size());
  ps_keep_caret_visible(a, field);
  a.ps.dirty_query = true;
  SetTimer(a.hwnd, PS_TIMER, 60, nullptr);
  a.dirty = true;
}

void build_card_chunks(App& a, SearchCard& card) {
  card.chunks.clear();
  if (card.match_count == 0) { return; }
  int total = int(a.project.files[card.file].lines.size());
  if (total <= 0) { return; }
  for (int i = card.first_match; i < card.first_match + card.match_count; ++i) {
    int line = a.ps.matches[i].line;
    int from = std::max(0, line - 2);
    int to = std::min(total - 1, line + 2);
    if (to - from + 1 < 5 && total >= 5) {
      if (from == 0) { to = std::min(total - 1, 4); }
      else if (to == total - 1) { from = std::max(0, total - 5); }
    }
    if (!card.chunks.empty() && from <= card.chunks.back().to + 1) {
      card.chunks.back().to = std::max(card.chunks.back().to, to);
    } else {
      card.chunks.push_back({from, to, 0.0f});
    }
  }
}

void reveal_project_match(App& a) {
  if (a.ps.current < 0 || a.ps.current >= int(a.ps.matches.size())) { return; }
  const Match& m = a.ps.matches[a.ps.current];
  for (SearchCard& card : a.ps.cards) {
    if (a.ps.current >= card.first_match && a.ps.current < card.first_match + card.match_count) {
      if (!card.open) {
        card.open = true;
        a.ps.collapsed.erase(card.file);
        layout_project_search(a);
      }
      float height = line_height(a);
      float target_y = card.y + theme::CARD_HEADER_H;
      for (const SearchChunk& chunk : card.chunks) {
        if (m.line >= chunk.from && m.line <= chunk.to) {
          target_y = chunk.y + (m.line - chunk.from) * height;
          break;
        }
      }
      if (target_y < a.code_scroll || target_y > a.code_scroll + view_h(a) - 2 * height) {
        a.code_scroll = std::clamp(target_y - view_h(a) * 0.4f, 0.0f, max_scroll(a, false));
        a.ps.scroll_y = a.code_scroll;
      }
      break;
    }
  }
}

std::wstring card_dir_label(const std::string& path) {
  std::string p = path;
  std::replace(p.begin(), p.end(), '\\', '/');
  size_t slash = p.rfind('/');
  return slash == std::string::npos ? std::wstring() : widen(p.substr(0, slash));
}

size_t find_ci_ascii(const std::string& text, size_t from, size_t to, const std::string& needle, const uint8_t* lut) {
  size_t n = needle.size();
  if (n == 0 || from + n > to) { return std::string::npos; }
  uint8_t first = uint8_t(needle[0]);
  size_t limit = to - n;
  for (size_t i = from; i <= limit; ++i) {
    if (lut[uint8_t(text[i])] != first) { continue; }
    size_t k = 1;
    while (k < n && lut[uint8_t(text[i + k])] == uint8_t(needle[k])) { ++k; }
    if (k == n) { return i; }
  }
  return std::string::npos;
}

}

bool is_search_tab(const App& a, int index) {
  return index >= 0 && index < int(a.tabs.size()) && a.tabs[index] == SEARCH_TAB;
}

bool is_search_tab(const App& a) { return is_search_tab(a, a.active); }

float project_search_h(const App& a) {
  return a.ps.filters_open ? theme::PROJECT_SEARCH_H : theme::PROJECT_SEARCH_HALF_H;
}

void reset_project_search(App& a) {
  KillTimer(a.hwnd, PS_TIMER);
  a.ps.index.clear();
  a.ps.index.shrink_to_fit();
  a.ps.indexed = false;
  a.ps.matches.clear();
  a.ps.cards.clear();
  a.ps.collapsed.clear();
  a.ps.current = -1;
  a.ps.bad_regex = false;
  a.ps.dirty_query = false;
  a.ps.scroll_y = 0.0f;
  a.ps.total_h = 0.0f;
  a.ps.layout_zoom = 0.0f;
}

void index_single_file(App& a, int file) {
  if (!a.ps.indexed || file < 0 || file >= int(a.project.files.size())) { return; }
  for (const IndexedFile& f : a.ps.index) {
    if (f.file == file) { return; }
  }
  const SourceFile& src = a.project.files[file];
  if (src.loaded && !src.is_bytecode && !src.lines.empty()) {
    a.ps.index.push_back(build_indexed_file(src, file));
  }
}

void layout_project_search(App& a) {
  float height = line_height(a);
  float y = 12.0f;
  for (SearchCard& card : a.ps.cards) {
    card.y = y;
    if (card.open) {
      float cy = y + theme::CARD_HEADER_H;
      for (size_t k = 0; k < card.chunks.size(); ++k) {
        cy += k > 0 ? 9.0f : 6.0f;
        card.chunks[k].y = cy;
        cy += (card.chunks[k].to - card.chunks[k].from + 1) * height;
      }
      card.height = (cy + 6.0f) - y;
    } else {
      card.height = theme::CARD_HEADER_H;
    }
    y += card.height + 10.0f;
  }
  a.ps.total_h = a.ps.cards.empty() ? 0.0f : y + 2.0f;
  a.ps.layout_zoom = a.zoom;
}

void run_project_search(App& a) {
  KillTimer(a.hwnd, PS_TIMER);
  a.ps.dirty_query = false;
  a.ps.matches.clear();
  a.ps.cards.clear();
  a.ps.current = -1;
  a.ps.bad_regex = false;
  a.ps.total_h = 0.0f;
  a.dirty = true;

  const std::wstring& query = a.ps.fields[0];
  if (query.empty() || a.project.files.empty()) { return; }

  ensure_index(a);
  auto includes = parse_globs(a.ps.fields[1]);
  auto excludes = parse_globs(a.ps.fields[2]);

  std::regex re;
  std::wregex wre;
  std::string needle_utf8 = to_utf8(query);
  bool ascii_query = is_ascii(needle_utf8);
  std::string needle_lower = lower_ascii(needle_utf8);
  std::wstring needle_wide = a.ps.match_case ? query : [&] {
    std::wstring w = query;
    for (wchar_t& c : w) { c = wchar_t(std::towlower(c)); }
    return w;
  }();
  const uint8_t* lut = lower_lut();

  if (a.ps.use_regex) {
    try {
      auto flags = std::regex::ECMAScript;
      if (!a.ps.match_case) { flags |= std::regex::icase; }
      if (ascii_query) { re.assign(needle_utf8, flags); }
      else { wre.assign(query, flags); }
    } catch (const std::regex_error&) {
      a.ps.bad_regex = true;
      return;
    }
  }

  for (const IndexedFile& f : a.ps.index) {
    if (a.ps.matches.size() >= MAX_PROJECT_MATCHES) { break; }
    if (!file_allowed(f, includes, excludes)) { continue; }
    int first_match = int(a.ps.matches.size());
    int line_count = int(f.line_starts.size()) - 1;

    if (!a.ps.use_regex && ascii_query) {
      size_t pos = 0;
      size_t total = f.text.size();
      int line = 0;
      const std::string& ndl = a.ps.match_case ? needle_utf8 : needle_lower;
      while (pos < total && a.ps.matches.size() < MAX_PROJECT_MATCHES) {
        size_t at = a.ps.match_case ? f.text.find(ndl, pos) : find_ci_ascii(f.text, pos, total, ndl, lut);
        if (at == std::string::npos) { break; }
        size_t end = at + ndl.size();
        while (line + 1 < line_count && f.line_starts[line + 1] <= at) { ++line; }
        size_t ls = f.line_starts[line];
        size_t le = f.line_starts[line + 1];
        if (le > ls && f.text[le - 1] == '\n') { --le; }
        if (end <= le) {
          bool joined = a.ps.whole_word &&
                        ((at > ls && is_word_byte(uint8_t(f.text[at - 1]))) ||
                         (end < le && is_word_byte(uint8_t(f.text[end]))));
          if (!joined) {
            a.ps.matches.push_back({line, utf8_to_col(f.text, ls, at), utf8_to_col(f.text, ls, end)});
          }
        }
        pos = at + std::max<size_t>(1, ndl.size());
      }
    } else if (a.ps.use_regex && ascii_query) {
      const char* base = f.text.data();
      for (int line = 0; line < line_count && a.ps.matches.size() < MAX_PROJECT_MATCHES; ++line) {
        size_t ls = f.line_starts[line];
        size_t le = f.line_starts[line + 1];
        if (le > ls && f.text[le - 1] == '\n') { --le; }
        if (ls == le) { continue; }
        try {
          std::cregex_iterator it(base + ls, base + le, re), end;
          for (; it != end && a.ps.matches.size() < MAX_PROJECT_MATCHES; ++it) {
            size_t mlen = size_t(it->length());
            if (mlen == 0) { continue; }
            size_t at = ls + size_t(it->position());
            size_t mend = at + mlen;
            bool joined = a.ps.whole_word &&
                          ((at > ls && is_word_byte(uint8_t(f.text[at - 1]))) ||
                           (mend < le && is_word_byte(uint8_t(f.text[mend]))));
            if (!joined) {
              a.ps.matches.push_back({line, utf8_to_col(f.text, ls, at), utf8_to_col(f.text, ls, mend)});
            }
          }
        } catch (const std::regex_error&) {
          a.ps.bad_regex = true;
          return;
        }
      }
    } else {
      const auto& lines = a.project.files[f.file].lines;
      for (int line = 0; line < int(lines.size()) && a.ps.matches.size() < MAX_PROJECT_MATCHES; ++line) {
        std::wstring text;
        for (const Span& span : lines[line]) { text += span.text; }
        auto add = [&](size_t from, size_t len) {
          size_t to = from + len;
          bool joined = a.ps.whole_word &&
                        ((from > 0 && is_word(text[from - 1])) || (to < text.size() && is_word(text[to])));
          if (len > 0 && !joined) { a.ps.matches.push_back({line, int(from), int(to)}); }
        };
        if (a.ps.use_regex) {
          try {
            for (std::wsregex_iterator it(text.begin(), text.end(), wre), end; it != end && a.ps.matches.size() < MAX_PROJECT_MATCHES; ++it) {
              add(size_t(it->position()), size_t(it->length()));
            }
          } catch (const std::regex_error&) {
            a.ps.bad_regex = true;
            return;
          }
        } else {
          std::wstring hay = a.ps.match_case ? text : [&] {
            std::wstring w = text;
            for (wchar_t& c : w) { c = wchar_t(std::towlower(c)); }
            return w;
          }();
          for (size_t at = hay.find(needle_wide); at != std::wstring::npos && a.ps.matches.size() < MAX_PROJECT_MATCHES; at = hay.find(needle_wide, at + needle_wide.size())) {
            add(at, needle_wide.size());
          }
        }
      }
    }

    int count = int(a.ps.matches.size()) - first_match;
    if (count > 0) {
      SearchCard card;
      card.file = f.file;
      card.open = !a.ps.collapsed.contains(f.file);
      card.first_match = first_match;
      card.match_count = count;
      build_card_chunks(a, card);
      a.ps.cards.push_back(std::move(card));
    }
  }

  layout_project_search(a);
  if (!a.ps.matches.empty()) { a.ps.current = 0; }
  a.code_scroll = 0.0f;
  a.ps.scroll_y = 0.0f;
}

void step_project_match(App& a, int direction) {
  int count = int(a.ps.matches.size());
  if (count == 0) { return; }
  a.ps.current = (a.ps.current + direction + count) % count;
  reveal_project_match(a);
  a.dirty = true;
}

int project_search_hit(const App& a, float x, float y) {
  if (!is_search_tab(a)) { return -1; }
  float left = tab_bar_x(a);
  if (x < left || y < theme::TOP || y >= code_top(a)) { return -1; }
  for (int i = 1; i <= 6; ++i) {
    if (ps_button_rect(a, i).contains(x, y)) { return i; }
  }
  if (ps_field_rect(a, 0).contains(x, y)) { return 0; }
  if (a.ps.filters_open) {
    if (ps_field_rect(a, 1).contains(x, y)) { return 7; }
    if (ps_field_rect(a, 2).contains(x, y)) { return 8; }
  }
  return -1;
}

int project_search_card_hit(const App& a, float x, float y, bool& on_header) {
  on_header = false;
  if (!is_search_tab(a) || a.ps.cards.empty()) { return -1; }
  float left = tab_bar_x(a);
  float top = code_top(a);
  if (x < left + theme::CARD_PAD_X || y < top) { return -1; }
  float right = a.gfx.width_dip() - theme::CARD_PAD_X - (max_scroll(a, false) > 0 ? theme::SCROLL_W : 0.0f);
  if (x >= right) { return -1; }
  float doc_y = y - top + a.code_scroll;
  auto it = std::lower_bound(a.ps.cards.begin(), a.ps.cards.end(), doc_y,
                             [](const SearchCard& c, float pos) { return c.y + c.height <= pos; });
  if (it == a.ps.cards.end() || doc_y < it->y) { return -1; }
  on_header = doc_y < it->y + theme::CARD_HEADER_H;
  if (!on_header && !it->open) { return -1; }
  return int(it - a.ps.cards.begin());
}

bool project_search_pick_line(const App& a, int card_idx, float y, int& file, int& line, int& from, int& to) {
  if (card_idx < 0 || card_idx >= int(a.ps.cards.size())) { return false; }
  const SearchCard& card = a.ps.cards[card_idx];
  if (!card.open) { return false; }
  float doc_y = y - code_top(a) + a.code_scroll;
  float height = line_height(a);
  for (const SearchChunk& chunk : card.chunks) {
    float end_y = chunk.y + (chunk.to - chunk.from + 1) * height;
    if (doc_y >= chunk.y && doc_y < end_y) {
      int ln = chunk.from + int((doc_y - chunk.y) / height);
      file = card.file;
      line = std::clamp(ln, chunk.from, chunk.to);
      from = to = 0;
      for (int i = card.first_match; i < card.first_match + card.match_count; ++i) {
        if (a.ps.matches[i].line == line) {
          from = a.ps.matches[i].from;
          to = a.ps.matches[i].to;
          break;
        }
      }
      return true;
    }
  }
  return false;
}

void press_project_search(App& a, int field, float x, bool extend) {
  if (field < 0 || field > 2) { return; }
  a.ps.focus = field;
  a.ps.caret[field] = ps_index_at(a, field, x);
  if (!extend) { a.ps.anchor[field] = a.ps.caret[field]; }
  ps_keep_caret_visible(a, field);
}

void activate_project_search(App& a, int id) {
  if (id == 1) { a.ps.match_case = !a.ps.match_case; }
  else if (id == 2) { a.ps.whole_word = !a.ps.whole_word; }
  else if (id == 3) { a.ps.use_regex = !a.ps.use_regex; }
  else if (id == 4) {
    a.ps.filters_open = !a.ps.filters_open;
    if (!a.ps.filters_open && a.ps.focus > 0) { a.ps.focus = 0; }
    a.code_scroll = std::clamp(a.code_scroll, 0.0f, max_scroll(a, false));
    a.ps.scroll_y = a.code_scroll;
  } else if (id == 5) {
    if (a.ps.dirty_query) { run_project_search(a); }
    else { step_project_match(a, -1); }
  } else if (id == 6) {
    if (a.ps.dirty_query) { run_project_search(a); }
    else { step_project_match(a, 1); }
  }
  if (id >= 1 && id <= 3) { run_project_search(a); }
  a.dirty = true;
}

void project_search_char(App& a, wchar_t c) {
  if (a.ps.focus < 0 || a.ps.focus > 2) { return; }
  if (c >= 32 && c != 127) { ps_replace_selection(a, a.ps.focus, std::wstring(1, c)); }
}

void project_search_key(App& a, WPARAM key) {
  int f = a.ps.focus;
  if (f < 0 || f > 2) { return; }
  bool ctrl = GetKeyState(VK_CONTROL) < 0;
  bool shift = GetKeyState(VK_SHIFT) < 0;
  std::wstring& s = a.ps.fields[f];
  int size = int(s.size());
  bool selected = a.ps.anchor[f] != a.ps.caret[f];
  int from = std::min(a.ps.anchor[f], a.ps.caret[f]);
  int to = std::max(a.ps.anchor[f], a.ps.caret[f]);
  auto move = [&](int target) {
    a.ps.caret[f] = std::clamp(target, 0, size);
    if (!shift) { a.ps.anchor[f] = a.ps.caret[f]; }
    ps_keep_caret_visible(a, f);
  };

  if (key == VK_RETURN) {
    if (a.ps.dirty_query || (a.ps.matches.empty() && !a.ps.fields[0].empty())) { run_project_search(a); }
    else { step_project_match(a, shift ? -1 : 1); }
  } else if (key == VK_LEFT) { move(a.ps.caret[f] - 1); }
  else if (key == VK_RIGHT) { move(a.ps.caret[f] + 1); }
  else if (key == VK_HOME) { move(0); }
  else if (key == VK_END) { move(size); }
  else if (key == VK_BACK || key == VK_DELETE) {
    if (!selected) { a.ps.anchor[f] = std::clamp(a.ps.caret[f] + (key == VK_BACK ? -1 : 1), 0, size); }
    ps_replace_selection(a, f, L"");
  } else if (ctrl && key == 'A') {
    a.ps.anchor[f] = 0;
    a.ps.caret[f] = size;
  } else if (ctrl && (key == 'C' || key == 'X') && selected) {
    set_clipboard(a.hwnd, s.substr(from, to - from));
    if (key == 'X') { ps_replace_selection(a, f, L""); }
  } else if (ctrl && key == 'V' && OpenClipboard(a.hwnd)) {
    std::wstring text;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
      if (auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
        text = chars;
        GlobalUnlock(data);
      }
    }
    CloseClipboard();
    ps_replace_selection(a, f, text.substr(0, text.find_first_of(L"\r\n")));
  }
  a.dirty = true;
}

void toggle_search_card(App& a, int card_idx) {
  if (card_idx < 0 || card_idx >= int(a.ps.cards.size())) { return; }
  SearchCard& card = a.ps.cards[card_idx];
  card.open = !card.open;
  if (card.open) { a.ps.collapsed.erase(card.file); }
  else { a.ps.collapsed.insert(card.file); }
  layout_project_search(a);
  a.code_scroll = std::clamp(a.code_scroll, 0.0f, max_scroll(a, false));
  a.ps.scroll_y = a.code_scroll;
  a.dirty = true;
}

void draw_project_search(App& a) {
  if (a.ps.layout_zoom != a.zoom) { layout_project_search(a); }

  float left = tab_bar_x(a);
  float win_w = a.gfx.width_dip();
  float win_h = a.gfx.height_dip();
  float area_w = win_w - left;
  float top = code_top(a);
  float px = 1.0f / a.dpi;
  bool has_scroll = max_scroll(a, false) > 0;
  float card_x = left + theme::CARD_PAD_X;
  float card_w = std::max(120.0f, area_w - theme::CARD_PAD_X * 2 - (has_scroll ? theme::SCROLL_W : 0.0f));
  float height = line_height(a);
  float gutter = 52.0f * a.zoom;

  a.gfx.push_clip(left, top, area_w, view_h(a));
  if (a.ps.cards.empty()) {
    const wchar_t* msg = a.ps.bad_regex ? L"Invalid regular expression"
                       : a.ps.fields[0].empty() ? L"Search across all files in project"
                       : L"No matches found";
    a.gfx.draw_text(msg, left, top, area_w, view_h(a), 13.0f, theme::MUTED, LatWeight::Regular, LatAlign::Center);
  } else {
    auto it = std::lower_bound(a.ps.cards.begin(), a.ps.cards.end(), a.code_scroll,
                               [](const SearchCard& c, float pos) { return c.y + c.height <= pos; });
    for (; it != a.ps.cards.end(); ++it) {
      int ci = int(it - a.ps.cards.begin());
      float cy = top + it->y - a.code_scroll;
      if (cy > win_h) { break; }
      const SourceFile& file = a.project.files[it->file];

      a.gfx.draw_rect(card_x, cy, card_w, it->height, theme::HAIRLINE, theme::RADIUS);
      a.gfx.draw_rect(card_x + 1, cy + 1, card_w - 2, it->height - 2, theme::BACKGROUND, theme::RADIUS - 1);

      if (a.hover == Target{Part::SearchCard, ci}) {
        a.gfx.draw_rect(card_x + 1, cy + 1, card_w - 2, theme::CARD_HEADER_H - 1, theme::HOVER, theme::RADIUS - 1);
      }

      a.gfx.draw_svg((it->open ? a.icons.down : a.icons.right).c_str(),
                     card_x + 10, cy + (theme::CARD_HEADER_H - 15) * 0.5f, 15, theme::MUTED);
      if (file.kind) {
        a.gfx.draw_svg_colored(kind_icon(a, file.kind).c_str(),
                               card_x + 31, cy + (theme::CARD_HEADER_H - 16) * 0.5f, 16);
      } else {
        a.gfx.draw_svg(a.icons.file.c_str(), card_x + 31, cy + (theme::CARD_HEADER_H - 16) * 0.5f, 16, theme::MUTED);
      }

      std::wstring name = file.kind ? stem(file.name) : file.name;
      std::wstring count_label = std::to_wstring(it->match_count) + (it->match_count == 1 ? L" match" : L" matches");
      float count_w = a.gfx.measure_text(count_label, 11.5f) + 16.0f;
      a.gfx.push_clip(card_x + 53, cy, std::max(0.0f, card_w - 60 - count_w), theme::CARD_HEADER_H);
      a.gfx.draw_text(name, card_x + 53, cy, 600, theme::CARD_HEADER_H, 13.0f, theme::TEXT, LatWeight::Medium);
      std::wstring dir = card_dir_label(file.path);
      if (!dir.empty()) {
        float name_w = a.gfx.measure_text(name, 13.0f, LatWeight::Medium);
        a.gfx.draw_text(dir, card_x + 61 + name_w, cy, 600, theme::CARD_HEADER_H, 11.5f, theme::MUTED);
      }
      a.gfx.pop_clip();
      a.gfx.draw_text(count_label, card_x + card_w - count_w, cy, count_w - 12, theme::CARD_HEADER_H, 11.5f,
                      theme::MUTED, LatWeight::Regular, LatAlign::Trailing);

      if (!it->open) { continue; }
      a.gfx.draw_rect(card_x + 1, cy + theme::CARD_HEADER_H, card_w - 2, px, theme::HAIRLINE);

      float text_x = card_x + gutter;
      size_t mi = size_t(it->first_match);
      size_t mend = mi + size_t(it->match_count);

      a.gfx.push_clip(card_x + 1, cy + theme::CARD_HEADER_H + px, card_w - 2, it->height - theme::CARD_HEADER_H - 2);
      for (size_t k = 0; k < it->chunks.size(); ++k) {
        const SearchChunk& chunk = it->chunks[k];
        float chunk_y = top + chunk.y - a.code_scroll;
        if (k > 0) {
          a.gfx.draw_rect(card_x + 1, chunk_y - 5.0f, card_w - 2, px, theme::HAIRLINE);
        }
        for (int ln = chunk.from; ln <= chunk.to; ++ln) {
          float ly = chunk_y + (ln - chunk.from) * height;
          if (ly + height < top || ly > win_h) { continue; }
          if (a.hover == Target{Part::SearchCode, ci} && a.mouse_y >= ly && a.mouse_y < ly + height) {
            a.gfx.draw_rect(card_x + 1, ly, card_w - 2, height, theme::HOVER);
          }
          a.gfx.draw_text(std::to_wstring(ln + 1), card_x, ly, gutter - 12 * a.zoom, height, 12.0f * a.zoom,
                          theme::MUTED, LatWeight::Regular, LatAlign::Trailing, LatFont::Mono);
          while (mi < mend && a.ps.matches[mi].line < ln) { ++mi; }
          for (size_t j = mi; j < mend && a.ps.matches[j].line == ln; ++j) {
            const Match& m = a.ps.matches[j];
            a.gfx.draw_rect(text_x + m.from * a.char_w, ly, (m.to - m.from) * a.char_w, height,
                            int(j) == a.ps.current ? theme::MATCH_CURRENT : theme::MATCH, 3);
          }
          for (const Span& span : file.lines[ln]) {
            a.gfx.draw_text(span.text, text_x + span.column * a.char_w, ly, 0, height, 12.5f * a.zoom,
                            theme::SYNTAX[int(span.token)], LatWeight::Regular, LatAlign::Leading, LatFont::Mono);
          }
        }
      }
      a.gfx.pop_clip();
    }
  }
  a.gfx.pop_clip();

  float bar_h = project_search_h(a);
  a.gfx.draw_rect(left + 1, theme::TOP, area_w, bar_h, theme::BACKGROUND);
  a.gfx.draw_rect(left, theme::TOP + bar_h - px, area_w, px, theme::HAIRLINE);

  auto draw_input = [&](int field, const wchar_t* placeholder, float right_pad) {
    Rect r = ps_field_rect(a, field);
    bool focused = a.ps.focus == field;
    a.gfx.draw_rect(r.x, r.y, r.w, r.h, focused ? theme::MUTED : theme::HAIRLINE, theme::RADIUS);
    a.gfx.draw_rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2, theme::BACKGROUND, theme::RADIUS - 1);
    const std::wstring& text = a.ps.fields[field];
    a.gfx.push_clip(r.x + 8, r.y, std::max(0.0f, r.w - right_pad - 8), r.h);
    float base_x = r.x + 10.0f - a.ps.scroll_x[field];
    float caret_x = base_x + a.gfx.measure_text(text.substr(0, a.ps.caret[field]), 12.5f);
    float anchor_x = base_x + a.gfx.measure_text(text.substr(0, a.ps.anchor[field]), 12.5f);
    if (focused && caret_x != anchor_x) {
      a.gfx.draw_rect(std::min(caret_x, anchor_x), r.y + 6, std::fabs(caret_x - anchor_x), 16, theme::SELECTION, 3);
    }
    bool empty = text.empty();
    a.gfx.draw_text(empty ? placeholder : text, base_x, r.y, 0, r.h, 12.5f, empty ? theme::MUTED : theme::TEXT);
    if (focused) { a.gfx.draw_rect(caret_x, r.y + 7, 1, 14, theme::TEXT); }
    a.gfx.pop_clip();
  };

  draw_input(0, L"Search all files...", 82.0f);
  if (a.ps.filters_open) {
    draw_input(1, L"Include", 10.0f);
    draw_input(2, L"Exclude", 10.0f);
  }

  Rect qbox = ps_query_rect(a);
  const std::string* icons[] = {&a.icons.match_case, &a.icons.whole_word, &a.icons.regex,
                                &a.icons.filter, &a.icons.left, &a.icons.right};
  bool toggled[] = {a.ps.match_case, a.ps.whole_word, a.ps.use_regex, a.ps.filters_open};
  for (int i = 1; i <= 6; ++i) {
    Rect r = ps_button_rect(a, i);
    bool enabled = (i != 5 && i != 6) || !a.ps.matches.empty();
    if (i <= 4 && toggled[i - 1]) { a.gfx.draw_rect(r.x, r.y, r.w, r.h, theme::SELECTION, theme::RADIUS); }
    else if (enabled && a.hover == Target{Part::ProjectSearch, i}) { a.gfx.draw_rect(r.x, r.y, r.w, r.h, theme::HOVER, theme::RADIUS); }
    a.gfx.draw_svg(icons[i - 1]->c_str(), r.x + (r.w - 15) * 0.5f, r.y + (r.h - 15) * 0.5f, 15,
                   enabled ? theme::TEXT : theme::DISABLED);
  }

  a.gfx.draw_rect(qbox.x + qbox.w + 42, qbox.y + 5, px, 18, theme::HAIRLINE);
  std::wstring count = a.ps.bad_regex ? L"Bad regex"
                                      : std::to_wstring(a.ps.current + 1) + L"/" + std::to_wstring(a.ps.matches.size());
  a.gfx.draw_text(count, qbox.x + qbox.w + 107, qbox.y, 80, PS_BOX_H, 12.0f, theme::MUTED);

  draw_bars(a);
}

#include "app.h"

#include <algorithm>
#include <cmath>

bool sidebar_visible(const App& a) { return a.project.is_jar && !a.project.files.empty(); }
float tab_bar_x(const App& a) { return sidebar_visible(a) ? a.sidebar_w + 1 : 0.0f; }
float tabs_x(const App& a) { return tab_bar_x(a) + theme::TABS_X; }
Rect menu_rect(const App& a) { return {8, 6, a.file_menu ? 36.0f : 30.0f, 26}; }
Rect back_rect(const App& a) { return {tab_bar_x(a) + 8, theme::BAR_H + 7, 26, 24}; }
Rect forward_rect(const App& a) { return {tab_bar_x(a) + 38, theme::BAR_H + 7, 26, 24}; }
Rect tab_rect(const App& a, int i) { return {tabs_x(a) + i * theme::TAB_W - a.tab_scroll, theme::BAR_H, theme::TAB_W, theme::BAR_H}; }
Rect close_rect(const Rect& tab) { return {tab.x + tab.w - 26, tab.y + 9, 20, 20}; }

float tab_view_w(const App& a) { return std::max(0.0f, a.gfx.width_dip() - tabs_x(a)); }
float max_tab_scroll(const App& a) { return std::max(0.0f, a.tabs.size() * theme::TAB_W - tab_view_w(a)); }
const SourceFile& tab_file(const App& a, int i) { return a.project.files[a.tabs[i]]; }
std::wstring tab_label(const std::wstring& name) {
  constexpr size_t MAX = 20;
  return name.size() > MAX ? name.substr(0, MAX - 3) + L"..." : name;
}
Rect new_file_rect(const App& a) {
  float left = sidebar_visible(a) ? a.sidebar_w : 0.0f;
  return {left + (a.gfx.width_dip() - left - 132) * 0.5f, (a.gfx.height_dip() - 36) * 0.5f, 132, 36};
}
float tree_h(const App& a) { return a.gfx.height_dip() - theme::TREE_TOP; }
float view_h(const App& a) { return a.gfx.height_dip() - code_top(a); }

Rect item_rect(const App& a, int i) { return {a.popup_x + 5, a.popup_y + 5 + i * ITEM_H, 160, ITEM_H}; }
Rect drop_zone() { return {8, 6, 170, 38 + 3 * ITEM_H}; }
int item_count(const App& a) { return a.popup == Popup::Tab ? 4 : (a.popup == Popup::Tree || a.popup == Popup::Code) ? 1 : 3; }
bool item_enabled(const App& a, int i) {
  if (a.popup == Popup::Tab) { return true; }
  if (a.popup == Popup::Tree || a.popup == Popup::Code) { return !a.project.files.empty() && !a.loading; }
  if (i == 0) { return !a.loading; }
  if (a.project.files.empty()) { return false; }
  return i == 2 || (a.project.is_jar && !a.saving);
}

Target hit_test(const App& a, float x, float y) {
  if (a.popup != Popup::None) {
    for (int i = 0; i < item_count(a); ++i) {
      if (item_rect(a, i).contains(x, y)) { return {Part::Item, i}; }
    }
  }
  if (menu_rect(a).contains(x, y)) { return {Part::Menu}; }
  if (a.tabs.empty() && !a.loading && new_file_rect(a).contains(x, y)) { return {Part::NewFile}; }
  if (a.project.files.empty()) { return {}; }
  if (sidebar_visible(a) && y > theme::BAR_H) {
    if (std::fabs(x - a.sidebar_w) <= 4) { return {Part::Splitter}; }
    if (x < a.sidebar_w && y >= theme::TREE_TOP) {
      int row = int((y - theme::TREE_TOP + a.tree_scroll) / theme::ROW_H);
      if (row < int(a.rows.size())) { return {Part::Row, row}; }
    }
  }
  if (back_rect(a).contains(x, y)) { return {Part::Back}; }
  if (forward_rect(a).contains(x, y)) { return {Part::Forward}; }
  if (x >= tabs_x(a)) {
    for (int i = 0; i < int(a.tabs.size()); ++i) {
      Rect tab = tab_rect(a, i);
      if (tab.contains(x, y)) { return {close_rect(tab).contains(x, y) ? Part::CloseTab : Part::Tab, i}; }
    }
  }
  if (is_search_tab(a)) {
    if (int hit = project_search_hit(a, x, y); hit >= 0) { return {Part::ProjectSearch, hit}; }
    if (x >= tab_bar_x(a) + 5 && on_track(a, false, x, y)) { return {Part::Bar, 0}; }
    bool on_header = false;
    if (int card = project_search_card_hit(a, x, y, on_header); card >= 0) {
      return {on_header ? Part::SearchCard : Part::SearchCode, card};
    }
    return {};
  }
  if (int button = search_hit(a, x, y); button >= 0) { return {Part::Search, button}; }
  if (a.active >= 0 && x >= tab_bar_x(a) + 5) {
    if (on_track(a, false, x, y)) { return {Part::Bar, 0}; }
    if (on_track(a, true, x, y)) { return {Part::Bar, 1}; }
  }
  if (a.active >= 0 && y >= code_top(a) && x >= tab_bar_x(a)) { return {Part::Code}; }
  return {};
}

void hairline(App& a, float x, float y, float w, float h) {
  float px = 1.0f / a.dpi;
  a.gfx.draw_rect(x, y, w > 0 ? w : px, h > 0 ? h : px, theme::HAIRLINE);
}

void icon_button(App& a, const Rect& r, const std::string& icon, Part part, bool filled = false) {
  if (a.hover.part == part) { a.gfx.draw_rect(r.x, r.y, r.w, r.h, theme::HOVER, theme::RADIUS); }
  else if (filled) { a.gfx.draw_rect(r.x, r.y, r.w, r.h, theme::SURFACE, theme::RADIUS); }
  a.gfx.draw_svg(icon.c_str(), r.x + (r.w - 16) * 0.5f, r.y + (r.h - 16) * 0.5f, 16, theme::TEXT);
}

void draw_topbar(App& a) {
  Rect menu = menu_rect(a);
  if (a.file_menu) {
    if (a.hover.part == Part::Menu) { a.gfx.draw_rect(menu.x, menu.y, menu.w, menu.h, theme::HOVER, theme::RADIUS); }
    a.gfx.draw_text(L"File", menu.x, menu.y, menu.w, menu.h, 12.5f, theme::TEXT, LatWeight::Medium, LatAlign::Center);
  } else {
    icon_button(a, menu, a.icons.menu, Part::Menu);
    if (sidebar_visible(a)) {
      a.gfx.draw_text(a.project.name, menu.x + menu.w + 8, 0, 360, theme::BAR_H, 12.5f, theme::TEXT, LatWeight::Regular);
    }
  }
  hairline(a, 0, theme::BAR_H, a.gfx.width_dip(), 0);
}

std::pair<int, int> tab_group(const App& a, int i) {
  int pinned_count = int(std::count_if(a.tabs.begin(), a.tabs.end(), [&](int f) { return a.pinned.contains(f); }));
  if (a.pinned.contains(a.tabs[i])) { return {0, pinned_count - 1}; }
  return {pinned_count, int(a.tabs.size()) - 1};
}

float dragged_tab_x(const App& a) {
  auto [first, last] = tab_group(a, a.pressed.tab);
  float start = tabs_x(a) - a.tab_scroll;
  float min_x = start + first * theme::TAB_W;
  float max_x = start + last * theme::TAB_W;
  return std::clamp(a.mouse_x - a.tab_grab, min_x, max_x);
}

void draw_tabs(App& a) {
  float bar_x = tab_bar_x(a);
  float start = tabs_x(a);
  float view_w = tab_view_w(a);
  icon_button(a, back_rect(a), a.icons.back, Part::Back, true);
  icon_button(a, forward_rect(a), a.icons.forward, Part::Forward, true);
  hairline(a, start, theme::BAR_H, 0, theme::BAR_H);

  auto draw_tab = [&](int i, float x) {
    Rect tab = {x, theme::BAR_H, theme::TAB_W, theme::BAR_H};
    bool active = i == a.active;
    bool hovered = !a.tab_dragging && (a.hover.part == Part::Tab || a.hover.part == Part::CloseTab) && a.hover.tab == i;
    if (active) {
      a.gfx.draw_rect(tab.x, tab.y, tab.w, tab.h, theme::TAB_ACTIVE);
      hairline(a, tab.x, tab.y, 0, tab.h);
    }
    bool search = a.tabs[i] == SEARCH_TAB;
    bool pinned = a.pinned.contains(a.tabs[i]);
    bool bytecode = !search && tab_file(a, i).is_bytecode;
    if (bytecode) {
      float text_x = tab.x + 12.0f;
      float title_clip = std::max(0.0f, tab.w - (pinned ? 58.0f : hovered ? 42.0f : 22.0f));
      float sub_clip = std::max(0.0f, tab.w - (hovered ? 42.0f : 22.0f));
      a.gfx.push_clip(text_x, tab.y, title_clip, 19.0f);
      a.gfx.draw_text(L"Bytecode", text_x, tab.y + 4.0f, 600, 15.0f, 11.5f, active ? theme::TEXT : theme::MUTED, LatWeight::Medium);
      a.gfx.pop_clip();
      if (pinned) {
        float width = a.gfx.measure_text(L"Bytecode", 11.5f, LatWeight::Medium);
        a.gfx.draw_svg(a.icons.pin.c_str(), text_x + 6 + std::min(width, title_clip), tab.y + 6.0f, 12, theme::MUTED);
      }
      a.gfx.push_clip(text_x, tab.y + 18.0f, sub_clip, 16.0f);
      a.gfx.draw_text(tab_file(a, i).subtitle, text_x, tab.y + 19.0f, 600, 14.0f, 9.5f, theme::MUTED);
      a.gfx.pop_clip();
    } else {
      std::wstring label = search ? L"Project Search" : tab_label(tab_file(a, i).kind ? stem(tab_file(a, i).name) : tab_file(a, i).name);
      float text_x = tab.x + (search ? 32.0f : 12.0f);
      float reserve = (search ? 20.0f : 0.0f) + (pinned ? 58.0f : 42.0f);
      float clip_w = std::max(0.0f, tab.w - reserve);
      if (search) {
        a.gfx.draw_svg(a.icons.search.c_str(), tab.x + 12, tab.y + (tab.h - 14) * 0.5f, 14, active ? theme::TEXT : theme::MUTED);
      }
      a.gfx.push_clip(text_x, tab.y, clip_w, tab.h);
      a.gfx.draw_text(label, text_x, tab.y, 600, tab.h, 12.0f, active ? theme::TEXT : theme::MUTED);
      a.gfx.pop_clip();
      if (pinned) {
        float width = a.gfx.measure_text(label, 12.0f);
        a.gfx.draw_svg(a.icons.pin.c_str(), text_x + 6 + std::min(width, clip_w), tab.y + 13, 12, theme::MUTED);
      }
    }
    if (hovered) {
      Rect close = close_rect(tab);
      if (a.hover == Target{Part::CloseTab, i}) {
        a.gfx.draw_rect(close.x, close.y, close.w, close.h, theme::HAIRLINE, theme::RADIUS);
      }
      a.gfx.draw_svg(a.icons.close.c_str(), close.x + 4, close.y + 4, 12, theme::MUTED);
    }
    hairline(a, tab.x + tab.w, tab.y, 0, tab.h);
  };

  int dragged = a.tab_dragging && a.pressed.part == Part::Tab ? a.pressed.tab : -1;
  a.gfx.push_clip(start + 1, theme::BAR_H + 1, std::max(0.0f, view_w - 1), theme::BAR_H - 1);
  for (int i = 0; i < int(a.tabs.size()); ++i) {
    if (i != dragged) { draw_tab(i, tab_rect(a, i).x); }
  }
  if (dragged >= 0) { draw_tab(dragged, dragged_tab_x(a)); }
  a.gfx.pop_clip();
  hairline(a, bar_x, theme::BAR_H * 2, a.gfx.width_dip() - bar_x, 0);
}

std::wstring stem(const std::wstring& name) { return name.substr(0, name.rfind(L'.')); }

const std::string& kind_icon(const App& a, const std::string& kind) {
  if (kind == "interface") { return a.icons.interface_type; }
  if (kind == "enum") { return a.icons.enum_type; }
  if (kind == "record") { return a.icons.record; }
  if (kind == "annotation") { return a.icons.annotation; }
  if (kind == "abstract") { return a.icons.abstract_class; }
  if (kind == "exception") { return a.icons.exception; }
  return a.icons.klass;
}

void draw_tree(App& a) {
  a.gfx.push_clip(0, theme::TREE_TOP, a.sidebar_w, tree_h(a));
  for (int i = int(a.tree_scroll / theme::ROW_H); i < int(a.rows.size()); ++i) {
    float y = theme::TREE_TOP + i * theme::ROW_H - a.tree_scroll;
    if (y > a.gfx.height_dip()) { break; }
    const TreeRow& row = a.rows[i];
    if (a.hover == Target{Part::Row, i}) {
      a.gfx.draw_rect(0, y, a.sidebar_w, theme::ROW_H, theme::HOVER);
    }
    float x = 12 + row.depth * 16.0f;
    bool open = a.open_dirs.contains(row.path);
    if (row.file < 0) {
      a.gfx.draw_svg((open ? a.icons.down : a.icons.right).c_str(), x, y + 7, 14, theme::MUTED);
    }
    const char* kind = row.file >= 0 ? a.project.files[row.file].kind : nullptr;
    if (kind) {
      a.gfx.draw_svg_colored(kind_icon(a, kind).c_str(), x + 18, y + 6, 16);
    } else {
      const std::string& icon = row.file >= 0 ? a.icons.file : open ? a.icons.folder_open : a.icons.folder;
      a.gfx.draw_svg(icon.c_str(), x + 18, y + 6, 16, theme::MUTED);
    }
    a.gfx.draw_text(kind ? stem(row.label) : row.label, x + 40, y, 600, theme::ROW_H, 13.0f, theme::TEXT);
  }
  a.gfx.pop_clip();
}

void draw_code(App& a) {
  float left = sidebar_visible(a) ? a.sidebar_w + 1 : 0.0f;
  const auto& lines = tab_file(a, a.active).lines;
  float height = line_height(a);
  float gutter = 60 * a.zoom;
  float top = code_top(a);
  int first = int(a.code_scroll / height);
  a.gfx.push_clip(left, top, gutter - 8 * a.zoom, view_h(a));
  for (int i = first; i < int(lines.size()); ++i) {
    float y = top + i * height - a.code_scroll;
    if (y > a.gfx.height_dip()) { break; }
    a.gfx.draw_text(std::to_wstring(i + 1), left, y, gutter - 16 * a.zoom, height, 12.0f * a.zoom, theme::MUTED,
                    LatWeight::Regular, LatAlign::Trailing, LatFont::Mono);
  }
  a.gfx.pop_clip();

  float text_x = left + gutter - a.code_scroll_x;
  a.gfx.push_clip(left + gutter - 4, top, a.gfx.width_dip() - left - gutter + 4, view_h(a));
  for (int i = 0; i < int(a.matches.size()); ++i) {
    const Match& m = a.matches[i];
    float y = top + m.line * height - a.code_scroll;
    if (y + height < top || y > a.gfx.height_dip()) { continue; }
    a.gfx.draw_rect(text_x + m.from * a.char_w, y, (m.to - m.from) * a.char_w, height,
                    i == a.current ? theme::MATCH_CURRENT : theme::MATCH, 3);
  }
  draw_selection(a);
  for (int i = first; i < int(lines.size()); ++i) {
    float y = top + i * height - a.code_scroll;
    if (y > a.gfx.height_dip()) { break; }
    for (const Span& span : lines[i]) {
      a.gfx.draw_text(span.text, text_x + span.column * a.char_w, y, 0, height, 12.5f * a.zoom,
                      theme::SYNTAX[int(span.token)], LatWeight::Regular, LatAlign::Leading, LatFont::Mono);
    }
  }
  a.gfx.pop_clip();
  draw_bars(a);
}

void draw_workspace(App& a) {
  if (!a.project.files.empty()) {
    draw_tabs(a);
    if (sidebar_visible(a)) {
      draw_tree(a);
      hairline(a, a.sidebar_w, theme::BAR_H, 0, a.gfx.height_dip() - theme::BAR_H);
    }
    if (a.active >= 0 && !a.loading) {
      if (is_search_tab(a)) { draw_project_search(a); }
      else { draw_code(a); }
    }
    draw_search(a);
  }
  Rect r = new_file_rect(a);
  if (a.loading) {
    a.gfx.draw_text(L"Decompiling\u2026", r.x, r.y, r.w, r.h, 13.0f, theme::MUTED, LatWeight::Regular, LatAlign::Center);
  } else if (a.tabs.empty()) {
    a.gfx.draw_rect(r.x, r.y, r.w, r.h, a.hover.part == Part::NewFile ? theme::HOVER : theme::SURFACE, theme::RADIUS);
    a.gfx.draw_svg(a.icons.plus.c_str(), r.x + 24, r.y + 10, 16, theme::TEXT);
    a.gfx.draw_text(L"New file", r.x + 48, r.y, 80, r.h, 13.0f, theme::TEXT);
  }
}

void draw_caption_buttons(App& a) {
  float x = a.gfx.width_dip() - theme::CAPTION_W * 3;
  bool active = GetForegroundWindow() == a.hwnd;
  auto draw = [&](LRESULT id, const wchar_t* glyph) {
    bool is_close = id == HTCLOSE;
    bool hot = a.hover_caption == id || a.pressed_caption == id;
    if (a.pressed_caption == id) {
      a.gfx.draw_rect(x, 0, theme::CAPTION_W, theme::BAR_H, lat_rgb(is_close ? 0xB3271A : 0x202022));
    } else if (hot) {
      a.gfx.draw_rect(x, 0, theme::CAPTION_W, theme::BAR_H, lat_rgb(is_close ? 0xC42B1C : 0x272729));
    }
    LatColor fg = is_close && hot ? lat_rgb(0xFFFFFF) : active ? theme::TEXT : lat_rgb(0x707075);
    a.gfx.draw_text(glyph, x, 0, theme::CAPTION_W, theme::BAR_H, 10.0f, fg,
                    LatWeight::Regular, LatAlign::Center, LatFont::Icon);
    x += theme::CAPTION_W;
  };
  draw(HTMINBUTTON, L"\uE921");
  draw(HTMAXBUTTON, IsZoomed(a.hwnd) ? L"\uE923" : L"\uE922");
  draw(HTCLOSE, L"\uE8BB");
}

void draw_popup(App& a) {
  if (a.popup == Popup::None) { return; }
  const wchar_t* file_items[] = {L"Open file", a.saving ? L"Saving\u2026" : L"Save as zip", L"Close"};
  bool pinned = a.popup == Popup::Tab && a.pinned.contains(a.tabs[a.popup_tab]);
  const wchar_t* tab_items[] = {L"Close", L"Close Right", L"Close Left", pinned ? L"Unpin tab" : L"Pin tab"};
  const wchar_t* tree_items[] = {L"Search in files"};
  const wchar_t* code_items[] = {L"View bytecode"};
  const wchar_t** labels = a.popup == Popup::Tab ? tab_items : a.popup == Popup::Tree ? tree_items : a.popup == Popup::Code ? code_items : file_items;
  float height = item_count(a) * ITEM_H;
  a.gfx.draw_rect(a.popup_x, a.popup_y, 170, height + 10, theme::HAIRLINE, 8);
  a.gfx.draw_rect(a.popup_x + 1, a.popup_y + 1, 168, height + 8, theme::BACKGROUND, 7);
  for (int i = 0; i < item_count(a); ++i) {
    Rect r = item_rect(a, i);
    bool enabled = item_enabled(a, i);
    if (enabled && a.hover == Target{Part::Item, i}) { a.gfx.draw_rect(r.x, r.y, r.w, r.h, theme::HOVER, theme::RADIUS); }
    a.gfx.draw_text(labels[i], r.x + 10, r.y, r.w, r.h, 12.5f, enabled ? theme::TEXT : theme::DISABLED);
  }
}

void render(App& a) {
  if (!a.gfx.is_ready()) { return; }
  a.gfx.begin_frame(theme::BACKGROUND);
  draw_workspace(a);
  draw_topbar(a);
  draw_caption_buttons(a);
  draw_popup(a);
  if (!IsZoomed(a.hwnd)) {
    float w = a.gfx.width_dip(), h = a.gfx.height_dip();
    hairline(a, 0, 0, w, 0);
    hairline(a, 0, h - 1 / a.dpi, w, 0);
    hairline(a, 0, 0, 0, h);
    hairline(a, w - 1 / a.dpi, 0, 0, h);
  }
  a.gfx.end_frame(true);
}

#include "app.h"

#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <memory>
#include <thread>

namespace {

void select(App& a, int index) {
  if (is_search_tab(a)) { a.ps.scroll_y = a.code_scroll; }
  a.code_scroll = 0.0f;
  a.show_code_scroll = false;
  a.anchor = a.caret = {};
  a.code_scroll_x = 0.0f;
  a.matches.clear();
  a.current = -1;
  if (a.tabs.empty()) { a.active = -1; return; }
  a.active = std::clamp(index, 0, int(a.tabs.size()) - 1);
  float left = a.active * theme::TAB_W;
  a.tab_scroll = std::clamp(a.tab_scroll, left + theme::TAB_W - tab_view_w(a), left);
  a.tab_scroll = std::clamp(a.tab_scroll, 0.0f, max_tab_scroll(a));
  if (is_search_tab(a)) {
    a.code_scroll = std::clamp(a.ps.scroll_y, 0.0f, max_scroll(a, false));
    a.ps.scroll_y = a.code_scroll;
  } else {
    find_matches(a);
  }
}

void open_source(App& a, int file) {
  SourceFile& source = a.project.files[file];
  if (!source.loaded) {
    load_entry(a.project, source);
    index_single_file(a, file);
  }
  auto found = std::find(a.tabs.begin(), a.tabs.end(), file);
  if (found == a.tabs.end()) {
    a.tabs.push_back(file);
    select(a, int(a.tabs.size()) - 1);
  } else {
    select(a, int(found - a.tabs.begin()));
  }
}

void open_project_search(App& a, const std::string& dir) {
  if (a.project.files.empty()) { return; }
  a.ps.fields[1] = widen(dir);
  a.ps.anchor[1] = a.ps.caret[1] = int(a.ps.fields[1].size());
  a.ps.scroll_x[1] = 0.0f;
  if (!dir.empty()) { a.ps.filters_open = true; }
  auto found = std::find(a.tabs.begin(), a.tabs.end(), SEARCH_TAB);
  if (found == a.tabs.end()) {
    a.tabs.push_back(SEARCH_TAB);
    select(a, int(a.tabs.size()) - 1);
  } else {
    select(a, int(found - a.tabs.begin()));
  }
  a.ps.focus = 0;
  a.ps.anchor[0] = 0;
  a.ps.caret[0] = int(a.ps.fields[0].size());
  if (!a.ps.fields[0].empty()) { run_project_search(a); }
  a.dirty = true;
}

struct BytecodeResult {
  std::wstring input;
  SourceFile file;
  std::wstring error;
};

void open_bytecode(App& a) {
  if (a.active < 0 || is_search_tab(a)) { return; }
  const SourceFile& src = tab_file(a, a.active);
  if (!src.kind || src.is_bytecode) { return; }
  BytecodeTarget target = find_bytecode_target(src.path, src.lines, a.popup_pos.line);
  if (target.binary_class.empty()) { return; }

  for (int i = 0; i < int(a.tabs.size()); ++i) {
    if (a.tabs[i] >= 0 && a.project.files[a.tabs[i]].is_bytecode &&
        a.project.files[a.tabs[i]].path == target.key) {
      select(a, i);
      return;
    }
  }
  for (int i = 0; i < int(a.project.files.size()); ++i) {
    if (a.project.files[i].is_bytecode && a.project.files[i].path == target.key) {
      a.tabs.push_back(i);
      select(a, int(a.tabs.size()) - 1);
      return;
    }
  }

  std::thread([hwnd = a.hwnd, input = a.project.input, is_jar = a.project.is_jar, target = std::move(target)] {
    auto res = std::make_unique<BytecodeResult>();
    res->input = input;
    std::string raw;
    std::wstring err;
    if (!load_bytecode(input, is_jar, target, raw, err)) {
      res->error = std::move(err);
    } else {
      res->file.path = target.key;
      res->file.name = L"Bytecode: " + target.subtitle;
      res->file.subtitle = target.subtitle;
      res->file.is_bytecode = true;
      res->file.loaded = true;
      highlight_bytecode(raw, res->file.lines);
    }
    if (PostMessageW(hwnd, BYTECODE_LOADED, 0, reinterpret_cast<LPARAM>(res.get()))) {
      res.release();
    }
  }).detach();
}

void jump_to_match(App& a, int file, int line, int from, int to) {
  open_source(a, file);
  float height = line_height(a);
  float y = line * height;
  a.code_scroll = std::clamp(y - view_h(a) * 0.4f, 0.0f, max_scroll(a, false));
  float view = a.gfx.width_dip() - code_left(a) - 24;
  float x0 = from * a.char_w, x1 = to * a.char_w;
  if (x0 < a.code_scroll_x || x1 > a.code_scroll_x + view) {
    a.code_scroll_x = std::clamp(x0 - view * 0.3f, 0.0f, max_scroll(a, true));
  }
  a.anchor = {line, from};
  a.caret = {line, to};
}

void open_path(App& a, const std::wstring& path) {
  if (a.loading) { return; }
  size_t dot = path.find_last_of(L'.');
  std::wstring ext = dot == std::wstring::npos ? L"" : path.substr(dot);
  bool is_jar = _wcsicmp(ext.c_str(), L".jar") == 0;
  if (!is_jar && _wcsicmp(ext.c_str(), L".class") != 0) {
    MessageBoxW(a.hwnd, L"Only .jar and .class files can be opened.", APP_NAME, MB_ICONINFORMATION);
    return;
  }
  a.loading = true;
  a.dirty = true;
  std::thread([hwnd = a.hwnd, path, is_jar] {
    auto project = std::make_unique<Project>(decompile(path, is_jar));
    if (PostMessageW(hwnd, DECOMPILED, 0, reinterpret_cast<LPARAM>(project.get()))) { project.release(); }
  }).detach();
}

void load(App& a, Project project) {
  a.loading = false;
  a.dirty = true;
  if (!project.error.empty()) {
    MessageBoxW(a.hwnd, project.error.c_str(), APP_NAME, MB_ICONERROR);
    return;
  }
  a.project = std::move(project);
  reset_project_search(a);
  a.tabs.clear();
  a.pinned.clear();
  a.popup = Popup::None;
  a.open_dirs.clear();
  a.tree_scroll = a.tab_scroll = 0.0f;
  a.rows = build_tree(a.project, a.open_dirs);
  select(a, 0);
  if (!a.project.is_jar) { open_source(a, 0); }
}

void show_open_dialog(App& a) {
  wchar_t path[MAX_PATH] = L"";
  OPENFILENAMEW ofn = {};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = a.hwnd;
  ofn.lpstrFilter = L"Java archives and classes\0*.jar;*.class\0";
  ofn.lpstrFile = path;
  ofn.nMaxFile = MAX_PATH;
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (GetOpenFileNameW(&ofn)) { open_path(a, path); }
}

void save_as_zip(App& a) {
  wchar_t path[MAX_PATH] = L"";
  OPENFILENAMEW ofn = {};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = a.hwnd;
  ofn.lpstrFilter = L"Zip archive\0*.zip\0";
  ofn.lpstrDefExt = L"zip";
  ofn.lpstrFile = path;
  ofn.nMaxFile = MAX_PATH;
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetSaveFileNameW(&ofn)) { return; }
  a.saving = true;
  std::thread([hwnd = a.hwnd, input = a.project.input, target = std::wstring(path)] {
    PostMessageW(hwnd, ZIP_SAVED, save_zip(input, target), 0);
  }).detach();
}

void close_project(App& a) {
  a.project = {};
  a.rows.clear();
  a.tabs.clear();
  a.pinned.clear();
  a.active = -1;
  reset_project_search(a);
  close_search(a);
}

void zoom(App& a, float zoom) {
  float old_height = line_height(a);
  a.zoom = std::clamp(zoom, 0.7f, 2.5f);
  a.code_scroll *= line_height(a) / old_height;
  a.code_scroll_x *= line_height(a) / old_height;
  a.char_w = a.gfx.measure_text(std::wstring(100, L'0'), 12.5f * a.zoom, LatWeight::Regular, LatFont::Mono) / 100.0f;
  a.ps.layout_zoom = 0.0f;
  a.dirty = true;
}

void close_tabs(App& a, int from, int to, bool keep_pinned) {
  int current = a.active >= 0 ? a.tabs[a.active] : -1;
  int fallback = a.active;
  float scroll = a.code_scroll;
  Pos anchor = a.anchor, caret = a.caret;
  for (int i = std::min(to, int(a.tabs.size())) - 1; i >= from; --i) {
    if (keep_pinned && a.pinned.contains(a.tabs[i])) { continue; }
    a.pinned.erase(a.tabs[i]);
    a.tabs.erase(a.tabs.begin() + i);
    if (i < fallback) { --fallback; }
  }
  auto found = std::find(a.tabs.begin(), a.tabs.end(), current);
  if (found == a.tabs.end()) {
    select(a, fallback);
  } else {
    select(a, int(found - a.tabs.begin()));
    a.code_scroll = scroll;
    if (is_search_tab(a)) { a.ps.scroll_y = scroll; }
    a.anchor = anchor;
    a.caret = caret;
  }
  a.dirty = true;
}

void toggle_pin(App& a, int tab) {
  int file = a.tabs[tab];
  int current = a.tabs[a.active];
  if (!a.pinned.erase(file)) { a.pinned.insert(file); }
  std::stable_partition(a.tabs.begin(), a.tabs.end(), [&](int f) { return a.pinned.contains(f); });
  a.active = int(std::find(a.tabs.begin(), a.tabs.end(), current) - a.tabs.begin());
}

void drag_tab(App& a, float x) {
  if (a.pressed.part != Part::Tab || a.pressed.tab < 0 || a.pressed.tab >= int(a.tabs.size())) { return; }
  if (!a.tab_dragging) {
    if (std::fabs(x - a.tab_drag_start_x) <= 4.0f) { return; }
    auto [first, last] = tab_group(a, a.pressed.tab);
    if (first >= last) { return; }
    a.tab_dragging = true;
    select(a, a.pressed.tab);
  }
  auto [first, last] = tab_group(a, a.pressed.tab);
  float start = tab_bar_x(a) + theme::TABS_X - a.tab_scroll;
  float center = dragged_tab_x(a) + theme::TAB_W * 0.5f;
  int target = std::clamp(int((center - start) / theme::TAB_W), first, last);
  int from = a.pressed.tab;
  if (target != from) {
    if (from < target) {
      std::rotate(a.tabs.begin() + from, a.tabs.begin() + from + 1, a.tabs.begin() + target + 1);
    } else {
      std::rotate(a.tabs.begin() + target, a.tabs.begin() + from, a.tabs.begin() + from + 1);
    }
    a.pressed.tab = target;
    a.active = target;
  }
}

void tab_action(App& a, int item) {
  int tab = a.popup_tab;
  if (item == 0) { close_tabs(a, tab, tab + 1, false); }
  else if (item == 1) { close_tabs(a, tab + 1, int(a.tabs.size()), true); }
  else if (item == 2) { close_tabs(a, 0, tab, true); }
  else { toggle_pin(a, tab); }
}

void open_file_popup(App& a) {
  a.popup = Popup::File;
  a.popup_x = 8;
  a.popup_y = 34;
}

void activate(App& a, Target t) {
  switch (t.part) {
  case Part::Menu:
    if (a.file_menu) { open_file_popup(a); }
    else { a.file_menu = true; }
    break;
  case Part::Item: {
    if (!item_enabled(a, t.tab)) { break; }
    Popup popup = a.popup;
    if (popup == Popup::Tab) { tab_action(a, t.tab); }
    a.popup = Popup::None;
    a.file_menu = false;
    if (popup == Popup::Tree) { open_project_search(a, a.popup_dir); break; }
    if (popup == Popup::Code) { open_bytecode(a); break; }
    if (popup != Popup::File) { break; }
    if (t.tab == 0) { show_open_dialog(a); }
    else if (t.tab == 1) { save_as_zip(a); }
    else { close_project(a); }
    break;
  }
  case Part::NewFile: show_open_dialog(a); break;
  case Part::Back: select(a, a.active - 1); break;
  case Part::Forward: select(a, a.active + 1); break;
  case Part::Tab: select(a, t.tab); break;
  case Part::CloseTab: close_tabs(a, t.tab, t.tab + 1, false); break;
  case Part::Row: {
    const TreeRow row = a.rows[t.tab];
    if (row.file >= 0) { open_source(a, row.file); break; }
    if (!a.open_dirs.erase(row.path)) { a.open_dirs.insert(row.path); }
    a.rows = build_tree(a.project, a.open_dirs);
    a.tree_scroll = std::clamp(a.tree_scroll, 0.0f, std::max(0.0f, a.rows.size() * theme::ROW_H - tree_h(a)));
    break;
  }
  case Part::Search: activate_search(a, t.tab); break;
  case Part::ProjectSearch: activate_project_search(a, t.tab); break;
  case Part::SearchCard: toggle_search_card(a, t.tab); break;
  case Part::SearchCode: {
    int file = -1, line = 0, from = 0, to = 0;
    if (project_search_pick_line(a, t.tab, a.mouse_y, file, line, from, to)) {
      jump_to_match(a, file, line, from, to);
    }
    break;
  }
  default: break;
  }
  a.dirty = true;
}

LRESULT hit_frame(App& a, LPARAM lp) {
  POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
  ScreenToClient(a.hwnd, &pt);
  RECT rc;
  GetClientRect(a.hwnd, &rc);
  float grip = 3 * a.dpi;
  if (rc.right - pt.x > grip && rc.bottom - pt.y > grip &&
      (on_track(a, false, pt.x / a.dpi, pt.y / a.dpi) || on_track(a, true, pt.x / a.dpi, pt.y / a.dpi))) {
    return HTCLIENT;
  }
  if (!IsZoomed(a.hwnd)) {
    int b = int(6 * a.dpi);
    int col = pt.x < b ? 0 : pt.x >= rc.right - b ? 2 : 1;
    int row = pt.y < b ? 0 : pt.y >= rc.bottom - b ? 2 : 1;
    constexpr LRESULT edges[3][3] = {{HTTOPLEFT, HTTOP, HTTOPRIGHT}, {HTLEFT, HTCLIENT, HTRIGHT}, {HTBOTTOMLEFT, HTBOTTOM, HTBOTTOMRIGHT}};
    if (col != 1 || row != 1) { return edges[row][col]; }
  }
  float x = pt.x / a.dpi, y = pt.y / a.dpi;
  if (y >= theme::BAR_H || hit_test(a, x, y).part == Part::Item ||
      (a.popup == Popup::File && drop_zone().contains(x, y))) { return HTCLIENT; }
  float fromRight = (rc.right - pt.x) / a.dpi;
  if (fromRight <= theme::CAPTION_W) { return HTCLOSE; }
  if (fromRight <= theme::CAPTION_W * 2) { return HTMAXBUTTON; }
  if (fromRight <= theme::CAPTION_W * 3) { return HTMINBUTTON; }
  return menu_rect(a).contains(x, y) ? HTCLIENT : HTCAPTION;
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  auto* a = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!a) { return DefWindowProcW(hwnd, msg, wp, lp); }
  float x = GET_X_LPARAM(lp) / a->dpi, y = GET_Y_LPARAM(lp) / a->dpi;
  bool is_caption = wp == HTMINBUTTON || wp == HTMAXBUTTON || wp == HTCLOSE;

  switch (msg) {
  case WM_NCCALCSIZE:
    if (!wp) { break; }
    if (IsZoomed(hwnd)) {
      auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
      InflateRect(&p->rgrc[0],
                  -(GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER)),
                  -(GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER)));
    }
    return 0;
  case WM_GETMINMAXINFO:
    reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {LONG(560 * a->dpi), LONG(400 * a->dpi)};
    return 0;
  case WM_ERASEBKGND: return 1;
  case WM_PAINT:
    ValidateRect(hwnd, nullptr);
    a->dirty = true;
    return 0;
  case WM_ACTIVATE:
  case WM_KILLFOCUS:
    a->dirty = true;
    break;
  case WM_NCHITTEST: return hit_frame(*a, lp);
  case WM_NCMOUSEMOVE:
    a->hover = {};
    if (a->popup == Popup::File) { a->popup = Popup::None; }
    a->hover_caption = is_caption ? LRESULT(wp) : 0;
    a->dirty = true;
    if (is_caption) {
      TRACKMOUSEEVENT tme = {sizeof(tme), TME_NONCLIENT | TME_LEAVE, hwnd, 0};
      TrackMouseEvent(&tme);
    }
    return 0;
  case WM_NCMOUSELEAVE:
    a->hover_caption = a->pressed_caption = 0;
    a->dirty = true;
    return 0;
  case WM_NCLBUTTONDOWN:
    a->file_menu = false;
    a->popup = Popup::None;
    a->dirty = true;
    if (!is_caption) { break; }
    a->pressed_caption = LRESULT(wp);
    return 0;
  case WM_NCLBUTTONUP:
    if (!a->pressed_caption) { break; }
    if (a->pressed_caption == LRESULT(wp)) {
      WPARAM command = wp == HTMINBUTTON ? SC_MINIMIZE : wp == HTCLOSE ? SC_CLOSE : IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE;
      PostMessageW(hwnd, WM_SYSCOMMAND, command, 0);
    }
    a->pressed_caption = 0;
    a->dirty = true;
    return 0;
  case WM_MOUSEMOVE: {
    if (a->pressed.part == Part::Splitter) {
      a->sidebar_w = std::clamp(x, theme::MIN_SIDEBAR, std::max(theme::MIN_SIDEBAR, a->gfx.width_dip() * 0.6f));
      a->tab_scroll = std::clamp(a->tab_scroll, 0.0f, max_tab_scroll(*a));
    }
    a->hover = hit_test(*a, x, y);
    a->mouse_x = x;
    a->mouse_y = y;
    if (a->pressed.part == Part::Code) { drag_to(*a, position_at(*a, x, y)); }
    if (a->pressed.part == Part::Bar) { drag_bar(*a, a->pressed.tab, x, y); }
    if (a->pressed.part == Part::Tab) { drag_tab(*a, x); }
    if (a->pressed == Target{Part::Search, 0}) { press_search(*a, x, true); }
    if (a->pressed.part == Part::ProjectSearch && (a->pressed.tab == 0 || a->pressed.tab == 7 || a->pressed.tab == 8)) {
      press_project_search(*a, a->pressed.tab == 0 ? 0 : a->pressed.tab == 7 ? 1 : 2, x, true);
    }
    if (a->hover.part == Part::Menu && a->file_menu && a->popup == Popup::None) { open_file_popup(*a); }
    if (a->popup == Popup::File && !drop_zone().contains(x, y)) { a->popup = Popup::None; }
    a->near_code_scroll = a->active >= 0 && y >= theme::TOP && x >= std::max(tab_bar_x(*a), a->gfx.width_dip() - 48.0f);
    a->hover_caption = 0;
    a->dirty = true;
    TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
    TrackMouseEvent(&tme);
    return 0;
  }
  case WM_MOUSELEAVE:
    a->hover = {};
    a->near_code_scroll = false;
    a->dirty = true;
    return 0;
  case WM_SETCURSOR:
    if (LOWORD(lp) == HTCLIENT) {
      bool ibeam = a->hover.part == Part::Code || a->hover == Target{Part::Search, 0} ||
                   (a->hover.part == Part::ProjectSearch && (a->hover.tab == 0 || a->hover.tab == 7 || a->hover.tab == 8));
      SetCursor(LoadCursorW(nullptr, a->hover.part == Part::Splitter ? IDC_SIZEWE : ibeam ? IDC_IBEAM : IDC_ARROW));
      return TRUE;
    }
    break;
  case WM_LBUTTONDOWN:
    a->pressed = hit_test(*a, x, y);
    if (a->pressed.part != Part::Menu && a->pressed.part != Part::Item) {
      a->file_menu = false;
      a->popup = Popup::None;
    }
    a->dirty = true;
    SetCapture(hwnd);
    SetFocus(hwnd);
    if (a->pressed.part == Part::Bar) { press_bar(*a, a->pressed.tab, x, y); }
    if (a->pressed.part == Part::Tab) {
      a->tab_dragging = false;
      a->tab_drag_start_x = x;
      a->tab_grab = x - tab_rect(*a, a->pressed.tab).x;
      SetTimer(hwnd, DRAG_TIMER, 30, nullptr);
    }
    if (a->pressed == Target{Part::Search, 0}) { press_search(*a, x, wp & MK_SHIFT); }
    if (a->pressed.part == Part::ProjectSearch && (a->pressed.tab == 0 || a->pressed.tab == 7 || a->pressed.tab == 8)) {
      press_project_search(*a, a->pressed.tab == 0 ? 0 : a->pressed.tab == 7 ? 1 : 2, x, wp & MK_SHIFT);
    } else if (a->pressed.part != Part::Bar) {
      a->ps.focus = -1;
    }
    if (a->pressed.part == Part::Code) {
      a->search_focus = false;
      DWORD now = GetTickCount();
      a->clicks = now - a->click_time <= GetDoubleClickTime() ? a->clicks % 3 + 1 : 1;
      a->click_time = now;
      select_at(*a, position_at(*a, x, y), a->clicks, wp & MK_SHIFT);
      SetTimer(hwnd, DRAG_TIMER, 30, nullptr);
    }
    return 0;
  case WM_MBUTTONUP: {
    Target target = hit_test(*a, x, y);
    if (target.part == Part::Tab || target.part == Part::CloseTab) {
      a->popup = Popup::None;
      close_tabs(*a, target.tab, target.tab + 1, false);
    }
    return 0;
  }
  case WM_RBUTTONUP: {
    a->popup = Popup::None;
    a->file_menu = false;
    Target target = hit_test(*a, x, y);
    if (target.part == Part::Tab || target.part == Part::CloseTab) {
      a->popup = Popup::Tab;
      a->popup_tab = target.tab;
      a->popup_x = std::min(x, a->gfx.width_dip() - 178);
      a->popup_y = y;
    } else if (sidebar_visible(*a) && x < a->sidebar_w && y >= theme::TREE_TOP &&
               (target.part != Part::Row || a->rows[target.tab].file < 0)) {
      a->popup = Popup::Tree;
      a->popup_dir = target.part == Part::Row ? a->rows[target.tab].path : std::string();
      a->popup_x = std::min(x, a->gfx.width_dip() - 178);
      a->popup_y = std::min(y, a->gfx.height_dip() - 48);
    } else if (target.part == Part::Code && a->active >= 0 && !is_search_tab(*a) &&
               tab_file(*a, a->active).kind != nullptr && !tab_file(*a, a->active).is_bytecode) {
      a->popup = Popup::Code;
      a->popup_pos = position_at(*a, x, y);
      a->popup_x = std::min(x, a->gfx.width_dip() - 178);
      a->popup_y = std::min(y, a->gfx.height_dip() - 48);
    }
    a->dirty = true;
    return 0;
  }
  case WM_LBUTTONUP: {
    Target pressed = a->pressed;
    bool dragged = a->tab_dragging;
    a->tab_dragging = false;
    ReleaseCapture();
    if (!dragged && pressed == hit_test(*a, x, y)) { activate(*a, pressed); }
    a->dirty = true;
    return 0;
  }
  case WM_CAPTURECHANGED:
    KillTimer(hwnd, DRAG_TIMER);
    a->tab_dragging = false;
    a->pressed = {};
    a->dirty = true;
    return 0;
  case WM_MOUSEHWHEEL:
    a->code_scroll_x = std::clamp(a->code_scroll_x + GET_WHEEL_DELTA_WPARAM(wp) * 0.5f, 0.0f, max_scroll(*a, true));
    a->dirty = true;
    return 0;
  case WM_MOUSEWHEEL: {
    POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd, &pt);
    float px = pt.x / a->dpi, py = pt.y / a->dpi;
    if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) {
      zoom(*a, a->zoom + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 0.1f : -0.1f));
      return 0;
    }
    float step = GET_WHEEL_DELTA_WPARAM(wp) * 0.5f;
    if ((GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) && a->active >= 0) {
      a->code_scroll_x = std::clamp(a->code_scroll_x - step, 0.0f, max_scroll(*a, true));
      a->dirty = true;
      return 0;
    }
    auto scroll = [&](float& value, float max) { value = std::clamp(value - step, 0.0f, std::max(0.0f, max)); };
    if (sidebar_visible(*a) && px < a->sidebar_w && py > theme::BAR_H) { scroll(a->tree_scroll, a->rows.size() * theme::ROW_H - tree_h(*a)); }
    else if (py >= theme::BAR_H && py < theme::TOP && px >= tab_bar_x(*a)) { scroll(a->tab_scroll, max_tab_scroll(*a)); }
    else if (a->active >= 0 && py >= code_top(*a) && px >= tab_bar_x(*a)) {
      float max = max_scroll(*a, false);
      scroll(a->code_scroll, max);
      if (is_search_tab(*a)) { a->ps.scroll_y = a->code_scroll; }
      if (max > 0) {
        a->show_code_scroll = true;
        SetTimer(hwnd, SCROLL_TIMER, SCROLL_HIDE_MS, nullptr);
      }
    }
    a->dirty = true;
    return 0;
  }
  case WM_CHAR:
    if (is_search_tab(*a) && a->ps.focus >= 0 && GetKeyState(VK_CONTROL) >= 0) { project_search_char(*a, wchar_t(wp)); }
    else if (a->search_focus && GetKeyState(VK_CONTROL) >= 0) { search_char(*a, wchar_t(wp)); }
    return 0;
  case WM_KEYDOWN:
    if (is_search_tab(*a)) {
      bool ctrl = GetKeyState(VK_CONTROL) < 0;
      bool shift = GetKeyState(VK_SHIFT) < 0;
      if (wp == 'F' && ctrl) {
        a->ps.focus = 0;
        a->ps.anchor[0] = 0;
        a->ps.caret[0] = int(a->ps.fields[0].size());
        a->dirty = true;
        return 0;
      }
      if (wp == VK_TAB && a->ps.focus >= 0) {
        int next = a->ps.filters_open ? (a->ps.focus + (shift ? 2 : 1)) % 3 : 0;
        a->ps.focus = next;
        a->ps.anchor[next] = 0;
        a->ps.caret[next] = int(a->ps.fields[next].size());
        a->dirty = true;
        return 0;
      }
      if (wp == VK_ESCAPE) {
        a->ps.focus = -1;
        a->popup = Popup::None;
        a->file_menu = false;
        a->dirty = true;
        return 0;
      }
      if (a->ps.focus >= 0 && (!ctrl || wp == 'A' || wp == 'C' || wp == 'X' || wp == 'V')) {
        project_search_key(*a, wp);
        return 0;
      }
    }
    if (wp == VK_ESCAPE && a->search_open) { close_search(*a); }
    if (wp == 'F' && GetKeyState(VK_CONTROL) < 0) {
      open_search(*a);
      return 0;
    }
    if (a->search_focus && (GetKeyState(VK_CONTROL) >= 0 || wp == 'A' || wp == 'C' || wp == 'X' || wp == 'V')) {
      search_key(*a, wp);
      return 0;
    }
    if (wp == VK_ESCAPE) {
      a->popup = Popup::None;
      a->file_menu = false;
      a->dirty = true;
    }
    if (GetKeyState(VK_CONTROL) >= 0) { break; }
    if (wp == 'C') { copy_selection(*a); }
    if (wp == 'A' && a->active >= 0) {
      select_all(*a);
      a->dirty = true;
    }
    if (wp == VK_OEM_PLUS || wp == VK_ADD) { zoom(*a, a->zoom + 0.1f); }
    else if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) { zoom(*a, a->zoom - 0.1f); }
    else if (wp == '0' || wp == VK_NUMPAD0) { zoom(*a, 1.0f); }
    return 0;
  case ZIP_SAVED:
    a->saving = false;
    a->dirty = true;
    MessageBoxW(hwnd, wp ? L"Project saved." : L"Could not save the zip.", APP_NAME, wp ? MB_ICONINFORMATION : MB_ICONERROR);
    return 0;
  case WM_TIMER:
    if (wp == DRAG_TIMER && a->tab_dragging && a->pressed.part == Part::Tab) {
      float left = tab_bar_x(*a) + theme::TABS_X + 12.0f;
      float right = a->gfx.width_dip() - 12.0f;
      float side = a->mouse_x < left ? a->mouse_x - left : std::max(0.0f, a->mouse_x - right);
      if (side != 0) {
        a->tab_scroll = std::clamp(a->tab_scroll + side * 0.5f, 0.0f, max_tab_scroll(*a));
        drag_tab(*a, a->mouse_x);
        a->dirty = true;
      }
    }
    if (wp == DRAG_TIMER && a->pressed.part == Part::Code && a->active >= 0) {
      float past = a->mouse_y < code_top(*a) ? a->mouse_y - code_top(*a) : std::max(0.0f, a->mouse_y - a->gfx.height_dip() + 8);
      float side = a->mouse_x < code_left(*a) ? a->mouse_x - code_left(*a) : std::max(0.0f, a->mouse_x - a->gfx.width_dip() + 8);
      if (past != 0 || side != 0) {
        a->code_scroll = std::clamp(a->code_scroll + past * 0.5f, 0.0f, max_scroll(*a, false));
        a->code_scroll_x = std::clamp(a->code_scroll_x + side * 0.5f, 0.0f, max_scroll(*a, true));
        drag_to(*a, position_at(*a, a->mouse_x, a->mouse_y));
        a->dirty = true;
      }
    }
    if (wp == PS_TIMER) {
      run_project_search(*a);
    }
    if (wp == SCROLL_TIMER) {
      KillTimer(hwnd, SCROLL_TIMER);
      a->show_code_scroll = false;
      a->dirty = true;
    }
    return 0;
  case DECOMPILED:
    load(*a, std::move(*std::unique_ptr<Project>(reinterpret_cast<Project*>(lp))));
    return 0;
  case BYTECODE_LOADED: {
    std::unique_ptr<BytecodeResult> res(reinterpret_cast<BytecodeResult*>(lp));
    if (res->input != a->project.input) { return 0; }
    if (!res->error.empty()) {
      MessageBoxW(hwnd, res->error.c_str(), APP_NAME, MB_ICONERROR);
      return 0;
    }
    for (int i = 0; i < int(a->tabs.size()); ++i) {
      if (a->tabs[i] >= 0 && a->project.files[a->tabs[i]].is_bytecode &&
          a->project.files[a->tabs[i]].path == res->file.path) {
        select(*a, i);
        a->dirty = true;
        return 0;
      }
    }
    int idx = int(a->project.files.size());
    a->project.files.push_back(std::move(res->file));
    a->tabs.push_back(idx);
    select(*a, int(a->tabs.size()) - 1);
    a->dirty = true;
    return 0;
  }
  case WM_DROPFILES: {
    HDROP drop = reinterpret_cast<HDROP>(wp);
    wchar_t path[MAX_PATH];
    for (UINT i = 0; DragQueryFileW(drop, i, path, MAX_PATH); ++i) {
      open_path(*a, path);
      if (i + 1 >= DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0)) { break; }
    }
    DragFinish(drop);
    a->dirty = true;
    return 0;
  }
  case WM_DPICHANGED: {
    a->dpi = HIWORD(wp) / 96.0f;
    a->gfx.set_dpi_scale(a->dpi);
    auto* r = reinterpret_cast<RECT*>(lp);
    SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
    a->dirty = true;
    return 0;
  }
  case WM_SIZE:
    if (a->gfx.is_ready() && wp != SIZE_MINIMIZED) {
      a->gfx.resize(LOWORD(lp), HIWORD(lp));
      a->sidebar_w = std::clamp(a->sidebar_w, theme::MIN_SIDEBAR, std::max(theme::MIN_SIDEBAR, a->gfx.width_dip() * 0.6f));
      a->tab_scroll = std::clamp(a->tab_scroll, 0.0f, max_tab_scroll(*a));
      a->tree_scroll = std::clamp(a->tree_scroll, 0.0f, std::max(0.0f, a->rows.size() * theme::ROW_H - tree_h(*a)));
      if (is_search_tab(*a)) {
        a->code_scroll = std::clamp(a->code_scroll, 0.0f, max_scroll(*a, false));
        a->ps.scroll_y = a->code_scroll;
      }
      render(*a);
    }
    return 0;
  case WM_DESTROY:
    a->running = false;
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

std::string load_asset(HINSTANCE inst, int id) {
  HRSRC res = FindResourceW(inst, MAKEINTRESOURCEW(id), RT_RCDATA);
  if (!res) { return {}; }
  const char* data = static_cast<const char*>(LockResource(LoadResource(inst, res)));
  return data ? std::string(data, SizeofResource(inst, res)) : std::string();
}

}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int show) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  WNDCLASSEXW wc = {};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = wnd_proc;
  wc.hInstance = inst;
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.hIconSm = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.lpszClassName = APP_NAME;
  RegisterClassExW(&wc);

  App app;
  app.icons = {load_asset(inst, 201), load_asset(inst, 202), load_asset(inst, 203), load_asset(inst, 204), load_asset(inst, 205),
               load_asset(inst, 206), load_asset(inst, 207), load_asset(inst, 208), load_asset(inst, 209), load_asset(inst, 210),
               load_asset(inst, 211), load_asset(inst, 212), load_asset(inst, 213), load_asset(inst, 214),
               load_asset(inst, 215), load_asset(inst, 216), load_asset(inst, 217), load_asset(inst, 218),
               load_asset(inst, 219), load_asset(inst, 220), load_asset(inst, 221), load_asset(inst, 222),
               "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"m21 21-4.34-4.34\"/><circle cx=\"11\" cy=\"11\" r=\"8\"/></svg>",
               "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M3 6h18\"/><path d=\"M7 12h10\"/><path d=\"M10 18h4\"/></svg>"};
  app.hwnd = CreateWindowExW(0, APP_NAME, APP_NAME, WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, 1000, 680, nullptr, nullptr, inst, nullptr);
  if (!app.hwnd) { return 1; }
  app.dpi = GetDpiForWindow(app.hwnd) / 96.0f;
  SetWindowLongPtrW(app.hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));

  BOOL dark = TRUE;
  DWORD corner = 1;
  HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
  using SetAttr = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
  if (auto set = dwm ? reinterpret_cast<SetAttr>(reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute"))) : nullptr) {
    set(app.hwnd, 20, &dark, sizeof(dark));
    set(app.hwnd, 33, &corner, sizeof(corner));
  }
  SetWindowPos(app.hwnd, nullptr, 0, 0, int(1000 * app.dpi), int(680 * app.dpi), SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);

  RECT rc;
  GetClientRect(app.hwnd, &rc);
  if (!app.gfx.init(app.hwnd, rc.right, rc.bottom, app.dpi)) {
    MessageBoxW(app.hwnd, L"Direct3D 11 initialization failed.", APP_NAME, MB_ICONERROR);
    return 1;
  }
  std::string font = load_asset(inst, 101);
  app.gfx.load_font(font.data(), font.size());

  zoom(app, 1.0f);
  DragAcceptFiles(app.hwnd, TRUE);
  ShowWindow(app.hwnd, show);

  while (app.running) {
    if (!app.dirty) { WaitMessage(); }
    MSG msg = {};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) { app.running = false; }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    if (app.running && app.dirty) {
      app.dirty = false;
      if (!IsIconic(app.hwnd)) { render(app); }
    }
  }
  app.gfx.shutdown();
  return 0;
}

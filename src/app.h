#pragma once

#include <lattice/lattice.h>
#include "project.h"
#include "theme.h"

#include <windows.h>

#include <set>
#include <string>
#include <vector>

constexpr wchar_t APP_NAME[] = L"JavaDecompiler";

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

enum class Part { None, Menu, Back, Forward, Tab, CloseTab, Splitter, NewFile, Row, Item, Code };
enum class Popup { None, File, Tab };
constexpr UINT_PTR DRAG_TIMER = 2;

struct Pos {
  int line = 0;
  int column = 0;
};
constexpr UINT ZIP_SAVED = WM_APP + 2;
constexpr float ITEM_H = 30.0f;
constexpr UINT DECOMPILED = WM_APP + 1;
constexpr UINT_PTR SCROLL_TIMER = 1;
constexpr UINT SCROLL_HIDE_MS = 900;

struct Target {
  Part part = Part::None;
  int tab = -1;
  bool operator==(const Target&) const = default;
};

struct Icons {
  std::string menu, back, forward, close, plus, file, folder, folder_open, right, down;
  std::string klass, interface_type, enum_type, record, annotation, abstract_class, exception, pin;
};

struct App {
  LatContext gfx;
  Icons icons;
  HWND hwnd = nullptr;
  float dpi = 1.0f;
  float zoom = 1.0f;
  float char_w = 7.5f;
  Popup popup = Popup::None;
  float popup_x = 8.0f;
  float popup_y = 34.0f;
  int popup_tab = -1;
  std::set<int> pinned;
  Pos anchor;
  Pos caret;
  float mouse_x = 0.0f;
  float mouse_y = 0.0f;
  int clicks = 0;
  DWORD click_time = 0;
  bool saving = false;
  Project project;
  std::vector<TreeRow> rows;
  std::set<std::string> open_dirs;
  std::vector<int> tabs;
  int active = -1;
  float tree_scroll = 0.0f;
  float code_scroll = 0.0f;
  bool show_code_scroll = false;
  bool near_code_scroll = false;
  bool loading = false;
  float tab_scroll = 0.0f;
  float sidebar_w = 260.0f;
  bool file_menu = false;
  Target hover;
  Target pressed;
  LRESULT hover_caption = 0;
  LRESULT pressed_caption = 0;
  bool running = true;
  bool dirty = true;
};

bool sidebar_visible(const App& a);
float tab_bar_x(const App& a);
float tree_h(const App& a);
float view_h(const App& a);
float max_tab_scroll(const App& a);
float tab_view_w(const App& a);
const SourceFile& tab_file(const App& a, int i);
bool item_enabled(const App& a, int i);
Rect menu_rect(const App& a);
Target hit_test(const App& a, float x, float y);
void render(App& a);
int item_count(const App& a);
Rect drop_zone();
float line_height(const App& a);
float code_left(const App& a);
Pos position_at(const App& a, float x, float y);
void select_at(App& a, Pos pos, int clicks, bool extend);
void select_all(App& a);
void copy_selection(const App& a);
void draw_selection(App& a);

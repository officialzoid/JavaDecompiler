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

enum class Part { None, Menu, Back, Forward, Tab, CloseTab, Splitter, NewFile, Row, Item, Code, Search, Bar, ProjectSearch, SearchCard, SearchCode };
struct Match {
  int line = 0;
  int from = 0;
  int to = 0;
};
struct SearchChunk {
  int from = 0;
  int to = 0;
  float y = 0.0f;
};
struct SearchCard {
  int file = -1;
  bool open = true;
  int first_match = 0;
  int match_count = 0;
  std::vector<SearchChunk> chunks;
  float y = 0.0f;
  float height = 0.0f;
};
struct IndexedFile {
  int file = -1;
  std::string path_lower;
  std::string name_lower;
  std::string text;
  std::vector<uint32_t> line_starts;
};
struct ProjectSearch {
  std::vector<IndexedFile> index;
  bool indexed = false;
  bool filters_open = true;
  bool match_case = false;
  bool whole_word = false;
  bool use_regex = false;
  bool bad_regex = false;
  bool dirty_query = false;
  int focus = -1;
  std::wstring fields[3];
  int anchor[3] = {};
  int caret[3] = {};
  float scroll_x[3] = {};
  std::vector<Match> matches;
  std::vector<SearchCard> cards;
  std::set<int> collapsed;
  int current = -1;
  float scroll_y = 0.0f;
  float total_h = 0.0f;
  float layout_zoom = 0.0f;
};
enum class Popup { None, File, Tab, Tree, Code };
constexpr int SEARCH_TAB = -2;
constexpr UINT_PTR DRAG_TIMER = 2;
constexpr UINT_PTR PS_TIMER = 3;

struct Pos {
  int line = 0;
  int column = 0;
};
constexpr UINT ZIP_SAVED = WM_APP + 2;
constexpr UINT BYTECODE_LOADED = WM_APP + 3;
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
  std::string klass, interface_type, enum_type, record, annotation, abstract_class, exception, pin, match_case, whole_word, regex, left, search, filter;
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
  std::string popup_dir;
  Pos popup_pos;
  ProjectSearch ps;
  std::set<int> pinned;
  Pos anchor;
  Pos press;
  bool search_open = false;
  bool search_focus = false;
  bool match_case = false;
  bool whole_word = false;
  bool use_regex = false;
  bool bad_regex = false;
  std::wstring query;
  int query_anchor = 0;
  int query_caret = 0;
  std::vector<Match> matches;
  int current = -1;
  float code_scroll_x = 0.0f;
  float grab = 0.0f;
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
  bool tab_dragging = false;
  float tab_drag_start_x = 0.0f;
  float tab_grab = 0.0f;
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
void drag_to(App& a, Pos pos);
void set_clipboard(HWND hwnd, const std::wstring& text);
float code_top(const App& a);
float max_scroll(const App& a, bool horizontal);
bool on_track(const App& a, bool horizontal, float x, float y);
void press_bar(App& a, bool horizontal, float x, float y);
void drag_bar(App& a, bool horizontal, float x, float y);
void draw_bars(App& a);
void find_matches(App& a);
void open_search(App& a);
void close_search(App& a);
int search_hit(const App& a, float x, float y);
void press_search(App& a, float x, bool extend);
void activate_search(App& a, int i);
void search_char(App& a, wchar_t c);
void search_key(App& a, WPARAM key);
void draw_search(App& a);
bool is_search_tab(const App& a, int index);
bool is_search_tab(const App& a);
float project_search_h(const App& a);
void reset_project_search(App& a);
void index_single_file(App& a, int file);
void layout_project_search(App& a);
void run_project_search(App& a);
void step_project_match(App& a, int direction);
int project_search_hit(const App& a, float x, float y);
int project_search_card_hit(const App& a, float x, float y, bool& on_header);
bool project_search_pick_line(const App& a, int card_idx, float y, int& file, int& line, int& from, int& to);
void press_project_search(App& a, int field, float x, bool extend);
void activate_project_search(App& a, int id);
void project_search_char(App& a, wchar_t c);
void project_search_key(App& a, WPARAM key);
void toggle_search_card(App& a, int card_idx);
void draw_project_search(App& a);
std::wstring stem(const std::wstring& name);
const std::string& kind_icon(const App& a, const std::string& kind);
void hairline(App& a, float x, float y, float w, float h);
Rect tab_rect(const App& a, int i);
std::pair<int, int> tab_group(const App& a, int i);
float dragged_tab_x(const App& a);

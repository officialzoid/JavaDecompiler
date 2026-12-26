#include "highlight.h"
#include "project.h"

#include <tree_sitter/api.h>

#include <algorithm>
#include <cctype>
#include <cstring>

extern "C" const TSLanguage* tree_sitter_java();

namespace {

void paint(std::vector<Token>& colors, TSNode node, Token token) {
  for (uint32_t i = ts_node_start_byte(node); i < ts_node_end_byte(node); ++i) { colors[i] = token; }
}

TSNode child(TSNode node, const char* field) {
  return ts_node_child_by_field_name(node, field, uint32_t(std::strlen(field)));
}

void visit(TSNode node, std::vector<Token>& colors) {
  std::string type = ts_node_type(node);
  if (type.ends_with("comment")) { paint(colors, node, Token::Comment); return; }
  if (type == "string_literal" || type == "character_literal") { paint(colors, node, Token::String); return; }
  if (type.ends_with("literal") && type != "null_literal") { paint(colors, node, Token::Number); return; }

  bool word = !ts_node_is_named(node) && std::isalpha(static_cast<unsigned char>(type[0]));
  bool primitive = type == "integral_type" || type == "floating_point_type" || type == "boolean_type" || type == "void_type";
  if (word || primitive ||
      type == "this" || type == "super" || type == "true" || type == "false" || type == "null_literal") {
    paint(colors, node, Token::Keyword);
  }

  for (uint32_t i = 0; i < ts_node_child_count(node); ++i) { visit(ts_node_child(node, i), colors); }

  if (type == "annotation" || type == "marker_annotation") {
    paint(colors, node, Token::Annotation);
  } else if (type == "method_declaration") {
    paint(colors, child(node, "name"), Token::Method);
  } else if (type == "field_access") {
    paint(colors, child(node, "field"), Token::Field);
  } else if (type == "field_declaration") {
    paint(colors, child(child(node, "declarator"), "name"), Token::Field);
  }
}

const char* kind_of(TSNode root, const std::string& source) {
  for (uint32_t i = 0; i < ts_node_named_child_count(root); ++i) {
    TSNode node = ts_node_named_child(root, i);
    std::string type = ts_node_type(node);
    if (type == "interface_declaration") { return "interface"; }
    if (type == "enum_declaration") { return "enum"; }
    if (type == "record_declaration") { return "record"; }
    if (type == "annotation_type_declaration") { return "annotation"; }
    if (type != "class_declaration") { continue; }
    uint32_t start = ts_node_start_byte(node);
    std::string head = source.substr(start, source.find('{', start) - start);
    if (head.find("abstract ") != std::string::npos) { return "abstract"; }
    if (head.find("Exception") != std::string::npos) { return "exception"; }
    return "class";
  }
  return "class";
}

}

const char* highlight(const std::string& source, std::vector<Line>& lines) {
  TSParser* parser = ts_parser_new();
  ts_parser_set_language(parser, tree_sitter_java());
  TSTree* tree = ts_parser_parse_string(parser, nullptr, source.data(), uint32_t(source.size()));
  std::vector<Token> colors(source.size(), Token::Plain);
  visit(ts_tree_root_node(tree), colors);
  const char* kind = kind_of(ts_tree_root_node(tree), source);
  ts_tree_delete(tree);
  ts_parser_delete(parser);

  size_t start = 0;
  while (start < source.size()) {
    size_t end = std::min(source.find('\n', start), source.size());
    Line line;
    int column = 0;
    for (size_t from = start; from < end;) {
      size_t to = from + 1;
      while (to < end && (colors[to] == colors[from] || (source[to] & 0xC0) == 0x80)) { ++to; }
      std::wstring text = widen(source.substr(from, to - from));
      int width = int(text.size());
      line.push_back({std::move(text), column, colors[from]});
      column += width;
      from = to;
    }
    lines.push_back(std::move(line));
    start = end + 1;
  }
  return kind;
}

namespace {

std::string node_text(TSNode node, const std::string& source) {
  if (ts_node_is_null(node)) { return {}; }
  uint32_t a = ts_node_start_byte(node), b = ts_node_end_byte(node);
  return b > a ? source.substr(a, b - a) : std::string();
}

void collect_target_path(TSNode node, uint32_t target_byte, const std::string& source,
                         std::vector<std::string>& classes, TSNode& callable) {
  if (ts_node_start_byte(node) > target_byte || ts_node_end_byte(node) <= target_byte) { return; }
  std::string type = ts_node_type(node);
  if (type == "class_declaration" || type == "interface_declaration" ||
      type == "enum_declaration" || type == "record_declaration" ||
      type == "annotation_type_declaration") {
    TSNode name = child(node, "name");
    if (!ts_node_is_null(name)) { classes.push_back(node_text(name, source)); }
  }
  if (type == "method_declaration" || type == "constructor_declaration" ||
      type == "compact_constructor_declaration" || type == "static_initializer") {
    callable = node;
    return;
  }
  for (uint32_t i = 0; i < ts_node_named_child_count(node); ++i) {
    TSNode c = ts_node_named_child(node, i);
    if (ts_node_start_byte(c) <= target_byte && target_byte < ts_node_end_byte(c)) {
      collect_target_path(c, target_byte, source, classes, callable);
      break;
    }
  }
}

bool is_bytecode_keyword(const std::string& w) {
  static const char* const words[] = {
      "public", "private", "protected", "static", "final", "abstract", "synchronized", "native",
      "strictfp", "default", "class", "interface", "enum", "record", "extends", "implements",
      "throws", "void", "int", "long", "double", "float", "boolean", "byte", "char", "short",
      "Compiled", "from", "line", "descriptor", "flags", "Code", "LineNumberTable",
      "LocalVariableTable", "LocalVariableTypeTable", "Exception", "table", "StackMapTable"
  };
  for (const char* k : words) {
    if (w == k) { return true; }
  }
  return false;
}

bool is_ident_char(unsigned char c) { return std::isalnum(c) || c == '_' || c == '$'; }

void paint_range(std::vector<Token>& colors, size_t a, size_t b, Token token) {
  for (size_t i = a; i < b; ++i) { colors[i] = token; }
}

void highlight_bc_line(const std::string& ln, std::vector<Token>& colors) {
  size_t n = ln.size();
  colors.assign(n, Token::Plain);
  size_t comment = std::string::npos;
  bool in_str = false;
  char quote = 0;
  for (size_t i = 0; i < n; ++i) {
    char c = ln[i];
    if (in_str) {
      if (c == '\\' && i + 1 < n) { ++i; continue; }
      if (c == quote) { in_str = false; }
      continue;
    }
    if (c == '"' || c == '\'') { in_str = true; quote = c; continue; }
    if (c == '/' && i + 1 < n && ln[i + 1] == '/') { comment = i; break; }
  }
  size_t code_end = comment == std::string::npos ? n : comment;
  if (comment != std::string::npos) { paint_range(colors, comment, n, Token::Comment); }

  size_t p = 0;
  while (p < code_end && ln[p] == ' ') { ++p; }
  if (p >= code_end) { return; }

  size_t d = p;
  while (d < code_end && std::isdigit(static_cast<unsigned char>(ln[d]))) { ++d; }
  if (d > p && d < code_end && ln[d] == ':') {
    paint_range(colors, p, d + 1, Token::Number);
    size_t op = d + 1;
    while (op < code_end && ln[op] == ' ') { ++op; }
    size_t op_end = op;
    while (op_end < code_end && is_ident_char(static_cast<unsigned char>(ln[op_end]))) { ++op_end; }
    if (op_end > op) { paint_range(colors, op, op_end, Token::Keyword); }
    for (size_t i = op_end; i < code_end;) {
      char c = ln[i];
      if (c == '"' || c == '\'') {
        size_t s = i++;
        while (i < code_end) {
          if (ln[i] == '\\' && i + 1 < code_end) { i += 2; continue; }
          if (ln[i++] == c) { break; }
        }
        paint_range(colors, s, i, Token::String);
      } else if (c == '#' && i + 1 < code_end && std::isdigit(static_cast<unsigned char>(ln[i + 1]))) {
        size_t s = i++;
        while (i < code_end && std::isdigit(static_cast<unsigned char>(ln[i]))) { ++i; }
        paint_range(colors, s, i, Token::Field);
      } else if (std::isdigit(static_cast<unsigned char>(c)) ||
                 (c == '-' && i + 1 < code_end && std::isdigit(static_cast<unsigned char>(ln[i + 1])))) {
        size_t s = i++;
        while (i < code_end && std::isdigit(static_cast<unsigned char>(ln[i]))) { ++i; }
        paint_range(colors, s, i, Token::Number);
      } else {
        ++i;
      }
    }
    return;
  }

  for (size_t i = p; i < code_end;) {
    char c = ln[i];
    if (c == '"' || c == '\'') {
      size_t s = i++;
      while (i < code_end) {
        if (ln[i] == '\\' && i + 1 < code_end) { i += 2; continue; }
        if (ln[i++] == c) { break; }
      }
      paint_range(colors, s, i, Token::String);
    } else if (std::isdigit(static_cast<unsigned char>(c))) {
      size_t s = i++;
      while (i < code_end && std::isdigit(static_cast<unsigned char>(ln[i]))) { ++i; }
      paint_range(colors, s, i, Token::Number);
    } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_' || c == '$') {
      size_t s = i++;
      while (i < code_end && is_ident_char(static_cast<unsigned char>(ln[i]))) { ++i; }
      std::string w = ln.substr(s, i - s);
      if (i < code_end && ln[i] == ':' && (w == "Code" || w == "LineNumberTable" || w == "LocalVariableTable" ||
          w == "LocalVariableTypeTable" || w == "StackMapTable" || w == "Signature" ||
          w == "Exceptions" || w == "descriptor" || w == "flags")) {
        paint_range(colors, s, i + 1, Token::Field);
      } else if (i < code_end && ln[i] == '=') {
        paint_range(colors, s, i, Token::Field);
      } else if (i < code_end && ln[i] == '(') {
        paint_range(colors, s, i, Token::Method);
      } else if (is_bytecode_keyword(w)) {
        paint_range(colors, s, i, Token::Keyword);
      }
    } else {
      ++i;
    }
  }
}

}

std::string simplify_java_type(const std::string& raw) {
  std::string no_gen;
  int depth = 0;
  for (char c : raw) {
    if (c == '<') { ++depth; }
    else if (c == '>' && depth > 0) { --depth; }
    else if (depth == 0 && c != ' ' && c != '\t' && c != '\r' && c != '\n') { no_gen.push_back(c); }
  }
  for (size_t pos; (pos = no_gen.find("...")) != std::string::npos;) {
    no_gen.replace(pos, 3, "[]");
  }
  size_t br = no_gen.find('[');
  std::string base = br == std::string::npos ? no_gen : no_gen.substr(0, br);
  std::string suffix = br == std::string::npos ? std::string() : no_gen.substr(br);
  size_t sep = base.find_last_of(".$");
  if (sep != std::string::npos) { base = base.substr(sep + 1); }
  return base + suffix;
}

BytecodeTarget find_bytecode_target(const std::string& path, const std::vector<Line>& lines, int line) {
  BytecodeTarget target;
  std::string norm = path;
  std::replace(norm.begin(), norm.end(), '\\', '/');
  size_t slash = norm.rfind('/');
  std::string pkg = slash == std::string::npos ? std::string() : norm.substr(0, slash);
  std::string file = slash == std::string::npos ? norm : norm.substr(slash + 1);
  size_t dot = file.rfind('.');
  std::string base_class = dot == std::string::npos ? file : file.substr(0, dot);

  std::string source;
  uint32_t target_byte = 0;
  for (int i = 0; i < int(lines.size()); ++i) {
    if (i == line) { target_byte = uint32_t(source.size()); }
    for (const Span& span : lines[i]) { source += narrow(span.text); }
    source.push_back('\n');
  }
  while (target_byte < source.size() && (source[target_byte] == ' ' || source[target_byte] == '\t')) {
    ++target_byte;
  }

  TSParser* parser = ts_parser_new();
  ts_parser_set_language(parser, tree_sitter_java());
  TSTree* tree = ts_parser_parse_string(parser, nullptr, source.data(), uint32_t(source.size()));
  std::vector<std::string> classes;
  TSNode callable = {};
  collect_target_path(ts_tree_root_node(tree), target_byte, source, classes, callable);

  if (classes.empty()) { classes.push_back(base_class); }
  if (!ts_node_is_null(callable)) {
    std::string ctype = ts_node_type(callable);
    if (ctype == "static_initializer") {
      target.is_static_init = true;
      target.method = "<clinit>";
    } else if (ctype == "constructor_declaration" || ctype == "compact_constructor_declaration") {
      target.is_constructor = true;
      target.method = "<init>";
    } else {
      target.method = node_text(child(callable, "name"), source);
    }
    TSNode params = child(callable, "parameters");
    if (!ts_node_is_null(params)) {
      for (uint32_t i = 0; i < ts_node_named_child_count(params); ++i) {
        TSNode param = ts_node_named_child(params, i);
        std::string ptype = ts_node_type(param);
        if (ptype == "formal_parameter") {
          TSNode tn = child(param, "type");
          if (!ts_node_is_null(tn)) {
            std::string ts = node_text(tn, source);
            TSNode dims = child(param, "dimensions");
            if (!ts_node_is_null(dims)) {
              for (char c : node_text(dims, source)) {
                if (c == '[') { ts += "[]"; }
              }
            }
            target.params.push_back(simplify_java_type(ts));
          }
        } else if (ptype == "spread_parameter") {
          for (uint32_t k = 0; k < ts_node_named_child_count(param); ++k) {
            TSNode pn = ts_node_named_child(param, k);
            std::string pt = ts_node_type(pn);
            if (pt != "modifiers" && pt != "variable_declarator") {
              target.params.push_back(simplify_java_type(node_text(pn, source) + "[]"));
              break;
            }
          }
        }
      }
    }
  }

  ts_tree_delete(tree);
  ts_parser_delete(parser);

  std::string pkg_dot = pkg;
  std::replace(pkg_dot.begin(), pkg_dot.end(), '/', '.');
  std::string joined;
  std::string sub;
  if (!pkg.empty()) {
    for (char c : pkg) {
      if (c == '/') { sub += " > "; }
      else { sub.push_back(c); }
    }
  }
  for (size_t i = 0; i < classes.size(); ++i) {
    if (i > 0) { joined.push_back('$'); }
    joined += classes[i];
    if (!sub.empty()) { sub += " > "; }
    sub += classes[i];
  }
  target.binary_class = pkg_dot.empty() ? joined : (pkg_dot + "." + joined);
  if (!target.method.empty()) { sub += " > " + target.method; }
  target.subtitle = widen(sub);

  target.key = "bytecode:" + target.binary_class;
  if (target.is_static_init) {
    target.key += "#<clinit>";
  } else if (!target.method.empty()) {
    target.key += "#" + target.method + "(";
    for (size_t i = 0; i < target.params.size(); ++i) {
      if (i > 0) { target.key.push_back(','); }
      target.key += target.params[i];
    }
    target.key.push_back(')');
  }
  return target;
}

void highlight_bytecode(const std::string& source, std::vector<Line>& lines) {
  std::vector<Token> colors;
  for (size_t start = 0; start < source.size();) {
    size_t end = std::min(source.find('\n', start), source.size());
    std::string ln = source.substr(start, end - start);
    if (!ln.empty() && ln.back() == '\r') { ln.pop_back(); }
    for (size_t tab; (tab = ln.find('\t')) != std::string::npos;) { ln.replace(tab, 1, "    "); }
    highlight_bc_line(ln, colors);
    Line line;
    int column = 0;
    for (size_t from = 0; from < ln.size();) {
      size_t to = from + 1;
      while (to < ln.size() && (colors[to] == colors[from] || (ln[to] & 0xC0) == 0x80)) { ++to; }
      std::wstring text = widen(ln.substr(from, to - from));
      int width = int(text.size());
      line.push_back({std::move(text), column, colors[from]});
      column += width;
      from = to;
    }
    lines.push_back(std::move(line));
    start = end + 1;
  }
}

#include "highlight.h"
#include "project.h"

#include <tree_sitter/api.h>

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

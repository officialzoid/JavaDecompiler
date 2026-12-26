#pragma once

#include <string>
#include <vector>

enum class Token { Plain, Keyword, String, Number, Comment, Annotation, Method, Field };

struct Span {
  std::wstring text;
  int column = 0;
  Token token = Token::Plain;
};

using Line = std::vector<Span>;

struct BytecodeTarget {
  std::string key;
  std::string binary_class;
  std::wstring subtitle;
  std::string method;
  std::vector<std::string> params;
  bool is_constructor = false;
  bool is_static_init = false;
};

const char* highlight(const std::string& source, std::vector<Line>& lines);
std::string simplify_java_type(const std::string& raw);
BytecodeTarget find_bytecode_target(const std::string& path, const std::vector<Line>& lines, int line);
void highlight_bytecode(const std::string& source, std::vector<Line>& lines);

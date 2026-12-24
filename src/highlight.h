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

const char* highlight(const std::string& source, std::vector<Line>& lines);

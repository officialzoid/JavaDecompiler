#pragma once

#include <windows.h>

#include <algorithm>
#include <set>
#include <thread>
#include "highlight.h"
#include <string>
#include <vector>

struct SourceFile {
  std::string path;
  std::wstring name;
  std::vector<Line> lines;
  const char* kind = nullptr;
  bool loaded = true;
};

struct Project {
  std::wstring name;
  std::wstring input;
  bool is_jar = false;
  std::vector<SourceFile> files;
  std::wstring error;
};

struct TreeRow {
  std::string path;
  std::wstring label;
  int depth = 0;
  int file = -1;
};

inline std::wstring widen(const std::string& s) {
  int size = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  std::wstring out(size_t(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), size);
  return out;
}

inline std::wstring extract_vineflower() {
  wchar_t temp[MAX_PATH];
  GetTempPathW(MAX_PATH, temp);
  std::wstring path = std::wstring(temp) + L"JavaDecompiler-vineflower-1.12.0.jar";

  HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(102), RT_RCDATA);
  if (!res) { return {}; }
  const void* data = LockResource(LoadResource(nullptr, res));
  DWORD size = SizeofResource(nullptr, res);

  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
  if (file == INVALID_HANDLE_VALUE) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ? path : L""; }
  DWORD written = 0;
  WriteFile(file, data, size, &written, nullptr);
  CloseHandle(file);
  return written == size ? path : L"";
}

inline bool run_captured(std::wstring command, std::string& output, DWORD& exit_code) {
  SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
  HANDLE read = nullptr, write = nullptr;
  if (!CreatePipe(&read, &write, &inherit, 0)) { return false; }
  SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);

  STARTUPINFOW si = {};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = si.hStdError = write;
  PROCESS_INFORMATION pi = {};
  bool started = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(write);

  if (started) {
    char buffer[65536];
    DWORD got = 0;
    while (ReadFile(read, buffer, sizeof(buffer), &got, nullptr) && got > 0) { output.append(buffer, got); }
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
  }
  CloseHandle(read);
  return started;
}

inline std::wstring vineflower_command(const std::wstring& jar, const std::wstring& input) {
  unsigned threads = std::max(1u, std::thread::hardware_concurrency());
  return L"java -Xshare:auto -Dfile.encoding=UTF-8 -Dstdout.encoding=UTF-8 -jar \"" + jar +
         L"\" --log-level=ERROR --include-runtime=0 --thread-count=" + std::to_wstring(threads) +
         L" \"" + input + L"\"";
}

inline std::vector<std::string> split_lines(const std::string& text) {
  std::vector<std::string> lines;
  for (size_t start = 0; start < text.size();) {
    size_t end = std::min(text.find('\n', start), text.size());
    lines.push_back(text.substr(start, end - start));
    if (!lines.back().empty() && lines.back().back() == '\r') { lines.back().pop_back(); }
    start = end + 1;
  }
  return lines;
}

inline Project decompile(const std::wstring& input, bool is_jar) {
  Project project;
  project.name = input.substr(input.find_last_of(L"\\/") + 1);
  project.is_jar = is_jar;

  std::wstring jar = extract_vineflower();
  std::string output;
  DWORD exit_code = 1;
  project.input = input;
  std::wstring command = vineflower_command(jar, input);
  if (jar.empty() || !run_captured(command, output, exit_code)) {
    project.error = L"Could not start Java. Install Java 17 or newer and make sure it is on PATH.";
    return project;
  }

  std::vector<std::string> sources;
  for (const std::string& line : split_lines(output)) {
    if (line.size() > 10 && line.starts_with("==== ") && line.ends_with(" ====")) {
      std::string path = line.substr(5, line.size() - 10);
      std::replace(path.begin(), path.end(), '\\', '/');
      project.files.push_back({path, widen(path.substr(path.find_last_of('/') + 1))});
      sources.emplace_back();
    } else if (!sources.empty()) {
      sources.back() += line + '\n';
    }
  }
  for (size_t n = 0; n < sources.size(); ++n) {
    SourceFile& file = project.files[n];
    file.kind = highlight(sources[n], file.lines);
  }
  if (is_jar && !project.files.empty()) {
    std::string listing;
    if (run_captured(L"tar -tf \"" + input + L"\"", listing, exit_code) && exit_code == 0) {
      for (const std::string& entry : split_lines(listing)) {
        if (entry.empty() || entry.ends_with("/") || entry.ends_with(".class")) { continue; }
        project.files.push_back({entry, widen(entry.substr(entry.find_last_of('/') + 1)), {}, nullptr, false});
      }
    }
  }
  if (project.files.empty()) {
    project.error = L"Decompiling failed. Java 17 or newer is required.\n\n" + widen(output.substr(0, 600));
  }
  return project;
}

inline std::vector<TreeRow> build_tree(const Project& project, const std::set<std::string>& open_dirs) {
  auto folders_first = [&](int a, int b) {
    const std::string& x = project.files[a].path;
    const std::string& y = project.files[b].path;
    size_t i = 0;
    while (i < x.size() && i < y.size() && x[i] == y[i]) { ++i; }
    size_t from = i ? x.rfind('/', i - 1) + 1 : 0;
    bool x_dir = x.find('/', from) != std::string::npos;
    bool y_dir = y.find('/', from) != std::string::npos;
    return x_dir != y_dir ? x_dir : x < y;
  };
  std::vector<int> order(project.files.size());
  for (int i = 0; i < int(order.size()); ++i) { order[i] = i; }
  std::sort(order.begin(), order.end(), folders_first);

  std::vector<TreeRow> rows;
  std::set<std::string> added;
  for (int index : order) {
    const std::string& path = project.files[index].path;
    size_t from = 0;
    int depth = 0;
    bool visible = true;
    for (size_t slash = path.find('/'); visible && slash != std::string::npos; slash = path.find('/', from)) {
      std::string dir = path.substr(0, slash);
      if (added.insert(dir).second) { rows.push_back({dir, widen(path.substr(from, slash - from)), depth, -1}); }
      visible = open_dirs.contains(dir);
      from = slash + 1;
      ++depth;
    }
    if (visible) { rows.push_back({path, project.files[index].name, depth, index}); }
  }
  return rows;
}

inline void load_entry(const Project& project, SourceFile& file) {
  std::string data;
  DWORD exit_code = 1;
  std::wstring command = L"tar -xOf \"" + project.input + L"\" \"" + widen(file.path) + L"\"";
  bool ok = run_captured(command, data, exit_code) && exit_code == 0;
  if (!ok) { data = "Could not read this file."; }
  else if (data.find('\0') != std::string::npos) { data = "Binary file."; }
  for (std::string line : split_lines(data.substr(0, 1 << 20))) {
    for (size_t tab; (tab = line.find('\t')) != std::string::npos;) { line.replace(tab, 1, "    "); }
    file.lines.push_back({{widen(line), 0, Token::Plain}}); }
  file.loaded = true;
}

inline bool save_zip(const std::wstring& input, const std::wstring& target) {
  std::string output;
  DWORD exit_code = 1;
  std::wstring command = vineflower_command(extract_vineflower(), input) + L" \"" + target + L"\"";
  return run_captured(command, output, exit_code) && exit_code == 0 &&
         GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES;
}

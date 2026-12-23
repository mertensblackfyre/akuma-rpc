#pragma once

#include <curl/curl.h>
#include <filesystem>
#include <fmt/base.h>
#include <fmt/format.h>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <utility>

class Env {

private:
  static inline std::unordered_map<std::string, std::string> envs = {};
  static std::string home_path(const std::string &path) {
    if (path.rfind("~/", 0) == 0) {
      const char *home = std::getenv("HOME");
      if (!home) {
        return path;
      }

      std::filesystem::path full_path =
          std::filesystem::path(home) / path.substr(2);
      return full_path.string();
    }
    return path;
  }

  static std::string trim(const std::string &s) {
    const auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos)
      return "";
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
  }

public:
  static std::string get(const std::string &key) {
    auto it = envs.find(key);
    return it == envs.end() ? "" : it->second;
  }
  static void load(const std::string &path) {
    const std::string full_path = home_path(path);
    std::ifstream file(full_path);
    if (!file) {
      fmt::println("env: cannot open {}", full_path);
      return;
    }

    std::string line;
    while (std::getline(file, line)) {
      line = trim(line);
      if (line.empty() || line[0] == '#')
        continue;

      const auto pos = line.find('=');
      if (pos == std::string::npos)
        continue;

      std::string key = trim(line.substr(0, pos));
      std::string value = trim(line.substr(pos + 1));

      if (value.size() >= 2 && value.front() == value.back() &&
          (value.front() == '"' || value.front() == '\''))
        value = value.substr(1, value.size() - 2);

      envs.insert_or_assign(key, value);
    }
  }
};

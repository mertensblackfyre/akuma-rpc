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

public:
  static std::string get(const std::string &key) {
    auto it = envs.find(key);
    return it == envs.end() ? "" : it->second;
  }
  static void load(const std::string &path) {
    if (!std::filesystem::exists(path)) {
      fmt::println("env: {} does not exist", path);
      return;
    }
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
      if (line.empty() || line[0] == '#')
        continue;
      auto pos = line.find('=');
      if (pos == std::string::npos)
        continue;

      std::string key = line.substr(0, pos);
      std::string value = line.substr(pos + 1);

      std::pair<std::string, std::string> p = {key, value};
      envs.emplace(p);
    }
  }
};

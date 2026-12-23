#pragma once

#include "env.hh"
#include "parser.hh"
#include <cstdlib>
#include <curl/curl.h>
#include <fmt/base.h>
#include <fmt/format.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

class MediaResolver {
public:
  struct MediaDetails {
    std::string poster_path;
    std::string title;
    std::string media_type;
    int season = 1;
    int epsoide = 1;
  };

  MediaResolver() {
    Env::load("~/.config/mpv/scripts/.env");
    token = Env::get("TOKEN");
    curl = curl_easy_init();
  }

  ~MediaResolver() {
    if (curl)
      curl_easy_cleanup(curl);
  }

  MediaResolver(const MediaResolver &) = delete;
  MediaResolver &operator=(const MediaResolver &) = delete;

  inline std::unique_ptr<MediaDetails> resolve(const std::string &title);
  inline void eps_season_resolve(const std::string &path, MediaDetails &m);

private:
  CURL *curl = nullptr;
  std::string token;
  static inline const std::string search_url =
      "https://api.themoviedb.org/3/search/multi?query=";

  inline std::string send_request(const std::string &url);
  static inline nlohmann::json parse_response(const std::string &response);
  static inline std::string url_encode(const std::string &title);
  static inline size_t write_callback(char *data, size_t size, size_t blocks,
                                      void *output);
};

inline void MediaResolver::eps_season_resolve(const std::string &path,
                                              MediaDetails &m) {
  if (m.media_type == "movie") {
    m.epsoide = 0;
    m.season = 0;
    return;
  }

  if (m.media_type != "tv")
    return;

  std::filesystem::path p = path;
  auto [eps, season] = Parser::get_eps_season(p.filename().string());
  if (season == -1)
    season = Parser::get_eps_season(p.parent_path().filename().string()).second;

  if (eps != -1)
    m.epsoide = eps;
  if (season != -1)
    m.season = season;
}

inline std::unique_ptr<MediaResolver::MediaDetails>
MediaResolver::resolve(const std::string &title) {
  std::string name = std::filesystem::path(title).filename().string();
  std::string query = Parser::get_title(name);

  std::string url = search_url + url_encode(query);
  nlohmann::json results = parse_response(send_request(url));

  if (!results.is_array() || results.empty() || !results[0].is_object())
    return nullptr;

  const auto &first = results[0];
  auto text = [&first](const char *key) {
    auto it = first.find(key);
    return it != first.end() && it->is_string() ? it->get<std::string>()
                                                : std::string();
  };

  auto m = std::make_unique<MediaDetails>();
  m->media_type = text("media_type");
  if (m->media_type != "movie" && m->media_type != "tv") {
    fmt::println("resolve(): wrong type");
    return nullptr;
  }

  m->title = text("name").empty() ? text("title") : text("name");
  m->poster_path = text("poster_path");
  if (m->poster_path.empty())
    m->poster_path = text("backdrop_path");

  return m;
}

inline std::string MediaResolver::url_encode(const std::string &title) {
  std::string out;
  out.reserve(title.size() * 3);

  for (unsigned char c : title) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
      out += static_cast<char>(c);
    else
      fmt::format_to(std::back_inserter(out), "%{:02X}", c);
  }
  return out;
}

inline size_t MediaResolver::write_callback(char *data, size_t size,
                                            size_t blocks, void *output) {
  static_cast<std::string *>(output)->append(data, size * blocks);
  return size * blocks;
}

inline std::string MediaResolver::send_request(const std::string &url) {
  if (!curl || url.empty() || token.empty()) {
    fmt::println("send_request(): missing curl, url or token");
    return "";
  }

  std::string read_buff;
  std::string auth = fmt::format("Authorization: Bearer {}", token);
  curl_slist *headers = curl_slist_append(nullptr, "accept: application/json");
  headers = curl_slist_append(headers, auth.c_str());

  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &read_buff);
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());

  CURLcode res = curl_easy_perform(curl);
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, nullptr);
  curl_slist_free_all(headers);

  if (res != CURLE_OK) {
    fmt::println("curl error: {}", curl_easy_strerror(res));
    return "";
  }
  return read_buff;
}

inline nlohmann::json
MediaResolver::parse_response(const std::string &response) {
  auto j = nlohmann::json::parse(response, nullptr, false);

  if (j.is_discarded() || !j.is_object()) {
    fmt::println("parse_response(): response wasnt valid json");
    return nullptr;
  }
  if (!j.contains("results") || !j["results"].is_array() ||
      j["results"].empty()) {
    fmt::println("parse_response(): results are empty");
    return nullptr;
  }
  return j["results"];
}

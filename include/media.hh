#pragma once

#include "env.hh"
#include <cstdlib>
#include <curl/curl.h>
#include <fmt/base.h>
#include <fmt/format.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <regex>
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
    Env::load("../.env");
    token = Env::get("TOKEN");
    curl = curl_easy_init();
    if (curl)
      is_curl = true;
    else
      is_curl = false;
  };

  inline std::unique_ptr<MediaDetails> resolve(const std::string &title);
  inline void eps_season_resolve(const std::string &path,
                                 MediaResolver::MediaDetails &m);

private:
  bool is_curl = false;

  inline std::string send_request(const std::string &url);
  static inline nlohmann::json parse_response(const std::string &response);
  static inline std::string parse_title(const std::string &title);
  static inline std::string url_encode(const std::string &title);

  static inline size_t write_callback(char *receivedData, size_t dataSize,
                                      size_t dataBlocks, void *outputBuffer);
  inline void set_headers();
  static inline CURL *curl;
  std::string token;
  static inline const std::string search_url =
      "https://api.themoviedb.org/3/search/multi?query=";
};

inline void MediaResolver::eps_season_resolve(const std::string &path,
                                              MediaResolver::MediaDetails &m) {

  std::filesystem::path p = path;
  std::string a = p.filename();
  std::string parent_dir = p.parent_path().filename();

  if (m.media_type == "movie") {
    m.epsoide = 0;
    m.season = 0;
  }
  if (m.media_type == "tv") {
    m.epsoide = 2;
    m.season = 3;
  }

  return;
};

inline std::unique_ptr<MediaResolver::MediaDetails>
MediaResolver::resolve(const std::string &title) {
  std::string parsed_title = url_encode(parse_title(title));
  std::string url = fmt::format("{}{}", search_url, parsed_title);
  std::string res = send_request(url);
  nlohmann::json results = parse_response(res);

  std::string m_type = results[0].value("media_type", "");
  if (m_type != "movie" && m_type != "tv") {
    fmt::println("resolve(): wrong type");
    return nullptr;
  }
  std::unique_ptr<MediaDetails> m = std::make_unique<MediaDetails>();
  std::string t =
      "" ? results[0].value("name", "") : results[0].value("original_name", "");

  m->title = t;
  m->poster_path = results[0].value("poster_path", "");
  m->media_type = m_type;
  return m;
};

std::string MediaResolver::url_encode(const std::string &title) {

  std::string out;
  out.reserve(title.size() * 3);

  for (unsigned char c : title) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      fmt::format_to(std::back_inserter(out), "%{:02X}", c);
    }
  }
  return out;
}

std::string MediaResolver::parse_title(const std::string &title) {
  const auto icase = std::regex::icase;
  std::string name = title;
  static const std::regex junk(R"(\[[^\]]*\]|\([^\)]*\)|\.(?:mkv|mp4|avi)$)",
                               icase);
  static const std::regex seps(R"([._]+)");
  static const std::regex info(
      R"(^\s*(.*?))"
      R"((?:(?:^|[\s-]+)(?:S|Season\s*)(\d+))?)"
      R"((?:(?:\s*E|[\s-]+(?:Episode|Ep|E)\s*|\s+-\s+)(\d+)(?:v\d+)?(?:\s+-\s+.*)?)?)"
      R"((?:\s+(?:480p|720p|1080p|2160p).*)?\s*$)",
      icase);

  name = std::regex_replace(name, junk, "");
  name = std::regex_replace(name, seps, " ");

  static const std::regex year(R"(^(.*\S)\s+(?:19|20)\d{2}(?:\s.*)?$)");
  name = std::regex_replace(name, year, "$1");

  std::smatch m;
  if (std::regex_match(name, m, info))
    return m[1].str();
  return name;
}

inline size_t MediaResolver::write_callback(char *receivedData, size_t dataSize,
                                            size_t dataBlocks,
                                            void *outputBuffer) {
  std::string *strBuffer = static_cast<std::string *>(outputBuffer);
  strBuffer->append(receivedData, dataSize * dataBlocks);
  return dataSize * dataBlocks;
}

inline void MediaResolver::set_headers() {

  struct curl_slist *headers = NULL;
  headers = curl_slist_append(headers, "accept: application/json");
  if (token.empty()) {
    fmt::println("token is empty");
    return;
  }
  std::string str(token);
  std::string s = fmt::format("Authorization: Bearer {}", str);
  headers = curl_slist_append(headers, s.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
}

std::string MediaResolver::send_request(const std::string &url) {

  if (url.empty()) {
    fmt::println("send_request(): url is empty ");
    return "";
  }

  std::string read_buff;
  if (!is_curl) {
    fmt::println("curl error: CURL is not initialized");
    return "";
  }

  curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "GET");
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &read_buff);
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());

  set_headers();

  CURLcode res = curl_easy_perform(curl);
  curl_easy_cleanup(curl);
  if (res != CURLE_OK)
    fmt::println("curl error: {}", curl_easy_strerror(res));

  curl_easy_cleanup(curl);

  return read_buff;
};

nlohmann::json MediaResolver::parse_response(const std::string &response) {
  nlohmann::json j = nlohmann::json::parse(response, nullptr, false);

  if (j.is_discarded()) {
    fmt::println("parse_response(): response wasnt valid json");
    return nullptr;
  }
  if (!j.contains("results") || !j["results"].is_array() ||
      j["results"].empty()) {
    fmt::println("parse_response(): results are empty");
    return nullptr;
  }
  return j["results"];
};

#pragma once

#include <algorithm>
#include <cctype>
#include <curl/curl.h>
#include <filesystem>
#include <mutex>
#include <nlohmann/json.hpp>
#include <regex>
#include <string>
#include <unordered_map>
#include <vector>

struct ParsedMedia {
  std::string title;
  int season = 1;
  int episode = 0;
};

struct AnimeMetadata {
  std::string matched_title;
  std::string cover_url;
  int episodes = 0;
};

class AnimeResolver {
public:
  AnimeResolver() { curl_global_init(CURL_GLOBAL_DEFAULT); }

  ~AnimeResolver() { curl_global_cleanup(); }

  AnimeResolver(const AnimeResolver &) = delete;
  AnimeResolver &operator=(const AnimeResolver &) = delete;

  static ParsedMedia parse_filename(const std::string &filename) {
    ParsedMedia out;
    std::string stem = std::filesystem::path(filename).stem().string();

    std::smatch se_match;
    if (std::regex_search(stem, se_match,
                          std::regex(R"([Ss](\d+)[Ee](\d+))"))) {
      out.season = std::stoi(se_match[1].str());
      out.episode = std::stoi(se_match[2].str());
      stem = se_match.prefix().str() + " " + se_match.suffix().str();
    } else {
      std::smatch ep_match;
      if (std::regex_search(stem, ep_match,
                            std::regex(R"(\s+-\s+(\d+)(?:\s|$))"))) {
        out.episode = std::stoi(ep_match[1].str());
        stem = ep_match.prefix().str() + " " + ep_match.suffix().str();
      }
    }

    std::regex token_re(R"(\[[^\]]*\]|\([^\)]*\)|[^\[\]\(\)]+)");
    auto begin = std::sregex_iterator(stem.begin(), stem.end(), token_re);
    auto end = std::sregex_iterator();

    bool seen_title = false;
    std::string title_acc;

    for (auto it = begin; it != end; ++it) {
      std::string raw = it->str();
      bool bracketed =
          (!raw.empty() && (raw.front() == '[' || raw.front() == '('));
      std::string inner = bracketed ? raw.substr(1, raw.size() - 2) : raw;

      if (bracketed) {
        if (!seen_title || is_tag_token(inner)) {
          continue;
        }
        title_acc += " " + inner;
      } else {
        std::string cleaned =
            std::regex_replace(inner, std::regex(R"(\.)"), " ");
        cleaned = trim_copy(cleaned);
        if (cleaned.empty() || is_tag_token(cleaned)) {
          continue;
        }
        seen_title = true;
        if (!title_acc.empty()) {
          title_acc += " ";
        }
        title_acc += cleaned;
      }
    }

    out.title = trim_copy(title_acc);
    return out;
  }

  AnimeMetadata resolve(const std::string &filename) {
    ParsedMedia parsed = parse_filename(filename);
    if (parsed.title.empty()) {
      return {};
    }

    std::string key =
        to_lower_copy(parsed.title) + "#s" + std::to_string(parsed.season);

    {
      std::lock_guard<std::mutex> lock(cache_mtx_);
      auto it = cache_.find(key);
      if (it != cache_.end()) {
        return it->second;
      }
    }

    AnimeMetadata meta;
    if (parsed.season > 1) {
      meta = query_candidates(parsed.title + " Season " +
                              std::to_string(parsed.season));
    }
    if (meta.cover_url.empty()) {
      meta = query_candidates(parsed.title);
    }

    {
      std::lock_guard<std::mutex> lock(cache_mtx_);
      cache_[key] = meta;
    }

    return meta;
  }

private:
  std::mutex cache_mtx_;
  std::unordered_map<std::string, AnimeMetadata> cache_;

  static std::string to_lower_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
      return static_cast<char>(std::tolower(c));
    });
    return s;
  }

  static std::string trim_copy(std::string s) {
    const std::string ws = " \t\r\n-_.";
    auto start = s.find_first_not_of(ws);
    if (start == std::string::npos) {
      return "";
    }
    auto end = s.find_last_not_of(ws);
    return s.substr(start, end - start + 1);
  }

  static bool is_tag_token(const std::string &token) {
    std::string lower = to_lower_copy(trim_copy(token));
    if (lower.empty()) {
      return true;
    }

    if (std::regex_match(lower, std::regex(R"(^[0-9a-f]{8}$)"))) {
      return true;
    }

    static const std::vector<std::string> kKeywords = {
        "1080p", "720p",  "2160p", "4k",     "480p",  "av1",   "hevc",
        "x265",  "h265",  "x264",  "h264",   "bd",    "bluray", "blu-ray",
        "web",   "web-dl","webrip","hdrip",  "10bit", "8bit",  "hdr",
        "hdr10", "aac",   "flac",  "opus",   "ddp5.1"};

    for (const auto &kw : kKeywords) {
      if (lower.find(kw) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  static size_t write_cb(void *contents, size_t size, size_t nmemb,
                         void *userp) {
    auto *out = static_cast<std::string *>(userp);
    out->append(static_cast<const char *>(contents), size * nmemb);
    return size * nmemb;
  }

  static std::string post_graphql(const std::string &payload_json) {
    CURL *curl = curl_easy_init();
    if (!curl) {
      return "";
    }

    std::string response;
    struct curl_slist *headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, "https://graphql.anilist.co");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload_json.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                     static_cast<long>(payload_json.size()));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    return (res == CURLE_OK) ? response : "";
  }

  static AnimeMetadata query_candidates(const std::string &query_term) {
    static constexpr const char *kQuery = R"GQL(
      query ($search: String!, $perPage: Int) {
        Page(perPage: $perPage) {
          media(search: $search, type: ANIME, sort: SEARCH_MATCH) {
            id
            episodes
            format
            title {
              romaji
              english
              native
            }
            coverImage {
              extraLarge
              large
            }
          }
        }
      }
    )GQL";

    nlohmann::json body = {
        {"query", kQuery},
        {"variables", {{"search", query_term}, {"perPage", 5}}},
    };

    std::string raw = post_graphql(body.dump());
    AnimeMetadata result;
    if (raw.empty()) {
      return result;
    }

    try {
      auto json = nlohmann::json::parse(raw);
      const auto &media_list = json["data"]["Page"]["media"];
      if (!media_list.is_array() || media_list.empty()) {
        return result;
      }

      const nlohmann::json *chosen = &media_list[0];
      for (const auto &item : media_list) {
        std::string fmt = item.value("format", "");
        if (fmt == "TV" || fmt == "ONA") {
          chosen = &item;
          break;
        }
      }

      const auto &title_obj = (*chosen)["title"];
      if (title_obj.contains("english") && title_obj["english"].is_string() &&
          !title_obj["english"].get<std::string>().empty()) {
        result.matched_title = title_obj["english"].get<std::string>();
      } else if (title_obj.contains("romaji") &&
                 title_obj["romaji"].is_string()) {
        result.matched_title = title_obj["romaji"].get<std::string>();
      }

      if ((*chosen).contains("episodes") &&
          (*chosen)["episodes"].is_number_integer()) {
        result.episodes = (*chosen)["episodes"].get<int>();
      }

      const auto &cover = (*chosen)["coverImage"];
      if (cover.contains("extraLarge") && cover["extraLarge"].is_string() &&
          !cover["extraLarge"].get<std::string>().empty()) {
        result.cover_url = cover["extraLarge"].get<std::string>();
      } else if (cover.contains("large") && cover["large"].is_string()) {
        result.cover_url = cover["large"].get<std::string>();
      }
    } catch (const nlohmann::json::exception &) {
    }

    return result;
  }
};

#pragma once

#include "env.hh"
#include <cstdlib>
#include <curl/curl.h>
#include <fmt/base.h>
#include <fmt/format.h>
#include <nlohmann/json.hpp>
#include <string>

class MediaResolver {
public:
  MediaResolver() {
    curl = curl_easy_init();
    if (curl)
      is_curl = true;
    else
      is_curl = false;
  };

  void GET(const std::string &url) {
    if (!is_curl) {
      fmt::println("curl error: CURL is not initialized");
      return;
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

    fmt::println("{}", read_buff);
    curl_easy_cleanup(curl);
  }

private:
  bool is_curl = false;

  static inline size_t write_callback(char *receivedData, size_t dataSize,
                                      size_t dataBlocks, void *outputBuffer);
  static inline void set_headers();
  std::string read_buff;
  static inline CURL *curl;
  static inline const std::string token = Env::get("TOKEN");
};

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
  fmt::println("{}", str);
  std::string s = fmt::format("Authorization: Bearer {}", str);
  headers = curl_slist_append(headers, s.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
}

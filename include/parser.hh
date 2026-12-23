#pragma once

#include <regex>
#include <string>
#include <utility>

class Parser {
public:
  static std::string get_title(std::string name) {
    name = clean(name);
    std::smatch m;
    std::string title =
        std::regex_search(name, m, marker) ? m.prefix().str() : name;
    title = std::regex_replace(title, edges, "");
    return std::regex_replace(title, year, "$1");
  }

  static int get_year(std::string name) {
    static const std::regex re(R"(^.+[ ._(\[]((?:19|20)\d{2})(?=$|[ ._)\]]))");
    std::smatch m;
    return std::regex_search(name, m, re) ? std::stoi(m[1].str()) : 0;
  }

  static std::pair<int, int> get_eps_season(std::string name) {
    name = clean(name);
    int eps = -1, season = -1;
    std::smatch m;
    if (std::regex_search(name, m, marker)) {
      if (m[1].matched)
        season = std::stoi(m[1].str());
      if (m[2].matched)
        eps = std::stoi(m[2].str());
      if (m[3].matched)
        eps = std::stoi(m[3].str());
    }
    return {eps, season};
  }

private:
  static std::string clean(std::string name) {
    static const std::regex paren_year(R"([\(\[]((?:19|20)\d{2})[\)\]])");
    name = std::regex_replace(name, paren_year, " $1 ");
    name = std::regex_replace(name, junk, "");
    return std::regex_replace(name, seps, " ");
  }

  inline static const std::regex junk{
      R"(\[[^\]]*\]|\([^\)]*\)|\.(?:mkv|mp4|avi)$)", std::regex::icase};
  inline static const std::regex seps{R"([._]+)"};
  inline static const std::regex year{R"(^(.*\S)\s+(?:19|20)\d{2}(?:\s.*)?$)"};
  inline static const std::regex edges{R"(^\s+|[\s-]+$)"};
  inline static const std::regex marker{
      R"((?:^|[\s-]+))"
      R"((?:(?:S|Season\s*)(\d{1,2})(?:(?:\s*E|\s+(?:-\s+|Episode\s*|Ep\s*))(\d{1,4}))?)"
      R"(|(?:-\s+|(?:Episode|Ep|E)\s*)(\d{1,4}))"
      R"(|480p|720p|1080p|2160p|WEB-?DL|WEBRip|BluRay|HDTV))"
      R"((?:v\d+)?(?=\s|-|$))",
      std::regex::icase};
};

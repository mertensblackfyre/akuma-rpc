#pragma once

#include "details.hh"
#include <cctype>
#include <cstdlib>
#include <fmt/base.h>
#include <optional>
#include <string>
#include <vector>

class Rate {

public:
  struct Score {
    MediaDetails m;
    int score;
  };

  static std::optional<MediaDetails> check(const std::vector<MediaDetails> &all,
                                           const MediaDetails &source) {
    std::optional<Score> best;
    const std::string wanted = normalize(source.title);
    const std::string wanted_alt = normalize(source.alt_title);

    for (const auto &item : all) {
      // 1. Type
      if (item.media_type != "movie" && item.media_type != "tv")
        continue;
      if (source.media_type == "tv" && item.media_type != "tv")
        continue;

      int score = 0;
      if (source.media_type != "tv" && item.media_type == "movie")
        score += 10;

      if (source.year && item.year) {
        int diff = std::abs(source.year - item.year);
        if (diff == 0)
          score += 50;
        else if (diff == 1)
          score += 25;
      }

      const std::string a = normalize(item.title);
      const std::string b = normalize(item.original_title);
      auto match = [&a, &b](const std::string &w) {
        if (w.empty())
          return 0;
        if (a == w || b == w)
          return 100;
        if (a.find(w) != std::string::npos || b.find(w) != std::string::npos)
          return 40;
        return 0;
      };
      score += std::max(match(wanted), match(wanted_alt));
      fmt::println(stderr, "want='{}' ({}) got='{}' ({}) {} score={}",
                   source.title, source.year, item.title, item.year,
                   item.media_type, score);
      if (!best || score > best->score)
        best = Score{item, score};
    }

    if (!best)
      return std::nullopt;
    return best->m;
  }

private:
  static std::string normalize(const std::string &s) {
    std::string out;
    for (unsigned char c : s) {
      if (c >= 128)
        out += static_cast<char>(c);
      else if (std::isalnum(c))
        out += static_cast<char>(std::tolower(c));
    }
    return out;
  }
};

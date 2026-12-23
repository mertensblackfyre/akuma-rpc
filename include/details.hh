#pragma once

#include <string>

struct MediaDetails {
  std::string poster_path;
  std::string title;
  std::string original_title;
  std::string media_type;
  std::string alt_title;
  int year = 0;
  int season = 1;
  int epsoide = 1;
};

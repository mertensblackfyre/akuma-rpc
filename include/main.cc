#include <cstdlib>
#include <filesystem>
#include <fmt/base.h>
#include <fmt/core.h>
#include <fmt/format.h>
#include <memory>

#include "media.hh"

int main() {
  std::string path1 =
      "/mnt/extra_storage/animes/Love is war/[Anime Time] Kaguya Sama - Love "
      "Is War/[Anime Time] Kaguya Sama - Love Is War - 01.mkv";

  MediaResolver http;

  std::unique_ptr<MediaResolver::MediaDetails> m = http.resolve("Love is war");
  http.eps_season_resolve(path1, *m);

  return EXIT_SUCCESS;
}

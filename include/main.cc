#include <cstdlib>
#include <fmt/base.h>
#include <fmt/core.h>
#include <fmt/format.h>

#include "media.hh"

int main() {

  MediaResolver http;

  std::string res =
      http.send_request("Fate.Night:UBW", MediaResolver::MediaType::MOVIE);

  auto j = http.parse_response(res);

  if (j == nullptr) {
    std::string res =
        http.send_request("Fate.Night:UBW", MediaResolver::MediaType::TV);

    auto j = http.parse_response(res);
  }
  return EXIT_SUCCESS;
}

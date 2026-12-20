#include <cstdlib>
#include <fmt/base.h>
#include <fmt/core.h>

#include "env.hh"
#include "media.hh"

int main() {

  Env::load(".env");
  MediaResolver req;

  req.GET("https://api.themoviedb.org/3/authentication");

  return EXIT_SUCCESS;
}

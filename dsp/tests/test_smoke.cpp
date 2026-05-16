#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

TEST_CASE("smoke: doctest is wired up") {
  CHECK(2 + 2 == 4);
}

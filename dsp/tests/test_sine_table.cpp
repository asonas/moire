#include <doctest/doctest.h>
#include <moire/sine_table.hpp>

#include <cmath>

TEST_CASE("generate_sine_table: returns N samples of one sine cycle, amplitude 1.0") {
  auto table = moire::generate_sine_table(2048);
  REQUIRE(table.size() == 2048);

  // 先頭は sin(0) = 0
  CHECK(table[0] == doctest::Approx(0.0).epsilon(1e-6));
  // 1/4 地点で sin(pi/2) = 1
  CHECK(table[512] == doctest::Approx(1.0).epsilon(1e-3));
  // 1/2 地点で sin(pi) = 0
  CHECK(table[1024] == doctest::Approx(0.0).epsilon(1e-3));
  // 3/4 地点で sin(3pi/2) = -1
  CHECK(table[1536] == doctest::Approx(-1.0).epsilon(1e-3));
}

TEST_CASE("generate_sine_table: DC-free (mean ~ 0)") {
  auto table = moire::generate_sine_table(2048);
  double sum = 0.0;
  for (float v : table) sum += v;
  const double mean = sum / table.size();
  CHECK(std::abs(mean) < 1e-6);
}

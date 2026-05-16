#include <doctest/doctest.h>
#include <moire/wav_io.hpp>

#include <cstdio>
#include <filesystem>
#include <vector>

TEST_CASE("write_wav_pcm16: produces a file with RIFF header") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_write.wav";
  std::vector<float> samples(48, 0.0f);  // 1ms of silence at 48kHz

  const bool ok = moire::write_wav_pcm16(path.string(), samples, 48000, 1);
  CHECK(ok);
  CHECK(std::filesystem::exists(path));
  CHECK(std::filesystem::file_size(path) == 44 + samples.size() * 2);

  std::filesystem::remove(path);
}

#include <doctest/doctest.h>
#include <moire/wav_io.hpp>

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

TEST_CASE("wav_io: write then read recovers samples within int16 quantization") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_roundtrip.wav";
  std::vector<float> in;
  in.reserve(480);
  for (int i = 0; i < 480; ++i) {
    in.push_back(static_cast<float>(i) / 480.0f - 0.5f);  // -0.5 .. ~0.5
  }

  REQUIRE(moire::write_wav_pcm16(path.string(), in, 48000, 1));
  const auto data = moire::read_wav_pcm16(path.string());

  CHECK(data.sample_rate == 48000);
  CHECK(data.channels == 1);
  REQUIRE(data.samples.size() == in.size());

  // int16 量子化 + writer (*32767) / reader (/32768) の非対称性で
  // 誤差は最大 1/32767 ≈ 3.05e-5。許容幅 1e-4 で十分。
  for (std::size_t i = 0; i < in.size(); ++i) {
    CHECK(data.samples[i] == doctest::Approx(in[i]).epsilon(1e-4));
  }

  std::filesystem::remove(path);
}

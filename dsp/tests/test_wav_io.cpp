#include <doctest/doctest.h>
#include <moire/wav_io.hpp>

#include <cstring>
#include <filesystem>
#include <fstream>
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

TEST_CASE("read_wav_pcm16: skips a LIST chunk between fmt and data") {
  // 手書きで RIFF を組み立てる: RIFF/WAVE/fmt /LIST/data
  const auto path = std::filesystem::temp_directory_path() / "moire_test_list_chunk.wav";
  std::ofstream f(path, std::ios::binary);
  REQUIRE(f);

  auto put_u32 = [&](std::uint32_t v) {
    char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF),
                 char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
    f.write(b, 4);
  };
  auto put_u16 = [&](std::uint16_t v) {
    char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)};
    f.write(b, 2);
  };

  const std::uint32_t list_payload = 8;
  const std::uint32_t data_bytes = 4;  // 2 samples * 2 bytes
  const std::uint32_t riff_size = 4 + (8 + 16) + (8 + list_payload) + (8 + data_bytes);

  f.write("RIFF", 4); put_u32(riff_size); f.write("WAVE", 4);

  f.write("fmt ", 4); put_u32(16);
  put_u16(1);       // PCM
  put_u16(1);       // channels
  put_u32(48000);   // sample rate
  put_u32(96000);   // byte rate
  put_u16(2);       // block align
  put_u16(16);      // bits

  f.write("LIST", 4); put_u32(list_payload);
  f.write("INFOXXXX", 8);  // 8 bytes filler

  f.write("data", 4); put_u32(data_bytes);
  put_u16(0x0000); put_u16(0x4000);  // 0.0 と ~0.5
  f.close();

  const auto wav = moire::read_wav_pcm16(path.string());
  CHECK(wav.sample_rate == 48000);
  CHECK(wav.channels == 1);
  REQUIRE(wav.samples.size() == 2);
  CHECK(wav.samples[0] == doctest::Approx(0.0f).epsilon(1e-4));
  CHECK(wav.samples[1] == doctest::Approx(0.5f).epsilon(1e-3));

  std::filesystem::remove(path);
}

TEST_CASE("read_wavetable: parses IEEE float32 PCM with clm chunk") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_wt_float.wav";
  std::ofstream f(path, std::ios::binary);
  REQUIRE(f);

  auto put_u32 = [&](std::uint32_t v) {
    char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF),
                 char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
    f.write(b, 4);
  };
  auto put_u16 = [&](std::uint16_t v) {
    char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)};
    f.write(b, 2);
  };
  auto put_f32 = [&](float v) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, 4);
    put_u32(bits);
  };

  const char clm_body[] = "<!>2048 10";  // clm payload: 10 bytes, parses to frame_size=2048
  const std::uint32_t clm_size = 10;
  const std::uint32_t data_bytes = 4 * 4;  // 4 float samples
  const std::uint32_t riff_size =
      4 + (8 + 16) + (8 + clm_size) + (8 + data_bytes);

  f.write("RIFF", 4); put_u32(riff_size); f.write("WAVE", 4);

  f.write("fmt ", 4); put_u32(16);
  put_u16(3);       // IEEE float
  put_u16(1);       // channels
  put_u32(48000);
  put_u32(48000 * 4);
  put_u16(4);       // block align
  put_u16(32);      // bits

  f.write("clm ", 4); put_u32(clm_size);
  f.write(clm_body, clm_size);

  f.write("data", 4); put_u32(data_bytes);
  put_f32(0.0f); put_f32(1.0f); put_f32(-1.0f); put_f32(0.25f);
  f.close();

  const auto wt = moire::read_wavetable(path.string());
  CHECK(wt.sample_rate == 48000);
  CHECK(wt.channels == 1);
  CHECK(wt.frame_size_hint == 2048);
  REQUIRE(wt.samples.size() == 4);
  CHECK(wt.samples[0] == doctest::Approx(0.0f));
  CHECK(wt.samples[1] == doctest::Approx(1.0f));
  CHECK(wt.samples[2] == doctest::Approx(-1.0f));
  CHECK(wt.samples[3] == doctest::Approx(0.25f));

  std::filesystem::remove(path);
}

TEST_CASE("read_wavetable: parses 24-bit PCM") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_wt_24.wav";
  std::ofstream f(path, std::ios::binary);
  REQUIRE(f);

  auto put_u32 = [&](std::uint32_t v) {
    char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF),
                 char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
    f.write(b, 4);
  };
  auto put_u16 = [&](std::uint16_t v) {
    char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)};
    f.write(b, 2);
  };
  auto put_i24 = [&](std::int32_t v) {
    char b[3] = {char(v & 0xFF), char((v >> 8) & 0xFF), char((v >> 16) & 0xFF)};
    f.write(b, 3);
  };

  const std::uint32_t data_bytes = 3 * 2;  // 2 samples
  const std::uint32_t riff_size = 4 + (8 + 16) + (8 + data_bytes);

  f.write("RIFF", 4); put_u32(riff_size); f.write("WAVE", 4);
  f.write("fmt ", 4); put_u32(16);
  put_u16(1); put_u16(1); put_u32(48000); put_u32(48000 * 3); put_u16(3); put_u16(24);
  f.write("data", 4); put_u32(data_bytes);
  put_i24(0);
  put_i24(0x7FFFFF);  // 最大正値 → ~1.0

  f.close();

  const auto wt = moire::read_wavetable(path.string());
  REQUIRE(wt.samples.size() == 2);
  CHECK(wt.samples[0] == doctest::Approx(0.0f));
  CHECK(wt.samples[1] == doctest::Approx(1.0f).epsilon(1e-4));

  std::filesystem::remove(path);
}

TEST_CASE("read_wavetable: 24-bit PCM sign-extends negative values") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_wt_24_neg.wav";
  std::ofstream f(path, std::ios::binary);
  REQUIRE(f);

  auto put_u32 = [&](std::uint32_t v) {
    char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF),
                 char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
    f.write(b, 4);
  };
  auto put_u16 = [&](std::uint16_t v) {
    char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)};
    f.write(b, 2);
  };
  auto put_i24 = [&](std::int32_t v) {
    char b[3] = {char(v & 0xFF), char((v >> 8) & 0xFF), char((v >> 16) & 0xFF)};
    f.write(b, 3);
  };

  const std::uint32_t data_bytes = 3 * 2;
  const std::uint32_t riff_size = 4 + (8 + 16) + (8 + data_bytes);

  f.write("RIFF", 4); put_u32(riff_size); f.write("WAVE", 4);
  f.write("fmt ", 4); put_u32(16);
  put_u16(1); put_u16(1); put_u32(48000); put_u32(48000 * 3); put_u16(3); put_u16(24);
  f.write("data", 4); put_u32(data_bytes);
  put_i24(static_cast<std::int32_t>(0x800000));  // -2^23 → -1.0
  put_i24(static_cast<std::int32_t>(0xFFFFFF));  // -1 → ~ -1.19e-7
  f.close();

  const auto wt = moire::read_wavetable(path.string());
  REQUIRE(wt.samples.size() == 2);
  CHECK(wt.samples[0] == doctest::Approx(-1.0f));
  CHECK(wt.samples[1] == doctest::Approx(0.0f).epsilon(1e-6));

  std::filesystem::remove(path);
}

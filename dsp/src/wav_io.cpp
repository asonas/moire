#include "moire/wav_io.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>

namespace moire {

namespace {

void write_le_u32(std::array<std::uint8_t, 4>& out, std::uint32_t v) {
  out[0] = static_cast<std::uint8_t>(v & 0xFF);
  out[1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
  out[2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
  out[3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
}

void write_le_u16(std::array<std::uint8_t, 2>& out, std::uint16_t v) {
  out[0] = static_cast<std::uint8_t>(v & 0xFF);
  out[1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
}

std::uint32_t read_le_u32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint16_t read_le_u16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8);
}

}  // namespace

bool write_wav_pcm16(std::string_view path,
                     std::span<const float> samples,
                     std::uint32_t sample_rate,
                     std::uint16_t channels) noexcept {
  if (channels == 0 || sample_rate == 0) return false;

  std::ofstream f(std::string(path), std::ios::binary);
  if (!f) return false;

  const std::uint16_t bits_per_sample = 16;
  const std::uint16_t block_align = channels * bits_per_sample / 8;
  const std::uint32_t byte_rate = sample_rate * block_align;
  const std::uint32_t data_bytes =
      static_cast<std::uint32_t>(samples.size()) * sizeof(std::int16_t);
  const std::uint32_t riff_size = 36 + data_bytes;

  std::array<std::uint8_t, 4> buf4{};
  std::array<std::uint8_t, 2> buf2{};

  f.write("RIFF", 4);
  write_le_u32(buf4, riff_size);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);
  f.write("WAVE", 4);

  f.write("fmt ", 4);
  write_le_u32(buf4, 16);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);
  write_le_u16(buf2, 1);  // PCM
  f.write(reinterpret_cast<char*>(buf2.data()), 2);
  write_le_u16(buf2, channels);
  f.write(reinterpret_cast<char*>(buf2.data()), 2);
  write_le_u32(buf4, sample_rate);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);
  write_le_u32(buf4, byte_rate);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);
  write_le_u16(buf2, block_align);
  f.write(reinterpret_cast<char*>(buf2.data()), 2);
  write_le_u16(buf2, bits_per_sample);
  f.write(reinterpret_cast<char*>(buf2.data()), 2);

  f.write("data", 4);
  write_le_u32(buf4, data_bytes);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);

  for (float s : samples) {
    float clipped = std::clamp(s, -1.0f, 1.0f);
    auto i = static_cast<std::int16_t>(std::lround(clipped * 32767.0f));
    write_le_u16(buf2, static_cast<std::uint16_t>(i));
    f.write(reinterpret_cast<char*>(buf2.data()), 2);
  }

  return static_cast<bool>(f);
}

WavData read_wav_pcm16(std::string_view path) {
  WavData out;
  std::ifstream f(std::string(path), std::ios::binary);
  if (!f) return out;

  std::array<std::uint8_t, 12> riff{};
  f.read(reinterpret_cast<char*>(riff.data()), riff.size());
  if (!f) return out;
  if (std::memcmp(riff.data() + 0, "RIFF", 4) != 0) return out;
  if (std::memcmp(riff.data() + 8, "WAVE", 4) != 0) return out;

  bool fmt_seen = false;
  std::uint16_t bits = 0;
  std::uint16_t fmt_code = 0;
  while (f) {
    std::array<std::uint8_t, 8> hdr{};
    f.read(reinterpret_cast<char*>(hdr.data()), hdr.size());
    if (!f) return out;
    const std::uint32_t size = read_le_u32(hdr.data() + 4);

    if (std::memcmp(hdr.data(), "fmt ", 4) == 0) {
      std::vector<std::uint8_t> body(size);
      f.read(reinterpret_cast<char*>(body.data()), size);
      if (!f || size < 16) return out;
      fmt_code = read_le_u16(body.data() + 0);
      out.channels = read_le_u16(body.data() + 2);
      out.sample_rate = read_le_u32(body.data() + 4);
      bits = read_le_u16(body.data() + 14);
      fmt_seen = true;
      if (size % 2 == 1) f.ignore(1);  // pad byte
      continue;
    }

    if (std::memcmp(hdr.data(), "data", 4) == 0) {
      if (!fmt_seen) return out;
      if (fmt_code != 1) return out;
      if (bits != 16) return out;
      const std::size_t n = size / sizeof(std::int16_t);
      out.samples.resize(n);
      for (std::size_t i = 0; i < n; ++i) {
        std::array<std::uint8_t, 2> b{};
        f.read(reinterpret_cast<char*>(b.data()), 2);
        auto raw = static_cast<std::int16_t>(read_le_u16(b.data()));
        out.samples[i] = static_cast<float>(raw) / 32768.0f;
      }
      return out;
    }

    f.ignore(size);
    if (size % 2 == 1) f.ignore(1);  // pad byte
  }
  out.samples.clear();
  return out;
}

}  // namespace moire

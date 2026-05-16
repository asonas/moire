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

  std::array<std::uint8_t, 44> header{};
  f.read(reinterpret_cast<char*>(header.data()), header.size());
  if (!f) return out;

  if (std::memcmp(header.data() + 0, "RIFF", 4) != 0) return out;
  if (std::memcmp(header.data() + 8, "WAVE", 4) != 0) return out;
  if (std::memcmp(header.data() + 12, "fmt ", 4) != 0) return out;

  const std::uint16_t fmt_code = read_le_u16(header.data() + 20);
  if (fmt_code != 1) return out;  // PCM only

  out.channels = read_le_u16(header.data() + 22);
  out.sample_rate = read_le_u32(header.data() + 24);
  const std::uint16_t bits = read_le_u16(header.data() + 34);
  if (bits != 16) return out;

  // TODO(M4): The current implementation assumes the `data` chunk starts at
  // byte 36, directly after the canonical 16-byte `fmt ` chunk. Real-world
  // wavetable WAVs (Serum, Vital, Bitwig) often interleave `clm `, `LIST`,
  // or `JUNK` chunks between `fmt ` and `data`. When we add wavetable file
  // loading in M4, switch to a chunk-aware scanner that reads the `fmt `
  // chunk size from offset 16 and then linearly searches for `data`.
  if (std::memcmp(header.data() + 36, "data", 4) != 0) return out;
  const std::uint32_t data_bytes = read_le_u32(header.data() + 40);

  const std::size_t n = data_bytes / sizeof(std::int16_t);
  out.samples.resize(n);
  for (std::size_t i = 0; i < n; ++i) {
    std::array<std::uint8_t, 2> b{};
    f.read(reinterpret_cast<char*>(b.data()), 2);
    auto raw = static_cast<std::int16_t>(read_le_u16(b.data()));
    out.samples[i] = static_cast<float>(raw) / 32768.0f;
  }
  return out;
}

}  // namespace moire

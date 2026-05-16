#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace moire {

// 16-bit PCM WAV ファイルを書き出す。
// samples は [-1.0, 1.0] にクリップ後 int16 にスケールする。
// 戻り値: 書き込み成功で true。
bool write_wav_pcm16(std::string_view path,
                     std::span<const float> samples,
                     std::uint32_t sample_rate,
                     std::uint16_t channels) noexcept;

struct WavData {
  std::vector<float> samples;
  std::uint32_t sample_rate = 0;
  std::uint16_t channels = 0;
};

// 16-bit PCM WAV を読み込む。失敗時は samples.empty() == true。
WavData read_wav_pcm16(std::string_view path);

}  // namespace moire

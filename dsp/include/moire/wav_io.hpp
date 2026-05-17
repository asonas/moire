#pragma once

#include <cstdint>
#include <span>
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

struct WavetableData {
  std::vector<float> samples;        // interleaved if channels > 1
  std::uint32_t sample_rate = 0;
  std::uint16_t channels = 0;
  // clm チャンクから読んだ frame size。clm 不在なら 0 (呼び出し側が hint で決める)。
  std::size_t frame_size_hint = 0;
};

// chunk-aware reader。PCM 16/24/32-bit と IEEE float32 (fmt code 3) を float に正規化して返す。
// clm チャンクが存在すれば frame_size_hint に書き込む。失敗時は samples.empty()。
WavetableData read_wavetable(std::string_view path);

}  // namespace moire

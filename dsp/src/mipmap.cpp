#include "moire/mipmap.hpp"

#include <cstddef>
#include <vector>

#include "moire/fft.hpp"
#include "moire/oscillator.hpp"

namespace moire {

void build_band_limited_frame(std::span<const float> input, FrameMipmap& out) noexcept {
  constexpr std::size_t N = WavetableOscillator::kFrameSize;

  // 不正入力: 全レベルを 0 で埋めて終了。
  if (input.size() < N) {
    for (auto& level : out.levels) {
      level.fill(0.0f);
    }
    return;
  }

  // 元波形を一度 FFT して周波数領域に持つ。
  std::vector<float> base_re(N);
  std::vector<float> base_im(N, 0.0f);
  for (std::size_t n = 0; n < N; ++n) {
    base_re[n] = input[n];
  }
  fft(base_re, base_im, false);

  std::vector<float> work_re(N);
  std::vector<float> work_im(N);

  for (std::size_t L = 0; L < kNumMipLevels; ++L) {
    // L=0 → 1024, L=8 → 4
    const std::size_t max_harmonic = (N / 2) >> L;

    // スペクトルを作業バッファにコピー。
    for (std::size_t k = 0; k < N; ++k) {
      work_re[k] = base_re[k];
      work_im[k] = base_im[k];
    }

    // bin 0 (DC) と 1..max_harmonic, およびそのミラー N-1..N-max_harmonic は残す。
    // bin N/2 (Nyquist) は自己ミラーなので二度ゼロ化しないよう注意。
    // max_harmonic+1 .. N/2 を 0 にし、対応するミラー N-k も 0 にする。
    // (k == N/2 のときは N-k == N/2 で同じ bin なので 1 回だけゼロにする)
    for (std::size_t k = max_harmonic + 1; k <= N / 2; ++k) {
      work_re[k] = 0.0f;
      work_im[k] = 0.0f;
      const std::size_t mirror = N - k;
      if (mirror != k) {
        work_re[mirror] = 0.0f;
        work_im[mirror] = 0.0f;
      }
    }

    // 逆 FFT。実部のみ出力。
    fft(work_re, work_im, true);
    for (std::size_t n = 0; n < N; ++n) {
      out.levels[L][n] = work_re[n];
    }
  }
}

}  // namespace moire

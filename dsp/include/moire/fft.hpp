#pragma once

#include <span>

namespace moire {

// In-place complex radix-2 FFT.
// re/im は同サイズ、サイズ N は 2 のべき (>=2)。
// inverse=true は逆変換 + 1/N スケーリングを行う。
// サイズが 2 のべきでない場合は何もせず早期 return する。
void fft(std::span<float> re, std::span<float> im, bool inverse) noexcept;

}  // namespace moire

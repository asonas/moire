#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>
#include <moire/wav_io.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

void print_usage() {
  std::fprintf(stderr,
               "Usage: moire_render <output.wav> [freq_hz=440] [duration_s=1.0]\n");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    print_usage();
    return 1;
  }
  const std::string out_path = argv[1];
  const double freq = (argc >= 3) ? std::strtod(argv[2], nullptr) : 440.0;
  const double dur = (argc >= 4) ? std::strtod(argv[3], nullptr) : 1.0;
  constexpr std::uint32_t sample_rate = 48000;

  moire::WavetableOscillator osc;
  auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
  osc.loadWavetable(table, 1);
  osc.setSampleRate(static_cast<double>(sample_rate));
  osc.setFrequency(freq);

  const std::size_t n = static_cast<std::size_t>(dur * sample_rate);
  std::vector<float> samples(n);
  for (std::size_t i = 0; i < n; ++i) {
    samples[i] = 0.5f * osc.processSample();  // ヘッドルーム -6dB
  }

  if (!moire::write_wav_pcm16(out_path, samples, sample_rate, 1)) {
    std::fprintf(stderr, "failed to write %s\n", out_path.c_str());
    return 2;
  }
  std::printf("wrote %zu samples @ %u Hz (%.3fs, %.1f Hz) -> %s\n",
              n, sample_rate, dur, freq, out_path.c_str());
  return 0;
}

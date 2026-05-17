#import "MoireDSPKernel.h"

#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>
#include <moire/wav_io.hpp>

#include <atomic>
#include <memory>
#include <vector>

@implementation MoireDSPKernel {
    std::unique_ptr<moire::WavetableOscillator> _osc;
    double _sampleRate;
    std::atomic<float> _gain;
}

- (instancetype)initWithSampleRate:(double)sampleRate {
    self = [super init];
    if (self) {
        _sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
        _osc = std::make_unique<moire::WavetableOscillator>();
        const auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
        _osc->loadWavetable(table, 1);
        _osc->setSampleRate(_sampleRate);
        _osc->setFrequency(440.0);
        _gain.store(0.0f, std::memory_order_relaxed);
    }
    return self;
}

- (void)setFrequency:(double)hz {
    _osc->setFrequency(hz);
}

- (void)resetPhase {
    _osc->resetPhase();
}

- (void)setGain:(float)gain {
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    _gain.store(gain, std::memory_order_relaxed);
}

- (BOOL)loadWavetableFromFile:(NSString *)path {
    const moire::WavetableData wt =
        moire::read_wavetable(std::string_view([path fileSystemRepresentation]));
    if (wt.samples.empty() || wt.channels == 0) return NO;

    // mono に畳む (channels > 1 の場合は L+R を平均)。
    std::vector<float> mono;
    if (wt.channels == 1) {
        mono = wt.samples;
    } else {
        const std::size_t frames = wt.samples.size() / wt.channels;
        mono.resize(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            float sum = 0.0f;
            for (std::uint16_t c = 0; c < wt.channels; ++c) {
                sum += wt.samples[i * wt.channels + c];
            }
            mono[i] = sum / static_cast<float>(wt.channels);
        }
    }

    // frame size: clm hint があればそれ、無ければ 2048 を試す。
    std::size_t frame_size = wt.frame_size_hint > 0 ? wt.frame_size_hint
                                                    : moire::WavetableOscillator::kFrameSize;
    if (frame_size == 0 || mono.size() % frame_size != 0) return NO;
    if (frame_size != moire::WavetableOscillator::kFrameSize) return NO;
    const std::size_t num_frames = mono.size() / frame_size;
    if (num_frames == 0 || num_frames > moire::WavetableOscillator::kMaxFrames) return NO;

    _osc->loadWavetable(mono, num_frames);
    _osc->setFramePosition(0.0);
    return YES;
}

- (void)setFramePosition:(double)position {
    _osc->setFramePosition(position);
}

- (NSUInteger)numFrames {
    return static_cast<NSUInteger>(_osc->numFrames());
}

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer {
    const float gain = _gain.load(std::memory_order_relaxed);
    for (uint32_t i = 0; i < frameCount; ++i) {
        buffer[i] = _osc->processSample() * gain;
    }
}

@end

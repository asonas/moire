#import "MoireDSPKernel.h"

#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>

#include <memory>
#include <vector>

@implementation MoireDSPKernel {
    std::unique_ptr<moire::WavetableOscillator> _osc;
    double _sampleRate;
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
    }
    return self;
}

- (void)setFrequency:(double)hz {
    _osc->setFrequency(hz);
}

- (void)resetPhase {
    _osc->resetPhase();
}

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer {
    for (uint32_t i = 0; i < frameCount; ++i) {
        buffer[i] = _osc->processSample();
    }
}

@end

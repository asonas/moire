#import "MoireDSPKernel.h"

#include <moire/frame_constants.hpp>
#include <moire/sine_table.hpp>
#include <moire/scope_capture.hpp>
#include <moire/synth.hpp>
#include <moire/wav_io.hpp>

#include <atomic>
#include <memory>
#include <span>
#include <vector>

@implementation MoireDSPKernel {
    std::unique_ptr<moire::Synth> _synth;
    double _sampleRate;
    std::atomic<float> _gain;
}

- (instancetype)initWithSampleRate:(double)sampleRate {
    self = [super init];
    if (self) {
        _sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
        _synth = std::make_unique<moire::Synth>();
        _synth->setSampleRate(_sampleRate);
        const auto table = moire::generate_sine_table(moire::kFrameSize);
        _synth->loadWavetable(table, 1);
        _gain.store(1.0f, std::memory_order_relaxed);
    }
    return self;
}

- (void)setGain:(float)gain {
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    _gain.store(gain, std::memory_order_relaxed);
}

- (void)noteOn:(uint8_t)midi velocity:(uint8_t)velocity {
    _synth->noteOn(static_cast<int>(midi), static_cast<int>(velocity));
}

- (void)noteOff:(uint8_t)midi {
    _synth->noteOff(static_cast<int>(midi));
}

- (void)allNotesOff {
    _synth->allNotesOff();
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
                                                    : moire::kFrameSize;
    if (frame_size == 0 || mono.size() % frame_size != 0) return NO;
    if (frame_size != moire::kFrameSize) return NO;
    const std::size_t num_frames = mono.size() / frame_size;
    if (num_frames == 0 || num_frames > moire::kMaxFrames) return NO;

    _synth->loadWavetable(mono, num_frames);
    return YES;
}

- (void)setOsc1FramePosition:(double)position { _synth->setOsc1FramePosition(position); }
- (void)setOsc2FramePosition:(double)position { _synth->setOsc2FramePosition(position); }
- (void)setOsc1Detune:(double)semitones { _synth->setOsc1Detune(semitones); }
- (void)setOsc2Detune:(double)semitones { _synth->setOsc2Detune(semitones); }
- (void)setOsc1Level:(double)level { _synth->setOsc1Level(level); }
- (void)setOsc2Level:(double)level { _synth->setOsc2Level(level); }
- (void)setOsc2Enabled:(BOOL)enabled { _synth->setOsc2Enabled(enabled); }
- (void)setOsc1Warp:(double)warp { _synth->setOsc1Warp(warp); }
- (void)setOsc2Warp:(double)warp { _synth->setOsc2Warp(warp); }
- (void)setOsc1Sync:(double)sync { _synth->setOsc1Sync(sync); }
- (void)setOsc2Sync:(double)sync { _synth->setOsc2Sync(sync); }
- (void)setOsc3Enabled:(BOOL)enabled { _synth->setOsc3Enabled(enabled); }
- (void)setOsc3Detune:(double)semitones { _synth->setOsc3Detune(semitones); }
- (void)setOsc3Level:(double)level { _synth->setOsc3Level(level); }
- (void)setOsc3Warp:(double)warp { _synth->setOsc3Warp(warp); }
- (void)setOsc3Sync:(double)sync { _synth->setOsc3Sync(sync); }
- (void)setOsc3FramePosition:(double)position { _synth->setOsc3FramePosition(position); }
- (void)setNoiseLevel:(double)level { _synth->setNoiseLevel(level); }
- (void)setSubLevel:(double)level { _synth->setSubLevel(level); }
- (void)setSubWaveform:(int)waveform { _synth->setSubWaveform(waveform); }
- (void)setFmAmount:(double)amount { _synth->setFmAmount(amount); }

- (NSUInteger)numFrames {
    return static_cast<NSUInteger>(_synth->numFrames());
}

- (void)renderFrames:(uint32_t)frameCount
            intoLeft:(float *)leftBuffer
               right:(float *)rightBuffer {
    _synth->renderFrames(frameCount, leftBuffer, rightBuffer);
    const float gain = _gain.load(std::memory_order_relaxed);
    if (gain != 1.0f) {
        for (uint32_t i = 0; i < frameCount; ++i) {
            leftBuffer[i] *= gain;
            rightBuffer[i] *= gain;
        }
    }
}

- (void)setAttack:(double)seconds { _synth->setAttack(seconds); }
- (void)setDecay:(double)seconds { _synth->setDecay(seconds); }
- (void)setSustain:(double)level { _synth->setSustain(level); }
- (void)setRelease:(double)seconds { _synth->setRelease(seconds); }

- (void)setUnisonCount:(int)count { _synth->setUnisonCount(count); }
- (void)setUnisonDetuneCents:(double)cents { _synth->setUnisonDetuneCents(cents); }
- (void)setUnisonSpread:(double)spread { _synth->setUnisonSpread(spread); }

- (void)setFilterCutoff:(double)hz { _synth->setFilterCutoff(hz); }
- (void)setFilterResonance:(double)q { _synth->setFilterResonance(q); }
- (void)setFilterType:(int)type { _synth->setFilterType(type); }
- (void)setFilterDrive:(double)drive { _synth->setFilterDrive(drive); }

- (void)setFilterEnvAttack:(double)seconds { _synth->setFilterEnvAttack(seconds); }
- (void)setFilterEnvDecay:(double)seconds { _synth->setFilterEnvDecay(seconds); }
- (void)setFilterEnvSustain:(double)level { _synth->setFilterEnvSustain(level); }
- (void)setFilterEnvRelease:(double)seconds { _synth->setFilterEnvRelease(seconds); }
- (void)setFilterEnvDepth:(double)depth { _synth->setFilterEnvDepth(depth); }

- (void)setLfoRate:(double)hz { _synth->setLfoRate(hz); }
- (void)setLfoWaveform:(int)waveform { _synth->setLfoWaveform(waveform); }
- (void)setLfoDepth:(double)depth { _synth->setLfoDepth(depth); }
- (void)setLfoDestination:(int)dest { _synth->setLfoDestination(dest); }
- (void)setDistortionMode:(int)mode { _synth->setDistortionMode(mode); }
- (void)setDistortionDrive:(double)drive { _synth->setDistortionDrive(drive); }
- (void)setDistortionMix:(double)mix { _synth->setDistortionMix(mix); }
- (void)setTempoBpm:(double)bpm { _synth->setTempoBpm(bpm); }
- (void)setLfoSyncEnabled:(BOOL)enabled { _synth->setLfoSyncEnabled(enabled); }
- (void)setLfoSyncDivision:(int)division { _synth->setLfoSyncDivision(division); }
- (void)setLfoPolarity:(int)polarity { _synth->setLfoPolarity(polarity); }
- (void)setLfoCurvePreset:(int)preset { _synth->setLfoCurvePreset(preset); }
- (void)setLfoCurvePoints:(const float *)xs ys:(const float *)ys count:(int)count {
  _synth->setLfoCustomCurvePoints(xs, ys, static_cast<std::size_t>(count));
}

- (void)setLfoLoopback:(BOOL)enabled start:(float)start end:(float)end {
  _synth->setLfoLoopback(enabled, start, end);
}
- (void)setLfo2Rate:(double)hz { _synth->setLfo2Rate(hz); }
- (void)setLfo2Waveform:(int)waveform { _synth->setLfo2Waveform(waveform); }
- (void)setLfo2CurvePreset:(int)preset { _synth->setLfo2CurvePreset(preset); }
- (void)setLfo2SyncEnabled:(BOOL)enabled { _synth->setLfo2SyncEnabled(enabled); }
- (void)setLfo2SyncDivision:(int)division { _synth->setLfo2SyncDivision(division); }
- (void)setModSlot:(int)index source:(int)source destination:(int)destination amount:(double)amount {
  _synth->setModSlot(index, source, destination, amount);
}
- (void)setModSlotPolarity:(int)index polarity:(int)polarity {
  _synth->setModSlotPolarity(index, polarity);
}

- (NSUInteger)copyScopeSamplesForTrace:(MoireScopeTrace)trace
                            intoBuffer:(float *)buffer
                                 count:(NSUInteger)count {
    if (buffer == nullptr || count == 0 || count > moire::ScopeCapture::kBufferSize) {
        return 0;
    }
    const auto id = static_cast<moire::ScopeTraceId>(trace);
    std::span<float> dest(buffer, static_cast<std::size_t>(count));
    if (!_synth->copyScopeSamples(id, dest)) {
        return 0;
    }
    return count;
}

@end

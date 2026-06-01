#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, MoireScopeTrace) {
    MoireScopeTraceOutL = 0,
    MoireScopeTraceOutR = 1,
    MoireScopeTraceOsc1 = 2,
    MoireScopeTraceOsc2 = 3,
};

/// moire::Synth (24 voice polyphonic with unison support) を内包する Obj-C++ ブリッジ。
/// Swift から見える API は init / noteOn / noteOff / allNotesOff / setGain /
/// loadWavetableFromFile / setOsc1FramePosition / setOsc2FramePosition / numFrames / renderFrames:intoLeft:right:。
/// renderFrames:intoLeft:right: は AVAudioSourceNode のステレオレンダリングコールバック内から
/// 1 ブロックぶん一括で呼ばれる。左右チャンネルは非インターリーブ (planar) バッファで返す。
@interface MoireDSPKernel : NSObject

- (instancetype)initWithSampleRate:(double)sampleRate NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)setGain:(float)gain;

/// MIDI Note On。空きボイスがあれば割り当て、無ければ最古のボイスを stealing する。
- (void)noteOn:(uint8_t)midi velocity:(uint8_t)velocity NS_SWIFT_NAME(noteOn(midi:velocity:));

/// MIDI Note Off。指定 midi に該当する active voice を停止する。
- (void)noteOff:(uint8_t)midi NS_SWIFT_NAME(noteOff(midi:));

/// 全ボイスを停止。MIDI のオールノートオフ・パニック向け。
- (void)allNotesOff;

/// Wavetable .wav (Serum/Vital 互換) をロードする。
/// 成功時のみ内部の Synth を上書きし、全ボイスの frame_position を 0 にリセット。
/// 失敗時 (read 失敗 / frame size 未推定) は kernel 状態を変えず false を返す。
- (BOOL)loadWavetableFromFile:(NSString *)path NS_SWIFT_NAME(loadWavetable(fromFile:));

- (void)setOsc1FramePosition:(double)position NS_SWIFT_NAME(setOsc1FramePosition(_:));
- (void)setOsc2FramePosition:(double)position NS_SWIFT_NAME(setOsc2FramePosition(_:));

// Multi-oscillator (main thread)。
- (void)setOsc1Detune:(double)semitones NS_SWIFT_NAME(setOsc1Detune(_:));
- (void)setOsc2Detune:(double)semitones NS_SWIFT_NAME(setOsc2Detune(_:));
- (void)setOsc1Level:(double)level NS_SWIFT_NAME(setOsc1Level(_:));
- (void)setOsc2Level:(double)level NS_SWIFT_NAME(setOsc2Level(_:));
- (void)setOsc2Enabled:(BOOL)enabled NS_SWIFT_NAME(setOsc2Enabled(_:));
// 位相歪み (Phase Distortion) [-1, 1]。0 = 歪みなし。
- (void)setOsc1Warp:(double)warp NS_SWIFT_NAME(setOsc1Warp(_:));
- (void)setOsc2Warp:(double)warp NS_SWIFT_NAME(setOsc2Warp(_:));
// ハードシンク (kSync) [0, 1]。0 = シンクなし。
- (void)setOsc1Sync:(double)sync NS_SWIFT_NAME(setOsc1Sync(_:));
- (void)setOsc2Sync:(double)sync NS_SWIFT_NAME(setOsc2Sync(_:));
- (void)setOsc3Enabled:(BOOL)enabled NS_SWIFT_NAME(setOsc3Enabled(_:));
- (void)setOsc3Detune:(double)semitones NS_SWIFT_NAME(setOsc3Detune(_:));
- (void)setOsc3Level:(double)level NS_SWIFT_NAME(setOsc3Level(_:));
- (void)setOsc3Warp:(double)warp NS_SWIFT_NAME(setOsc3Warp(_:));
- (void)setOsc3Sync:(double)sync NS_SWIFT_NAME(setOsc3Sync(_:));
- (void)setOsc3FramePosition:(double)position NS_SWIFT_NAME(setOsc3FramePosition(_:));
- (void)setNoiseLevel:(double)level NS_SWIFT_NAME(setNoiseLevel(_:));
- (void)setSubLevel:(double)level NS_SWIFT_NAME(setSubLevel(_:));
- (void)setSubWaveform:(int)waveform NS_SWIFT_NAME(setSubWaveform(_:));
// オシレータ間 FM (kFM_OSC2)。osc2 → osc1 [0, 1]。0 = FM なし。
- (void)setFmAmount:(double)amount NS_SWIFT_NAME(setFmAmount(_:));

/// 現在ロード済みのフレーム数。init 直後は 1 (内蔵サイン波)。
@property (nonatomic, readonly) NSUInteger numFrames;

- (void)renderFrames:(uint32_t)frameCount
            intoLeft:(float *)leftBuffer
               right:(float *)rightBuffer NS_SWIFT_NAME(renderFrames(_:intoLeft:right:));

// ADSR (秒、sustain は 0..1)。値はすべての voice の envelope に伝搬する。
- (void)setAttack:(double)seconds NS_SWIFT_NAME(setAttack(seconds:));
- (void)setDecay:(double)seconds NS_SWIFT_NAME(setDecay(seconds:));
- (void)setSustain:(double)level NS_SWIFT_NAME(setSustain(level:));
- (void)setRelease:(double)seconds NS_SWIFT_NAME(setRelease(seconds:));

// Unison。count は [1, 7] にクランプ、cents は [0, 100] にクランプ、spread は [0.0, 1.0]。
- (void)setUnisonCount:(int)count NS_SWIFT_NAME(setUnisonCount(_:));
- (void)setUnisonDetuneCents:(double)cents NS_SWIFT_NAME(setUnisonDetuneCents(_:));
- (void)setUnisonSpread:(double)spread NS_SWIFT_NAME(setUnisonSpread(_:));

// Filter。cutoff Hz [20, 20000]、resonance [0.5, 20]、type は 0=LPF / 1=HPF / 2=BPF。
- (void)setFilterCutoff:(double)hz NS_SWIFT_NAME(setFilterCutoff(_:));
- (void)setFilterResonance:(double)q NS_SWIFT_NAME(setFilterResonance(_:));
- (void)setFilterType:(int)type NS_SWIFT_NAME(setFilterType(_:));
// Filter drive [0, 1]。フィルタ入力段の飽和 (master distortion とは独立)。
- (void)setFilterDrive:(double)drive NS_SWIFT_NAME(setFilterDrive(_:));

// Filter envelope (main thread)。
- (void)setFilterEnvAttack:(double)seconds NS_SWIFT_NAME(setFilterEnvAttack(_:));
- (void)setFilterEnvDecay:(double)seconds NS_SWIFT_NAME(setFilterEnvDecay(_:));
- (void)setFilterEnvSustain:(double)level NS_SWIFT_NAME(setFilterEnvSustain(_:));
- (void)setFilterEnvRelease:(double)seconds NS_SWIFT_NAME(setFilterEnvRelease(_:));
- (void)setFilterEnvDepth:(double)depth NS_SWIFT_NAME(setFilterEnvDepth(_:));

// LFO (main thread)。
- (void)setLfoRate:(double)hz NS_SWIFT_NAME(setLfoRate(_:));
- (void)setLfoWaveform:(int)waveform NS_SWIFT_NAME(setLfoWaveform(_:));
- (void)setLfoDepth:(double)depth NS_SWIFT_NAME(setLfoDepth(_:));
- (void)setLfoDestination:(int)dest NS_SWIFT_NAME(setLfoDestination(_:));

// Distortion (master 段、main thread)。mode は 0=None / 1=Soft / 2=Asym / 3=Hard。drive/mix は [0, 1]。
- (void)setDistortionMode:(int)mode NS_SWIFT_NAME(setDistortionMode(_:));
- (void)setDistortionDrive:(double)drive NS_SWIFT_NAME(setDistortionDrive(_:));
- (void)setDistortionMix:(double)mix NS_SWIFT_NAME(setDistortionMix(_:));

// LFO テンポ同期 / polarity (main thread)。
// division: 0=1/1, 1=1/2, 2=1/4, 3=1/8, 4=1/16, 5=1/32, 6=1/4T, 7=1/8T, 8=1/16T, 9=1/8D, 10=1/4D。
// polarity: 0=bipolar, 1=unipolar。
- (void)setTempoBpm:(double)bpm NS_SWIFT_NAME(setTempoBpm(_:));
- (void)setLfoSyncEnabled:(BOOL)enabled NS_SWIFT_NAME(setLfoSyncEnabled(_:));
- (void)setLfoSyncDivision:(int)division NS_SWIFT_NAME(setLfoSyncDivision(_:));
- (void)setLfoPolarity:(int)polarity NS_SWIFT_NAME(setLfoPolarity(_:));

// LFO カスタムカーブのプリセット選択 (main thread)。波形を Custom にする。
// 0=Down Ramp, 1=Up Ramp, 2=Wobble2, 3=Pulse, 4=Sine-ish。
- (void)setLfoCurvePreset:(int)preset NS_SWIFT_NAME(setLfoCurvePreset(_:));
// LFO カスタムカーブを任意点列で設定し、波形を Custom にする (main thread)。
- (void)setLfoCurvePoints:(const float *)xs ys:(const float *)ys count:(int)count
    NS_SWIFT_NAME(setLfoCurvePoints(_:ys:count:));
// LFO loopback (Envelope モード)。enabled 時、noteOn で位相 0 に再トリガする。
- (void)setLfoLoopback:(BOOL)enabled start:(float)start end:(float)end
    NS_SWIFT_NAME(setLfoLoopback(_:start:end:));

// 第二 LFO (mod マトリクスの source=5)。tempo BPM は LFO1 と共有。
- (void)setLfo2Rate:(double)hz NS_SWIFT_NAME(setLfo2Rate(_:));
- (void)setLfo2Waveform:(int)waveform NS_SWIFT_NAME(setLfo2Waveform(_:));
- (void)setLfo2CurvePreset:(int)preset NS_SWIFT_NAME(setLfo2CurvePreset(_:));
- (void)setLfo2SyncEnabled:(BOOL)enabled NS_SWIFT_NAME(setLfo2SyncEnabled(_:));
- (void)setLfo2SyncDivision:(int)division NS_SWIFT_NAME(setLfo2SyncDivision(_:));

// Mod マトリクス (main thread)。index は [0,4)。source: 0=None, 1=Lfo, 2=Velocity。
// destination: 0=None,1=Pitch,2=Cutoff,3=Volume,4=FramePosition,5=Pan,6=FilterDrive,7=OscWarp,
// 8=OscSync,9=FmAmount。amount は [-1,1]。
- (void)setModSlot:(int)index source:(int)source destination:(int)destination amount:(double)amount
    NS_SWIFT_NAME(setModSlot(_:source:destination:amount:));

// 接続(スロット)ごとの polarity。polarity: -1=継承, 0=bipolar, 1=unipolar。
- (void)setModSlotPolarity:(int)index polarity:(int)polarity
    NS_SWIFT_NAME(setModSlotPolarity(_:polarity:));

/// Scope 用サンプルバッファをコピーする。count は 1...512。成功時はコピーしたサンプル数を返す。
- (NSUInteger)copyScopeSamplesForTrace:(MoireScopeTrace)trace
                            intoBuffer:(float *)buffer
                                 count:(NSUInteger)count
    NS_SWIFT_NAME(copyScopeSamples(trace:into:count:));

@end

NS_ASSUME_NONNULL_END

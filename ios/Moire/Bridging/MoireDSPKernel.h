#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// moire::WavetableOscillator を内包する Obj-C++ ブリッジ。
/// Swift から見える API は init / setFrequency / resetPhase / setGain /
/// loadWavetableFromFile / setFramePosition / numFrames / renderFrames:into:。
/// renderFrames:into: は AVAudioSourceNode のレンダリングコールバック内から
/// 1 ブロックぶん一括で呼ばれる。
@interface MoireDSPKernel : NSObject

- (instancetype)initWithSampleRate:(double)sampleRate NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)setFrequency:(double)hz;
- (void)resetPhase;
- (void)setGain:(float)gain;

/// Wavetable .wav (Serum/Vital 互換) をロードする。
/// 成功時のみ内部の WavetableOscillator を上書きし、frame_position を 0 にリセット。
/// 失敗時 (read 失敗 / frame size 未推定) は kernel 状態を変えず false を返す。
- (BOOL)loadWavetableFromFile:(NSString *)path NS_SWIFT_NAME(loadWavetable(fromFile:));

/// Frame Position [0.0, numFrames - 1]。範囲外は clamp。
- (void)setFramePosition:(double)position;

/// 現在ロード済みのフレーム数。init 直後は 1 (内蔵サイン波)。
@property (nonatomic, readonly) NSUInteger numFrames;

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer NS_SWIFT_NAME(renderFrames(_:into:));

@end

NS_ASSUME_NONNULL_END

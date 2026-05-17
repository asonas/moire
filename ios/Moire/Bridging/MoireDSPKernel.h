#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// moire::WavetableOscillator を内包する Obj-C++ ブリッジ。
/// Swift から見える API は init / setFrequency / resetPhase / renderFrames:into: の 4 つ。
/// renderFrames:into: は AVAudioSourceNode のレンダリングコールバック内から 1 ブロックぶん
/// 一括で呼ばれる (サンプルごとに Obj-C dispatch を避けるため)。
@interface MoireDSPKernel : NSObject

- (instancetype)initWithSampleRate:(double)sampleRate NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)setFrequency:(double)hz;
- (void)resetPhase;
- (void)setGain:(float)gain;

/// `frameCount` 個のサンプルを `buffer` に書き出す。
/// buffer は呼び出し側で `frameCount` 個分確保済みであること。
- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer NS_SWIFT_NAME(renderFrames(_:into:));

@end

NS_ASSUME_NONNULL_END

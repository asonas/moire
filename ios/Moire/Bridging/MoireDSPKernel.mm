#import "MoireDSPKernel.h"

#include <cstring>

@implementation MoireDSPKernel

- (instancetype)initWithSampleRate:(double)sampleRate {
    self = [super init];
    if (self) {
        (void)sampleRate;
    }
    return self;
}

- (void)setFrequency:(double)hz {
    (void)hz;
}

- (void)resetPhase {
}

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer {
    std::memset(buffer, 0, sizeof(float) * frameCount);
}

@end

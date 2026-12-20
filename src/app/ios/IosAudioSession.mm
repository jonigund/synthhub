#include "IosAudioSession.h"

#include <TargetConditionals.h>

#if TARGET_OS_IOS
#import <AVFoundation/AVFoundation.h>
#endif

namespace cartucho::ios {

bool configurePlaybackSession(double sampleRate, int bufferFrames) {
#if TARGET_OS_IOS
    @autoreleasepool {
        AVAudioSession* session = [AVAudioSession sharedInstance];
        NSError* error = nil;

        if (![session setCategory:AVAudioSessionCategoryPlayback
                             mode:AVAudioSessionModeDefault
                          options:0
                            error:&error]) {
            return false;
        }
        if (sampleRate > 0.0 && ![session setPreferredSampleRate:sampleRate error:&error]) {
            return false;
        }
        if (sampleRate > 0.0 && bufferFrames > 0 &&
            ![session setPreferredIOBufferDuration:bufferFrames / sampleRate error:&error]) {
            return false;
        }
        return [session setActive:YES error:&error] == YES;
    }
#else
    (void) sampleRate;
    (void) bufferFrames;
    return true;
#endif
}

} // namespace cartucho::ios

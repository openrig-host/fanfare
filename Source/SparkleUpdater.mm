#include "SparkleUpdater.h"
#import <Sparkle/Sparkle.h>

namespace {
NSString* const nightlyPreference = @"FanfareSparkleNightlies";
}

@interface FanfareSparkleDelegate : NSObject <SPUUpdaterDelegate>
@end

@implementation FanfareSparkleDelegate
- (NSSet<NSString*>*)allowedChannelsForUpdater:(SPUUpdater*)updater {
#ifdef FANFARE_SPARKLE_RELEASE
    if (Fanfare::sparkleNightliesEnabled())
        return [NSSet setWithObject:@"nightly"];
#endif
    return [NSSet set];
}
@end

namespace Fanfare {
void checkForSparkleUpdate() {
    static FanfareSparkleDelegate* delegate = [FanfareSparkleDelegate new];
    static SPUStandardUpdaterController* controller =
        [[SPUStandardUpdaterController alloc] initWithStartingUpdater:YES
                                                     updaterDelegate:delegate
                                                  userDriverDelegate:nil];
    [controller checkForUpdates:nil];
}

bool sparkleNightliesEnabled() {
    return [NSUserDefaults.standardUserDefaults boolForKey:nightlyPreference];
}

void setSparkleNightliesEnabled(bool enabled) {
    [NSUserDefaults.standardUserDefaults setBool:enabled forKey:nightlyPreference];
}
} // namespace Fanfare

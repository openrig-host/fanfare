#import <Sparkle/Sparkle.h>

namespace Fanfare {
void checkForSparkleDemoUpdate() {
    static SPUStandardUpdaterController *controller =
        [[SPUStandardUpdaterController alloc] initWithStartingUpdater:YES
                                                     updaterDelegate:nil
                                                  userDriverDelegate:nil];
    [controller checkForUpdates:nil];
}
} // namespace Fanfare

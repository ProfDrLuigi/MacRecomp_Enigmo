#pragma once
#include <CoreGraphics/CoreGraphics.h>

static inline CFArrayRef availableModes(CGDirectDisplayID screen) {
    const void *option = kCGDisplayShowDuplicateLowResolutionModes;
    const void *enabled = kCFBooleanTrue;
    CFDictionaryRef options = CFDictionaryCreate(NULL, &option, &enabled, 1, &kCFTypeDictionaryKeyCallBacks,
                                                 &kCFTypeDictionaryValueCallBacks);
    CFArrayRef modes = CGDisplayCopyAllDisplayModes(screen, options);
    if (options)
        CFRelease(options);
    return modes;
}

static inline bool usableMode(CGDisplayModeRef mode) {
    return CGDisplayModeIsUsableForDesktopGUI(mode) && CGDisplayModeGetWidth(mode) >= 640 &&
           CGDisplayModeGetHeight(mode) >= 480;
}

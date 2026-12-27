#include "Display.h"
#include "win32hle.h"
#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static CGDirectDisplayID screen;
static CGDisplayModeRef original;
static unsigned requestedWidth, requestedHeight;

static CGError changeMode(CGDisplayModeRef mode) {
    CGDisplayConfigRef transaction;
    CGError error = CGBeginDisplayConfiguration(&transaction);
    if (error != kCGErrorSuccess)
        return error;
    error = CGConfigureDisplayWithDisplayMode(transaction, screen, mode, NULL);
    if (error != kCGErrorSuccess) {
        CGCancelDisplayConfiguration(transaction);
        return error;
    }
    return CGCompleteDisplayConfiguration(transaction, kCGConfigureForAppOnly);
}

static void restoreMode(void) {
    if (!original)
        return;
    if (CGDisplayIsOnline(screen) && changeMode(original) != kCGErrorSuccess) {
        fprintf(stderr, "[display] Restore deferred to macOS on exit\n");
    } else {
        fprintf(stderr, "[display] Restored %zux%zu\n", CGDisplayModeGetWidth(original),
                CGDisplayModeGetHeight(original));
    }
    CGDisplayModeRelease(original);
    original = NULL;
}

static void applyMode(void) {
    if (original || !requestedWidth || !CGDisplayIsActive(screen))
        return;
    CGDisplayModeRef desktop = CGDisplayCopyDisplayMode(screen);
    if (!desktop)
        return;
    if (CGDisplayModeGetWidth(desktop) == requestedWidth &&
        CGDisplayModeGetHeight(desktop) == requestedHeight) {
        CGDisplayModeRelease(desktop);
        return;
    }
    CFArrayRef modes = availableModes(screen);
    CGDisplayModeRef selected = NULL;
    double best = INFINITY;
    for (CFIndex i = 0; modes && i < CFArrayGetCount(modes); i++) {
        CGDisplayModeRef candidate = (CGDisplayModeRef)CFArrayGetValueAtIndex(modes, i);
        if (!usableMode(candidate) || CGDisplayModeGetWidth(candidate) != requestedWidth ||
            CGDisplayModeGetHeight(candidate) != requestedHeight)
            continue;
        // Prefer the existing refresh rate and Retina scale among duplicate modes.
        double score = fabs(CGDisplayModeGetRefreshRate(candidate) - CGDisplayModeGetRefreshRate(desktop));
        if (CGDisplayModeGetPixelWidth(candidate) / requestedWidth !=
            CGDisplayModeGetPixelWidth(desktop) / CGDisplayModeGetWidth(desktop))
            score += 1;
        if (score < best) {
            selected = candidate;
            best = score;
        }
    }
    if (selected && changeMode(selected) == kCGErrorSuccess) {
        original = desktop;
        fprintf(stderr, "[display] Fullscreen %ux%u\n", requestedWidth, requestedHeight);
    } else {
        fprintf(stderr, "[display] Mode unavailable, using desktop resolution\n");
        CGDisplayModeRelease(desktop);
    }
    if (modes)
        CFRelease(modes);
}

static void settingsChanged(const char *scale, int bars, int fullscreen) {
    if (fullscreen)
        applyMode();
    else
        restoreMode();
}

void configureDisplay(void) {
    const char *requested = getenv("ENIGMO_DISPLAY");
    char end;
    if (!requested || sscanf(requested, "%ux%u%c", &requestedWidth, &requestedHeight, &end) != 2 ||
        requestedWidth < 640 || requestedHeight < 480 || requestedWidth > 16384 || requestedHeight > 16384) {
        requestedWidth = requestedHeight = 0;
        return;
    }
    screen = CGMainDisplayID();
    hle_screen_settings_hook = settingsChanged;
    atexit(restoreMode);
    if (getenv("ENIGMO_FULLSCREEN"))
        applyMode();
}

void sizeWindow(int width, int height) {
    SDL_Window *window = hle_screen_sdl_window();
    if (requestedWidth) {
        width = requestedWidth;
        height = requestedHeight;
    }
    SDL_Rect bounds;
    if (!SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(window), &bounds)) {
        int maxW = bounds.w - 60, maxH = bounds.h - 64;
        if (width > maxW) {
            height = height * maxW / width;
            width = maxW;
        }
        if (height > maxH) {
            width = width * maxH / height;
            height = maxH;
        }
    }
    SDL_SetWindowSize(window, width, height);
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

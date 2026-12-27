#import <AppKit/AppKit.h>
#include "win32hle.h"
#include "Settings.h"

static unsigned current_language(void) {
    unsigned index = MEM32(0x4f6148);
    return index < languageCount ? index : 0;
}

// The system language controls the launcher. Gameplay can switch languages
// at runtime, including while the macOS language differs from the game.
NSString *enigmo_string(NSString *key) {
    static NSBundle *bundles[languageCount];
    unsigned index = current_language();
    if (!bundles[index]) {
        NSString *folder = [NSBundle.mainBundle pathForResource:@(languages[index].code) ofType:@"lproj"];
        if (folder)
            bundles[index] = [NSBundle bundleWithPath:folder];
    }
    return [(bundles[index] ?: NSBundle.mainBundle) localizedStringForKey:key value:nil table:nil];
}

// The game's sprite alphabet uses Mac Roman. Its menus use 32-byte cells,
// while pause and continue labels use 33. Preserve the original on failure.
static void copy_label(char *destination, size_t capacity, NSString *key) {
    NSString *text = enigmo_string(key);
    if ([text isEqualToString:key])
        return;
    NSData *encoded = [text dataUsingEncoding:NSMacOSRomanStringEncoding];
    if (!encoded.length || encoded.length >= capacity)
        return;
    memset(destination, 0, capacity);
    memcpy(destination, encoded.bytes, encoded.length);
}

static char pauseLabels[3][33];

void enigmo_game_text(void) {
    @autoreleasepool {
        unsigned index = current_language();
        copy_label(pauseLabels[0], sizeof pauseLabels[0], @"Pause resume");
        copy_label(pauseLabels[1], sizeof pauseLabels[1], @"Pause end");
        copy_label(pauseLabels[2], sizeof pauseLabels[2], @"Pause quit");
        copy_label(hle_ptr(0x488fe8 + index * 6 * 32 + 2 * 32), 32, @"Extra content");
        copy_label(hle_ptr(0x489988 + index * 4 * 32), 32, @"High scores");
        copy_label(hle_ptr(0x489988 + index * 4 * 32 + 32), 32, @"Credits");
        copy_label(hle_ptr(0x49ff00 + index * 33), 33, @"Continue");
        copy_label(hle_ptr(0x49f9d4), 44, @"Demo reminder");
        copy_label(hle_ptr(0x49fa00), 32, @"Purchased");
        if (getenv("ENIGMO_TRACE"))
            fprintf(stderr, "[game text] %s: %s / %s / %s\n", languages[index].code,
                    enigmo_string(@"Pause resume").UTF8String, enigmo_string(@"Pause end").UTF8String,
                    enigmo_string(@"Pause quit").UTF8String);
    }
}

void enigmo_pause_text(uint32_t address) {
    if (pauseLabels[0][0] && pauseLabels[1][0] && pauseLabels[2][0])
        memcpy(hle_ptr(address), pauseLabels, sizeof pauseLabels);
}

static void label(NSString *key, NSRect bounds, CGFloat fontSize, NSColor *color) {
    NSString *text = enigmo_string(key);
    NSMutableParagraphStyle *style = [NSMutableParagraphStyle new];
    style.alignment = NSTextAlignmentCenter;
    NSShadow *shadow = [NSShadow new];
    shadow.shadowOffset = NSMakeSize(1, -1.5);
    shadow.shadowBlurRadius = 1.5;
    shadow.shadowColor = [NSColor colorWithWhite:0 alpha:0.8];
    NSMutableDictionary *attributes = [@{
        NSForegroundColorAttributeName : color,
        NSParagraphStyleAttributeName : style,
        NSShadowAttributeName : shadow
    } mutableCopy];
    NSSize size;
    do {
        attributes[NSFontAttributeName] = [NSFont boldSystemFontOfSize:fontSize];
        size = [text sizeWithAttributes:attributes];
        fontSize -= 0.5;
    } while (fontSize >= 8 && (size.width > bounds.size.width || size.height > bounds.size.height));
    NSRect rect = NSMakeRect(NSMidX(bounds) - size.width / 2, NSMidY(bounds) - size.height / 2, size.width,
                             size.height);
    [text drawInRect:rect withAttributes:attributes];
}

// The credits and two demo screens share a title and an English text panel.
void enigmo_info_picture(const char *file) {
    BOOL credits = !strcasecmp(file, "Credits.jpg");
    BOOL expired = !strcasecmp(file, "DemoExpired.jpg");
    NSRect panel = NSMakeRect(92, 63, 840, 381);
    [[NSColor colorWithSRGBRed:0.03 green:0.14 blue:0.20 alpha:1] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:panel xRadius:14 yRadius:14] fill];
    NSColor *blue = [NSColor colorWithSRGBRed:0.46 green:0.9 blue:0.99 alpha:1];
    if (credits) {
        label(@"Credits roles", NSInsetRect(panel, 16, 15), 29, blue);
    } else {
        NSColor *green = [NSColor colorWithSRGBRed:0.6 green:1 blue:0.3 alpha:1];
        label(expired ? @"Demo expired" : @"Demo goodbye", NSMakeRect(108, 284, 808, 140), 46, blue);
        label(@"Demo purchase", NSMakeRect(108, 150, 808, 123), 34, green);
        label(@"www.ifdgames.com", NSMakeRect(108, 79, 808, 60), 38, blue);
    }
}

// These labels are part of the game's infobar sprites. The game uploads
// the resulting pixels to Metal and continues to draw its own digits.
void enigmo_sprite(unsigned index, uint32_t *pixels, unsigned bytes) {
    if (!current_language() || !pixels)
        return;
    unsigned width, height;
    NSString *key;
    NSRect bounds;
    CGFloat fontSize;
    if (index >= 9 && index <= 14) {
        width = 128;
        height = 64;
        key = (@[ @"Save levels", @"Previous level", @"Next level" ])[(index - 9) / 2];
        bounds = NSMakeRect(18, 22, 92, 20);
        fontSize = 13;
    } else if (index >= 19 && index <= 21) {
        width = 256;
        height = 64;
        key = (@[ @"Score", @"Level", @"Bonus" ])[index - 19];
        bounds = index == 20 ? NSMakeRect(45, 16, 86, 32) : NSMakeRect(12, 16, index == 19 ? 88 : 99, 32);
        fontSize = 21;
    } else if (index == 24) {
        width = 512;
        height = 128;
        key = @"Victory";
        bounds = NSMakeRect(8, 8, 496, 112);
        fontSize = 92;
    } else {
        return;
    }
    if (bytes != width * height * 4)
        return;
    if ([key isEqualToString:enigmo_string(key)])
        return;
    @autoreleasepool {
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGContextRef context =
            CGBitmapContextCreate(pixels, width, height, 8, width * 4, space,
                                  kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        CGColorSpaceRelease(space);
        if (!context)
            return;
        // The game samples the sprite atlas bottom to top.
        CGContextTranslateCTM(context, 0, height);
        CGContextScaleCTM(context, 1, -1);
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:context
                                                                                   flipped:NO];
        NSColor *ink = NSColor.whiteColor;
        if (index == 24) {
            CGContextClearRect(context, CGRectMake(0, 0, width, height));
            ink = [NSColor colorWithSRGBRed:1 green:0.85 blue:0.03 alpha:1];
        } else {
            NSColor *background;
            if (index < 19) {
                background = [NSColor colorWithSRGBRed:0.03 green:0.15 blue:0.50 alpha:1];
                if (index % 2 == 0)
                    ink = [NSColor colorWithSRGBRed:1 green:0.93 blue:0.4 alpha:1];
            } else {
                background = index == 20 ? [NSColor colorWithSRGBRed:0.60 green:0.44 blue:0.21 alpha:1]
                                         : [NSColor colorWithSRGBRed:0.51 green:0.23 blue:0.17 alpha:1];
                ink = [NSColor colorWithSRGBRed:1 green:0.8 blue:0.64 alpha:1];
            }
            NSGradient *fill = [[NSGradient alloc]
                initWithStartingColor:[background blendedColorWithFraction:0.12 ofColor:NSColor.blackColor]
                          endingColor:[background blendedColorWithFraction:0.08 ofColor:NSColor.whiteColor]];
            [fill drawInRect:bounds angle:90];
        }
        label(key, NSInsetRect(bounds, 2, 0), fontSize, ink);
        [NSGraphicsContext restoreGraphicsState];
        CGContextRelease(context);
        if (getenv("ENIGMO_TRACE"))
            fprintf(stderr, "[sprite] %u %s\n", index, enigmo_string(key).UTF8String);
    }
}

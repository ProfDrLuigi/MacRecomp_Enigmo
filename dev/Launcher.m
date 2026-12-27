#import <AppKit/AppKit.h>
#import "Installer.h"
#import <Metal/Metal.h>
#import "Settings.h"
#import "Display.h"
#define L(key) NSLocalizedString(key, nil)

static NSString *systemLanguage(void) {
    return NSBundle.mainBundle.preferredLocalizations.firstObject ?: @"en";
}

static NSArray<NSString *> *displayModes(void) {
    CFArrayRef modes = availableModes(CGMainDisplayID());
    NSMutableSet<NSString *> *sizes = [NSMutableSet set];
    for (CFIndex i = 0; modes && i < CFArrayGetCount(modes); i++) {
        CGDisplayModeRef mode = (CGDisplayModeRef)CFArrayGetValueAtIndex(modes, i);
        if (usableMode(mode))
            [sizes addObject:[NSString stringWithFormat:@"%zux%zu", CGDisplayModeGetWidth(mode),
                                                        CGDisplayModeGetHeight(mode)]];
    }
    if (modes)
        CFRelease(modes);
    return [sizes.allObjects sortedArrayUsingComparator:^NSComparisonResult(NSString *a, NSString *b) {
      return [a compare:b options:NSNumericSearch];
    }];
}

static void selectValue(NSPopUpButton *popup, id value) {
    for (NSMenuItem *option in popup.itemArray)
        if ([option.representedObject isEqual:value]) {
            [popup selectItem:option];
            return;
        }
    [popup selectItemAtIndex:0];
}
@interface Launcher : NSObject <NSApplicationDelegate>
@property(strong) NSWindow *window;
@property(strong) NSPopUpButton *resolution;
@property(strong) NSPopUpButton *screen;
@property(strong) NSPopUpButton *language;
@property(strong) NSPopUpButton *antialiasing;
@property(strong) NSPopUpButton *filter;
@property(strong) NSButton *vsync;
@property(strong) NSButton *fullscreen;
@property(strong) NSButton *hud;
@property(strong) NSTask *game;
@property(strong) NSURL *profile;
@property(strong) NSButton *start;
@property(strong) NSProgressIndicator *progress;
@property(strong) NSTextField *status;
@end

@implementation Launcher
- (void)label:(NSString *)text
        frame:(NSRect)frame
         size:(CGFloat)size
       weight:(NSFontWeight)weight
        color:(NSColor *)color {
    NSTextField *label = [NSTextField labelWithString:text];
    label.frame = frame;
    label.textColor = color;
    label.font = [NSFont systemFontOfSize:size weight:weight];
    [self.window.contentView addSubview:label];
}

- (NSButton *)button:(NSString *)title frame:(NSRect)frame action:(SEL)action {
    NSButton *button = [NSButton buttonWithTitle:title target:self action:action];
    button.frame = frame;
    [self.window.contentView addSubview:button];
    return button;
}

- (NSPopUpButton *)menu:(NSString *)title y:(CGFloat)y {
    [self label:title
          frame:NSMakeRect(42, y + 2, 235, 22)
           size:14
         weight:NSFontWeightMedium
          color:NSColor.labelColor];
    NSPopUpButton *menu = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(282, y, 245, 28) pullsDown:NO];
    [self.window.contentView addSubview:menu];
    return menu;
}
- (NSButton *)checkbox:(NSString *)title key:(NSString *)key x:(CGFloat)x y:(CGFloat)y width:(CGFloat)width {
    NSButton *btn = [NSButton checkboxWithTitle:title target:nil action:nil];
    btn.frame = NSMakeRect(x, y, width, 24);
    btn.state = [NSUserDefaults.standardUserDefaults boolForKey:key];
    [self.window.contentView addSubview:btn];
    return btn;
}
- (void)graphicsOptions:(NSUserDefaults *)settings {
    self.language = [self menu:L(@"Game language") y:345];
    [self.language addItemWithTitle:L(@"Automatic")];
    self.language.lastItem.representedObject = @"auto";
    for (unsigned i = 0; i < languageCount; i++) {
        [self.language addItemWithTitle:@(languages[i].name)];
        self.language.lastItem.representedObject = @(languages[i].code);
    }
    selectValue(self.language, [settings stringForKey:@"GameLanguage"]);

    self.screen = [self menu:L(@"Screen resolution") y:302];
    [self.screen addItemWithTitle:L(@"System default")];
    self.screen.lastItem.representedObject = @"default";
    for (NSString *size in displayModes()) {
        [self.screen addItemWithTitle:[size stringByReplacingOccurrencesOfString:@"x" withString:@" × "]];
        self.screen.lastItem.representedObject = size;
    }
    selectValue(self.screen, [settings stringForKey:@"DisplayResolution"]);

    self.resolution = [self menu:L(@"Internal resolution") y:259];
    for (unsigned i = 0; i < renderModeCount; i++) {
        EnigmoSize mode = renderModes[i];
        NSString *suffix = @"";
        if (mode.width == 7680)
            suffix = mode.height == 4320 ? @"  (8K UHD)" : @"  (8K · 4:3)";
        [self.resolution
            addItemWithTitle:[NSString stringWithFormat:@"%u × %u%@", mode.width, mode.height, suffix]];
    }
    NSInteger index = [settings integerForKey:@"Resolution"];
    [self.resolution selectItemAtIndex:index >= 0 && index < renderModeCount ? index : 4];

    self.antialiasing = [self menu:L(@"Antialiasing (MSAA)") y:216];
    [self.antialiasing addItemWithTitle:L(@"Off")];
    self.antialiasing.lastItem.representedObject = @1;
    id<MTLDevice> gpu = MTLCreateSystemDefaultDevice();
    for (unsigned n = 2; n <= 8; n *= 2) {
        if (![gpu supportsTextureSampleCount:n])
            continue;
        [self.antialiasing addItemWithTitle:[NSString stringWithFormat:@"%u× MSAA", n]];
        self.antialiasing.lastItem.representedObject = @(n);
    }
    selectValue(self.antialiasing, @([settings integerForKey:@"MSAA"]));

    self.filter = [self menu:L(@"Texture filtering") y:173];
    [self.filter addItemWithTitle:L(@"Linear")];
    self.filter.lastItem.representedObject = @1;
    for (unsigned n = 2; n <= 16; n *= 2) {
        [self.filter addItemWithTitle:[NSString stringWithFormat:@"%@ %u×", L(@"Anisotropic"), n]];
        self.filter.lastItem.representedObject = @(n);
    }
    selectValue(self.filter, @([settings integerForKey:@"Anisotropy"]));

    self.fullscreen = [self checkbox:L(@"Fullscreen") key:@"Fullscreen" x:42 y:126 width:212];
    self.vsync = [self checkbox:L(@"Vertical sync") key:@"VSync" x:282 y:126 width:245];
    self.hud = [self checkbox:L(@"Show Metal HUD") key:@"HUD" x:42 y:94 width:475];
}
- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    NSUserDefaults *settings = NSUserDefaults.standardUserDefaults;
    [settings registerDefaults:@{
        @"Resolution" : @4,
        @"Fullscreen" : @NO,
        @"HUD" : @NO,
        @"GameLanguage" : @"auto",
        @"DisplayResolution" : @"default",
        @"MSAA" : @1,
        @"Anisotropy" : @1,
        @"VSync" : @YES
    }];
    NSURL *support = [NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory
                                                          inDomains:NSUserDomainMask]
                         .firstObject;
    self.profile = [support URLByAppendingPathComponent:@"PCNative/Enigmo Deluxe" isDirectory:YES];
    NSError *error;
    if (![NSFileManager.defaultManager createDirectoryAtURL:self.profile
                                withIntermediateDirectories:YES
                                                 attributes:@{NSFilePosixPermissions : @0700}
                                                      error:&error]) {
        [NSApp presentError:error];
        [NSApp terminate:nil];
        return;
    }
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 570, 510)
                                              styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                        NSWindowStyleMaskMiniaturizable
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    self.window.title = @"Enigmo Deluxe";
    self.window.releasedWhenClosed = NO;
    self.window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    self.window.backgroundColor = [NSColor colorWithSRGBRed:.062 green:.10 blue:.14 alpha:1];
    self.window.contentView.wantsLayer = YES;
    NSImageView *icon = [NSImageView imageViewWithImage:NSApp.applicationIconImage];
    icon.frame = NSMakeRect(23, 408, 82, 82);
    [self.window.contentView addSubview:icon];
    [self label:@"Enigmo Deluxe"
          frame:NSMakeRect(117, 455, 380, 35)
           size:26
         weight:NSFontWeightBold
          color:NSColor.labelColor];
    [self label:L(@"Game version 2.05")
          frame:NSMakeRect(119, 433, 300, 18)
           size:13
         weight:NSFontWeightMedium
          color:NSColor.secondaryLabelColor];
    [self label:[NSString stringWithFormat:L(@"App version %@"),
                                           [NSBundle.mainBundle
                                               objectForInfoDictionaryKey:@"CFBundleShortVersionString"]]
          frame:NSMakeRect(119, 413, 300, 18)
           size:12
         weight:NSFontWeightRegular
          color:NSColor.secondaryLabelColor];

    NSView *card = [[NSView alloc] initWithFrame:NSMakeRect(24, 78, 522, 315)];
    card.wantsLayer = YES;
    card.layer.cornerRadius = 13;
    card.layer.backgroundColor = [NSColor colorWithSRGBRed:.105 green:.156 blue:.204 alpha:1].CGColor;
    [self.window.contentView addSubview:card];
    [self graphicsOptions:settings];

    [self button:L(@"Open saves") frame:NSMakeRect(18, 19, 195, 36) action:@selector(openProfile:)];
    [self button:L(@"Quit") frame:NSMakeRect(303, 19, 100, 36) action:@selector(quit:)];
    NSButton *start = [self button:L(@"Play") frame:NSMakeRect(407, 19, 143, 36) action:@selector(play:)];
    self.start = start;
    self.start.enabled = NO;
    self.status = [NSTextField labelWithString:@""];
    self.status.frame = NSMakeRect(46, 57, 490, 19);
    self.status.font = [NSFont systemFontOfSize:12];
    self.status.textColor = NSColor.secondaryLabelColor;
    [self.window.contentView addSubview:self.status];
    self.progress = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(24, 58, 16, 16)];
    self.progress.style = NSProgressIndicatorStyleSpinning;
    self.progress.controlSize = NSControlSizeSmall;
    self.progress.displayedWhenStopped = NO;
    [self.window.contentView addSubview:self.progress];
    start.keyEquivalent = @"\r";
    start.bezelColor = [NSColor colorWithSRGBRed:.05 green:.49 blue:.64 alpha:1];
    [self.window center];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activate];
    [self installFiles:nil];
}
- (void)installFiles:(NSURL *)archive {
    self.start.enabled = NO;
    self.status.stringValue = L(@"Checking game files …");
    [self.progress startAnimation:nil];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
      NSString *failure = install(self.profile, archive);
      dispatch_async(dispatch_get_main_queue(), ^{
        [self.progress stopAnimation:nil];
        self.status.stringValue = @"";
        if (!failure) {
            self.start.enabled = YES;
            return;
        }
        NSAlert *alert = [NSAlert new];
        alert.messageText = L(@"Unable to install game files");
        if ([failure isEqualToString:@"network"])
            alert.informativeText = L(@"Check your connection and GitHub access to MacRecomp_Enigmo, or "
                                      @"select a local copy of work.zip.");
        else if ([failure isEqualToString:@"checksum"])
            alert.informativeText = L(@"The file does not match the Enigmo Deluxe 2.05 checksum.");
        else
            alert.informativeText = L(@"Check free space and access to Application Support.");
        [alert addButtonWithTitle:L(@"Retry")];
        [alert addButtonWithTitle:L(@"Choose work.zip")];
        [alert addButtonWithTitle:L(@"Quit")];
        NSModalResponse result = [alert runModal];
        if (result == NSAlertFirstButtonReturn)
            [self installFiles:nil];
        else if (result == NSAlertSecondButtonReturn) {
            NSOpenPanel *panel = NSOpenPanel.openPanel;
            panel.canChooseDirectories = NO;
            if ([panel runModal] == NSModalResponseOK)
                [self installFiles:panel.URL];
            else
                [self installFiles:nil];
        } else
            [NSApp terminate:nil];
      });
    });
}
- (void)openProfile:(id)sender {
    NSURL *saves = [self.profile URLByAppendingPathComponent:@"UserData/Saves" isDirectory:YES];
    [NSWorkspace.sharedWorkspace
        openURL:[saves checkResourceIsReachableAndReturnError:nil] ? saves : self.profile];
}
- (void)quit:(id)sender {
    [NSApp terminate:nil];
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app {
    return self.game == nil;
}
- (void)play:(id)sender {
    if (self.game)
        return;
    NSUserDefaults *settings = NSUserDefaults.standardUserDefaults;
    [settings setInteger:self.resolution.indexOfSelectedItem forKey:@"Resolution"];
    [settings setObject:self.language.selectedItem.representedObject forKey:@"GameLanguage"];
    [settings setObject:self.screen.selectedItem.representedObject forKey:@"DisplayResolution"];
    [settings setObject:self.antialiasing.selectedItem.representedObject forKey:@"MSAA"];
    [settings setObject:self.filter.selectedItem.representedObject forKey:@"Anisotropy"];
    [settings setBool:self.vsync.state == NSControlStateValueOn forKey:@"VSync"];
    [settings setBool:self.fullscreen.state == NSControlStateValueOn forKey:@"Fullscreen"];
    [settings setBool:self.hud.state == NSControlStateValueOn forKey:@"HUD"];
    NSBundle *bundle = NSBundle.mainBundle;
    NSURL *payload = [self.profile URLByAppendingPathComponent:@"work" isDirectory:YES];
    NSURL *user = [self.profile URLByAppendingPathComponent:@"UserData" isDirectory:YES];
    NSError *directoryError;
    if (![NSFileManager.defaultManager createDirectoryAtURL:user
                                withIntermediateDirectories:YES
                                                 attributes:@{NSFilePosixPermissions : @0700}
                                                      error:&directoryError]) {
        [NSApp presentError:directoryError];
        return;
    }
    NSMutableDictionary *env = NSProcessInfo.processInfo.environment.mutableCopy;
    env[@"ENIGMO_MODE"] = @(self.resolution.indexOfSelectedItem).stringValue;
    NSString *language = self.language.selectedItem.representedObject;
    env[@"ENIGMO_LANGUAGE"] = [language isEqual:@"auto"] ? systemLanguage() : language;
    NSString *display = self.screen.selectedItem.representedObject;
    env[@"ENIGMO_DISPLAY"] = [display isEqual:@"default"] ? nil : display;
    env[@"ENIGMO_MSAA"] = [self.antialiasing.selectedItem.representedObject stringValue];
    env[@"ENIGMO_ANISOTROPY"] = [self.filter.selectedItem.representedObject stringValue];
    env[@"ENIGMO_NO_VSYNC"] = self.vsync.state == NSControlStateValueOn ? nil : @"1";
    env[@"ENIGMO_FULLSCREEN"] = self.fullscreen.state == NSControlStateValueOn ? @"1" : nil;
    if (self.hud.state == NSControlStateValueOn)
        env[@"MTL_HUD_ENABLED"] = @"1";
    env[@"SDL2COMPAT_SDL3_LIBRARY"] =
        [bundle.privateFrameworksPath stringByAppendingPathComponent:@"libSDL3.dylib"];
    env[@"SDL_RENDER_DRIVER"] = @"metal";
    NSTask *task = [NSTask new];
    task.executableURL =
        [bundle.executableURL.URLByDeletingLastPathComponent URLByAppendingPathComponent:@"enigmo-arm64"];
    task.arguments = @[ payload.path, user.path ];
    task.environment = env;
    task.currentDirectoryURL = payload;
    task.terminationHandler = ^(NSTask *finished) {
      dispatch_async(dispatch_get_main_queue(), ^{
        self.game = nil;
        [NSUserDefaults.standardUserDefaults synchronize];
        selectValue(self.language, [NSUserDefaults.standardUserDefaults stringForKey:@"GameLanguage"]);
        [self.window makeKeyAndOrderFront:nil];
        [NSApp activate];
        if (finished.terminationStatus != 0) {
            NSAlert *alert = [NSAlert new];
            alert.messageText = L(@"Enigmo Deluxe stopped");
            alert.informativeText =
                [NSString stringWithFormat:L(@"Exit status %d"), finished.terminationStatus];
            [alert runModal];
        }
      });
    };
    NSError *error;
    self.game = task;
    if (![task launchAndReturnError:&error]) {
        self.game = nil;
        [NSApp presentError:error];
        return;
    }
    [self.window orderOut:nil];
}
@end

int main(void) {
    @autoreleasepool {
        NSApplication *application = NSApplication.sharedApplication;
        [application setActivationPolicy:NSApplicationActivationPolicyRegular];
        Launcher *delegate = [Launcher new];
        application.delegate = delegate;
        [application run];
    }
    return 0;
}

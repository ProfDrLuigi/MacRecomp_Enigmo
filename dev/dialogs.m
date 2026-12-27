#import <AppKit/AppKit.h>
#include "win32hle.h"
#include "Settings.h"
NSString *enigmo_string(NSString *key);
void enigmo_info_picture(const char *file);
#define L(key) enigmo_string(key)

static void draw_hint(NSBundle *locale, unsigned index, NSRect bounds) {
    NSString *key = [NSString stringWithFormat:@"Tutorial %u", index];
    NSString *text = [locale localizedStringForKey:key value:nil table:nil];
    NSBezierPath *background = [NSBezierPath bezierPathWithRoundedRect:bounds xRadius:6 yRadius:6];
    [[NSColor colorWithSRGBRed:0.11 green:0.07 blue:0.05 alpha:1] setFill];
    [background fill];

    NSMutableParagraphStyle *paragraph = [NSMutableParagraphStyle new];
    paragraph.alignment = NSTextAlignmentCenter;
    NSDictionary *attributes = @{
        NSFontAttributeName : [NSFont boldSystemFontOfSize:18],
        NSForegroundColorAttributeName : [NSColor colorWithSRGBRed:0.79 green:0.96 blue:0.24 alpha:1],
        NSParagraphStyleAttributeName : paragraph
    };
    NSSize size = [text sizeWithAttributes:attributes];
    NSRect line = NSMakeRect(NSMidX(bounds) - size.width / 2, NSMidY(bounds) - size.height / 2, size.width,
                             size.height);
    [text drawInRect:line withAttributes:attributes];
}

// The English instructions are part of the 1024 x 768 JPEG. Draw on the
// decoded BGRA pixels before the game splits the picture into textures.
void enigmo_picture(uint32_t spec, uint32_t picture) {
    unsigned language = MEM32(0x4f6148);
    if (!spec || !picture || !language || language >= languageCount)
        return;
    const char *path = hle_ptr(MEM32(spec + 0x104));
    if (!path)
        return;
    const char *file = strrchr(path, '\\');
    if (!file)
        return;
    file++;
    BOOL tutorial = !strcasecmp(file, "HowTo.jpg");
    if (!tutorial && strcasecmp(file, "Credits.jpg") && strcasecmp(file, "DemoQuit.jpg") &&
        strcasecmp(file, "DemoExpired.jpg"))
        return;
    uint32_t map = MEM32(picture + 4);
    if (!map || MEM32(picture + 16) != 1024 || MEM32(picture + 20) != 768)
        return;
    if ((MEM16(map + 4) & 0x3fff) != 4096 || MEM16(map + 42) != 32 || !MEM32(map))
        return;

    @autoreleasepool {
        NSString *folder = [NSBundle.mainBundle pathForResource:@(languages[language].code) ofType:@"lproj"];
        NSBundle *locale = [NSBundle bundleWithPath:folder];
        if (!locale)
            return;
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGContextRef context =
            CGBitmapContextCreate(hle_ptr(MEM32(map)), 1024, 768, 8, 4096, space,
                                  kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        CGColorSpaceRelease(space);
        if (!context)
            return;
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:context
                                                                                   flipped:NO];
        if (tutorial) {
            draw_hint(locale, 1, NSMakeRect(186, 278, 262, 40));
            draw_hint(locale, 2, NSMakeRect(154, 168, 306, 66));
            draw_hint(locale, 3, NSMakeRect(525, 59, 296, 64));
        } else {
            enigmo_info_picture(file);
        }
        [NSGraphicsContext restoreGraphicsState];
        CGContextRelease(context);
        if (getenv("ENIGMO_TRACE"))
            fprintf(stderr, "[picture] %s %s\n", file, languages[language].code);
    }
}

static void choose_file(BOOL save) {
    @autoreleasepool {
        uint32_t options = A32(0);
        if (!options)
            RET(0, 1);
        uint32_t out = MEM32(options + 28), capacity = MEM32(options + 32);
        if (!out || !capacity)
            RET(0, 1);
        NSSavePanel *panel = save ? [NSSavePanel savePanel] : [NSOpenPanel openPanel];
        if (!save)
            ((NSOpenPanel *)panel).canChooseDirectories = NO;
        uint32_t filter = MEM32(options + 12);
        const char *description = filter ? hle_ptr(filter) : NULL;
        const char *pattern = description ? description + strlen(description) + 1 : "";
        BOOL campaign = !strcmp(pattern, "*.enig");
        if (campaign || !strcmp(pattern, "*.egm")) {
            if (campaign)
                panel.title = save ? L(@"Save title") : L(@"Load title");
            else
                panel.title = save ? L(@"Save custom") : L(@"Open custom");
            char base[1024], folder[1024];
            hle_host_path_base(campaign ? "C:\\Saves" : "C:\\Levels", base, sizeof base);
            if (hle_overlay_of(base, folder, sizeof folder) >= 0) {
                NSURL *directory = [NSURL fileURLWithPath:@(folder) isDirectory:YES];
                if ([NSFileManager.defaultManager createDirectoryAtURL:directory
                                           withIntermediateDirectories:YES
                                                            attributes:nil
                                                                 error:nil])
                    panel.directoryURL = directory;
            }
        }
        if ([panel runModal] != NSModalResponseOK)
            RET(0, 1);
        const char *path = panel.URL.fileSystemRepresentation;
        if (strlen(path) + 4 > capacity)
            RET(0, 1);
        char *dest = hle_ptr(out);
        strcpy(dest, "Z:");
        strcat(dest, path);
        for (char *p = dest; *p; p++)
            if (*p == '/')
                *p = '\\';
        MEM16(options + 56) = strrchr(dest, '\\') - dest + 1;
        char *ext = strrchr(dest, '.');
        MEM16(options + 58) = ext ? ext - dest + 1 : 0;
        RET(1, 1);
    }
}
void enigmo_save_file(void) {
    choose_file(YES);
}
void enigmo_open_file(void) {
    choose_file(NO);
}

static uint32_t item(uint32_t hwnd, unsigned id) {
    return hle_call_guest(hle_resolve("GetDlgItem"), 2, (uint32_t[]){hwnd, id});
}
static void click(uint32_t hwnd, unsigned id) {
    unsigned ctrl = item(hwnd, id);
    if (ctrl)
        hle_send(ctrl, 0xf5, 0, 0);
}
static void set_text(uint32_t hwnd, unsigned id, const char *s) {
    uint32_t ctrl = item(hwnd, id);
    if (!ctrl)
        return;
    size_t n = strlen(s) + 1;
    char *buf = hle_alloc(n);
    memcpy(buf, s, n);
    hle_send(ctrl, 0xc, 0, hle_va(buf));
    memset(buf, 0, n);
    hle_free(buf);
}
static NSAlert *prompt(NSString *title, NSString *message) {
    [NSApp activate];
    NSAlert *alert = [NSAlert new];
    alert.messageText = title;
    alert.informativeText = message;
    return alert;
}
static void notify_user(NSString *title, NSString *message) {
    NSAlert *alert = prompt(title, message);
    [alert addButtonWithTitle:@"OK"];
    [alert runModal];
}
int enigmo_message(uint32_t address, uint32_t title) {
    if (title == 0x49eb00) {
        @autoreleasepool {
            NSAlert *alert = prompt(@"Enigmo Deluxe", L(@"Demo unavailable"));
            [alert addButtonWithTitle:L(@"Cancel")];
            [alert addButtonWithTitle:L(@"Buy full version")];
            return [alert runModal] == NSAlertSecondButtonReturn ? 6 : 7;
        }
    }
    NSString *message;
    switch (address) {
    case 0x4a0530:
        message = @"Incompatible custom";
        break;
    case 0x4a05a8:
        message = @"Invalid custom";
        break;
    case 0x4a04b0:
    case 0x4a04d4:
    case 0x4a04fc:
        message = @"Load custom error";
        break;
    case 0x4a0618:
    case 0x4a063c:
    case 0x4a0670:
        message = @"Save custom error";
        break;
    case 0x4a0844:
    case 0x4a0860:
    case 0x4a0888:
    case 0x4a08a0:
        message = @"Save error";
        break;
    case 0x4a08cc:
    case 0x4a08e4:
    case 0x4a08fc:
        message = @"Load error";
        break;
    case 0x4a0930:
        message = @"Incompatible save";
        break;
    default:
        return 0;
    }
    @autoreleasepool {
        notify_user(@"Enigmo Deluxe", L(message));
    }
    return 1;
}

static BOOL rejected;
static void registration(uint32_t hwnd) {
    NSAlert *alert = prompt(L(@"Register Enigmo Deluxe"),
                            L(@"Enter your registration details to activate the full game."));
    [alert addButtonWithTitle:L(@"Register")];
    [alert addButtonWithTitle:L(@"Play Demo")];
    [alert addButtonWithTitle:L(@"Quit")];
    NSView *body = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 402, 124)];
    NSArray *labels = @[ L(@"Name"), L(@"Serial number"), L(@"Number of Copies") ];
    NSMutableArray<NSTextField *> *fields = [NSMutableArray array];
    for (int i = 0; i < 3; i++) {
        int y = 88 - i * 38;
        NSTextField *label = [NSTextField labelWithString:labels[i]];
        label.frame = NSMakeRect(0, y, 175, 22);
        [body addSubview:label];
        NSTextField *field = i == 1 ? [NSSecureTextField new] : [NSTextField new];
        field.frame = NSMakeRect(182, y, 220, 24);
        [body addSubview:field];
        [fields addObject:field];
    }
    alert.accessoryView = body;
    [alert layout];
    [alert.window makeFirstResponder:fields[0]];
    do {
        rejected = NO;
        NSModalResponse response = [alert runModal];
        if (response == NSAlertSecondButtonReturn) {
            click(hwnd, 1024);
            return;
        }
        if (response != NSAlertFirstButtonReturn)
            exit(0);
        const int IDs[] = {1028, 1023, 1029};
        for (int i = 0; i < 3; i++) {
            NSString *value = [fields[i].stringValue
                stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
            NSData *bytes = [value dataUsingEncoding:NSWindowsCP1252StringEncoding];
            if (!bytes.length || bytes.length > 100) {
                notify_user(L(@"Check your details"), L(@"Please complete all three fields."));
                rejected = YES;
                break;
            }
            NSMutableData *text = [bytes mutableCopy];
            [text increaseLengthBy:1];
            set_text(hwnd, IDs[i], text.bytes);
        }
        if (!rejected)
            click(hwnd, 1);
    } while (rejected);
}
// Enigmo ends the dialog and reconstructs it after a language or rotation
// change. Finish any remaining selection in that internal pass.
static BOOL finishingPreferences;
static int pendingRotation = -1;

static void finish_preferences(uint32_t hwnd) {
    if (pendingRotation >= 0) {
        int rotation = pendingRotation;
        pendingRotation = -1;
        finishingPreferences = YES;
        click(hwnd, 1002 + rotation);
        return;
    }
    finishingPreferences = NO;
    click(hwnd, 1);
}

static void preferences(uint32_t hwnd) {
    if (finishingPreferences) {
        finish_preferences(hwnd);
        return;
    }
    NSAlert *alert = prompt(L(@"Preferences"), @"Enigmo Deluxe");
    [alert addButtonWithTitle:@"OK"];
    [alert addButtonWithTitle:L(@"Cancel")];
    [alert addButtonWithTitle:L(@"Clear high scores")];
    NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 190)];
    NSArray *labels = @[ L(@"Edge scrolling"), L(@"Start level zoomed out"), L(@"Kiddie mode") ];
    unsigned ids[] = {1000, 1001, 1004};
    NSMutableArray<NSButton *> *checks = [NSMutableArray array];
    for (int i = 0; i < 3; i++) {
        NSButton *btn = [NSButton checkboxWithTitle:labels[i] target:nil action:nil];
        btn.frame = NSMakeRect(0, 155 - 30 * i, 320, 24);
        btn.state = hle_send(item(hwnd, ids[i]), 0xf0, 0, 0) ? NSControlStateValueOn : NSControlStateValueOff;
        [checks addObject:btn];
        [view addSubview:btn];
    }
    NSPopUpButton *rotation = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 49, 310, 28) pullsDown:NO];
    [rotation addItemsWithTitles:@[ L(@"Intuitive rotations"), L(@"Precision rotations") ]];
    int originalRotation = hle_send(item(hwnd, 1003), 0xf0, 0, 0) ? 1 : 0;
    [rotation selectItemAtIndex:originalRotation];
    [view addSubview:rotation];
    NSPopUpButton *language = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 9, 310, 28) pullsDown:NO];
    for (unsigned i = 0; i < languageCount; i++)
        [language addItemWithTitle:@(languages[i].name)];
    unsigned originalLanguage = MEM32(0x4f6148);
    for (unsigned i = 0; i < languageCount; i++)
        if (hle_send(item(hwnd, languages[i].radio), 0xf0, 0, 0))
            originalLanguage = i;
    [language selectItemAtIndex:originalLanguage];
    [view addSubview:language];
    alert.accessoryView = view;
    NSModalResponse choice = [alert runModal];
    if (choice == NSAlertThirdButtonReturn) {
        NSAlert *confirm = prompt(L(@"Clear high scores?"), L(@"This clears all local high scores."));
        [confirm addButtonWithTitle:L(@"Cancel")];
        [confirm addButtonWithTitle:L(@"Clear")];
        if ([confirm runModal] == NSAlertSecondButtonReturn)
            click(hwnd, 1005);
    }
    if (choice == NSAlertFirstButtonReturn) {
        for (int i = 0; i < 3; i++) {
            uint32_t button = item(hwnd, ids[i]);
            if (!!hle_send(button, 0xf0, 0, 0) != (checks[i].state == NSControlStateValueOn))
                click(hwnd, ids[i]);
        }
        if (rotation.indexOfSelectedItem != originalRotation)
            pendingRotation = (int)rotation.indexOfSelectedItem;
        unsigned selected = (unsigned)language.indexOfSelectedItem;
        if (selected < languageCount && selected != originalLanguage) {
            finishingPreferences = YES;
            click(hwnd, languages[selected].radio);
            if (MEM32(0x4f6148) == selected && NSBundle.mainBundle.bundleIdentifier) {
                NSUserDefaults *settings = NSUserDefaults.standardUserDefaults;
                [settings setObject:@(languages[selected].code) forKey:@"GameLanguage"];
                [settings synchronize];
            }
            return;
        }
    }
    finish_preferences(hwnd);
}
static void video_settings(uint32_t hwnd) {
    uint32_t combo = item(hwnd, 1013);
    unsigned count = hle_send(combo, 0x146, 0, 0);
    unsigned mode = renderMode();
    if (mode >= gameModeCount)
        mode = gameModeCount - 1;
    if (mode < count) {
        hle_send(combo, 0x14e, mode, 0);
        hle_send(hwnd, 0x111, 1013 | (1 << 16), combo);
    }
    if (!hle_send(item(hwnd, 1014), 0xf0, 0, 0))
        click(hwnd, 1014);
    click(hwnd, 1);
}
void enigmo_dialog(uint32_t hwnd, uint32_t id) {
    if (getenv("ENIGMO_TRACE"))
        fprintf(stderr, "[dialog] %u hwnd=%x\n", id, hwnd);
    @autoreleasepool {
        if (id == 140 || (id >= 147 && id <= 152))
            video_settings(hwnd);
        else if (id == 144 || (id >= 153 && id <= 158))
            registration(hwnd);
        else if (id == 200) {
            notify_user(L(@"Full version activated"), L(@"Your registration is saved."));
            click(hwnd, 1);
        } else if (id == 201) {
            rejected = YES;
            notify_user(L(@"Registration failed"),
                        L(@"Check your name, serial number and number of copies."));
            click(hwnd, 1);
        } else if (id == 139 || (id >= 165 && id <= 170))
            preferences(hwnd);
        else if (id == 138 || (id >= 171 && id <= 176)) {
            notify_user(L(@"Controls"), L(@"F1  Preferences\nOption + mouse  Zoom\nRight mouse button  "
                                          @"Pan\nControl + drag  Snap to grid\nDelete  Remove part"));
            click(hwnd, 1);
        }
    }
}

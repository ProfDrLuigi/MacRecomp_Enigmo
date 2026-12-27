#pragma once
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned width, height;
} EnigmoSize;

static const EnigmoSize renderModes[] = {{640, 480},   {800, 600},   {1024, 768},  {1152, 864},  {1280, 960},
                                         {1600, 1200}, {1920, 1440}, {2560, 1920}, {3200, 2400}, {3840, 2880},
                                         {5120, 3840}, {6144, 4608}, {7680, 4320}, {7680, 5760}};
enum { gameModeCount = 8, renderModeCount = sizeof(renderModes) / sizeof(renderModes[0]) };
static inline unsigned renderMode(void) {
    const char *value = getenv("ENIGMO_MODE");
    unsigned index = value ? (unsigned)strtoul(value, NULL, 10) : 4;
    return index < renderModeCount ? index : 4;
}

// The original game's preferences and language radio buttons use this order.
typedef struct {
    const char *code, *name, *lcid;
} GameLanguage;
static const GameLanguage languages[] = {{"en", "English", "0409"},   {"fr", "Français", "040c"},
                                         {"de", "Deutsch", "0407"},   {"es", "Español", "040a"},
                                         {"it", "Italiano", "0410"},  {"sv", "Svenska", "041d"},
                                         {"nl", "Nederlands", "0413"}};
enum { languageCount = sizeof(languages) / sizeof(languages[0]) };
static inline unsigned languageIndex(const char *code) {
    for (unsigned i = 0; i < languageCount; i++)
        if (code && !strcmp(code, languages[i].code))
            return i;
    return 0;
}
static inline unsigned gameLanguage(void) {
    return languageIndex(getenv("ENIGMO_LANGUAGE"));
}

#include "win32hle.h"
#include "Settings.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void user_locale(void) {
    RET((unsigned)strtoul(languages[gameLanguage()].lcid, NULL, 16), 0);
}
static void locale_info(void) {
    if (A32(1) != 1) {
        RET(0, 4);
    }
    const char *lcid = languages[gameLanguage()].lcid;
    if (!A32(3))
        RET(5, 4);
    if (A32(3) < 5 || !A32(2))
        RET(0, 4);
    snprintf(APTR(2), A32(3), "%04x", (unsigned)strtoul(lcid, NULL, 16) & 65535u);
    RET(5, 4);
}
static void fatal_exit(void) {
    exit((int)A32(0));
}
static void code_page(void) {
    RET(1252, 0);
}
static void no_debugger(void) {
    RET(0, 0);
}
static void expand_variables(void) {
    char text[1024];
    const char *s = ASTR(0);
    size_t i = 0;
    while (*s && i < sizeof text - 1) {
        const char *v = NULL;
        if (!strncasecmp(s, "%APPDATA%", 9)) {
            v = "C:\\AppData";
            s += 9;
        } else if (!strncasecmp(s, "%USERPROFILE%", 13)) {
            v = "C:\\Users\\Player";
            s += 13;
        } else if (!strncasecmp(s, "%TEMP%", 6)) {
            v = "C:\\Temp";
            s += 6;
        }
        if (v) {
            size_t k = strlen(v);
            if (i + k >= sizeof text)
                break;
            memcpy(text + i, v, k);
            i += k;
        } else
            text[i++] = *s++;
    }
    text[i] = 0;
    if (A32(1) && A32(2) > i)
        memcpy(APTR(1), text, i + 1);
    RET(i + 1, 3);
}
static void write_console(void) {
    if (A32(3))
        MEM32(A32(3)) = A32(2);
    RET(1, 5);
}
static void search_path(void) {
    const char *file = ASTR(1);
    char path[512], host[1024];
    if (!file)
        RET(0, 6);
    snprintf(path, sizeof path, "C:\\%s%s", file, (!strchr(file, '.') && A32(2)) ? ASTR(2) : "");
    if (!hle_host_path(path, host, sizeof host))
        RET(0, 6);
    unsigned n = (unsigned)strlen(path);
    if (n >= A32(3))
        RET(n + 1, 6);
    memcpy(APTR(4), path, n + 1);
    if (A32(5))
        MEM32(A32(5)) = A32(4) + 3;
    RET(n, 6);
}
// The local profile is owned by the current macOS user. There is no NT ACL provider.
static void security_set(void) {
    RET(50, 7);
}
static void security_get(void) {
    RET(50, 8);
}
static void acl(void) {
    RET(50, 4);
}
static void alloc_sid(void) {
    RET(0, 11);
}
static void free_sid(void) {
    RET(0, 1);
}
static void folder(void) {
    const char *path = "C:\\Documents";
    switch (A32(2) & 255) {
    case 0x1a:
        path = "C:\\AppData";
        break;
    case 0x1c:
        path = "C:\\LocalAppData";
        break;
    case 0x23:
        path = "C:\\ProgramData";
        break;
    }
    if (!A32(1))
        RET(0, 4);
    strcpy(APTR(1), path);
    RET(1, 4);
}
static void draw_wide(void) {
    uint32_t src = A32(1);
    int n = (int)A32(2);
    if (!src)
        RET(0, 5);
    unsigned count = 0;
    while (count < 4096 && (n < 0 || count < (unsigned)n) && MEM16(src + count * 2))
        count++;
    uint32_t scratch = hle_scratch_mark(), str = hle_scratch(count + 1);
    for (unsigned i = 0; i < count; i++)
        MEM8(str + i) = (uint8_t)MEM16(src + 2 * i);
    MEM8(str + count) = 0;
    uint32_t args[] = {A32(0), str, count, A32(3), A32(4)};
    uint32_t result = hle_call_guest(hle_resolve("DrawTextA"), 5, args);
    hle_scratch_release(scratch);
    RET(result, 5);
}
// MCIWndCreateA is called through the game's cdecl VFW import.
static void no_video(void) {
    RET(0, 0);
}
static void no_network(void) {
    if (A32(0))
        MEM32(A32(0)) = 0;
    RET(0, 2);
}
static void no_internet(void) {
    RET(0, 5);
}
static void no_url(void) {
    RET(0, 6);
}
static void no_read(void) {
    if (A32(3))
        MEM32(A32(3)) = 0;
    RET(0, 4);
}
static void no_available(void) {
    if (A32(1))
        MEM32(A32(1)) = 0;
    RET(0, 4);
}
static void no_close(void) {
    RET(0, 1);
}
static void socket_start(void) {
    RET(10091, 2);
}
static void socket_close(void) {
    RET(0, 0);
}

static void create_draw_extended(void) {
    if (!A32(1) || !A32(2) || MEM32(A32(2)) != 0x15e65ec0u)
        RET(0x80004002u, 4);
    uint32_t temporary = hle_scratch_mark(), out = hle_scratch(4);
    uint32_t create[] = {A32(0), out, A32(3)};
    uint32_t result = hle_call_guest(hle_resolve("DirectDrawCreate"), 3, create);
    if (!result) {
        uint32_t object = MEM32(out), table = MEM32(object);
        uint32_t query[] = {object, hle_scratch(16), A32(1)};
        MEM32(query[1]) = 0x9c59509au;
        result = hle_call_guest(MEM32(table), 3, query);
        hle_call_guest(MEM32(table + 8), 1, &object);
    }
    hle_scratch_release(temporary);
    RET(result, 4);
}
static void input8(void) {
    uint32_t args[] = {A32(0), A32(1), A32(3), A32(4)};
    uint32_t result = hle_call_guest(hle_resolve("DirectInputCreateA"), 4, args);
    RET(result, 5);
}
static void sound_device_id(void) {
    if (!A32(0) || !A32(1))
        RET(0x80070057u, 2);
    memcpy(APTR(1), APTR(0), 16);
    RET(0, 2);
}
extern void enigmo_open_file(void);
extern void enigmo_save_file(void);
extern void enigmo_enum_modes(void);
const win32hle_shim enigmo_apis[] = {{"GetUserDefaultLCID", user_locale},
                                     {"GetLocaleInfoA", locale_info},
                                     {"DirectDrawCreateEx", create_draw_extended},
                                     {"DirectInput8Create", input8},
                                     {"GetDeviceID", sound_device_id},
                                     {"FatalExit", fatal_exit},
                                     {"GetConsoleCP", code_page},
                                     {"GetConsoleOutputCP", code_page},
                                     {"IsDebuggerPresent", no_debugger},
                                     {"ExpandEnvironmentStringsA", expand_variables},
                                     {"WriteConsoleW", write_console},
                                     {"SearchPathA", search_path},
                                     {"SetSecurityInfo", security_set},
                                     {"GetSecurityInfo", security_get},
                                     {"SetEntriesInAclA", acl},
                                     {"AllocateAndInitializeSid", alloc_sid},
                                     {"FreeSid", free_sid},
                                     {"SHGetSpecialFolderPathA", folder},
                                     {"DrawTextW", draw_wide},
                                     {"MCIWndCreateA", no_video},
                                     {"GetOpenFileNameA", enigmo_open_file},
                                     {"GetSaveFileNameA", enigmo_save_file},
                                     {"EnumDisplaySettingsA", enigmo_enum_modes},
                                     {"InternetGetConnectedState", no_network},
                                     {"InternetOpenA", no_internet},
                                     {"InternetOpenUrlA", no_url},
                                     {"InternetReadFile", no_read},
                                     {"InternetQueryDataAvailable", no_available},
                                     {"InternetCloseHandle", no_close},
                                     {"ws2_32.dll#115", socket_start},
                                     {"ws2_32.dll#116", socket_close},
                                     {NULL, NULL}};

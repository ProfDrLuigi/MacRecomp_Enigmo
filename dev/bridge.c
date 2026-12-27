#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <execinfo.h>
#include <CommonCrypto/CommonDigest.h>
#include "win32hle.h"
#include "host.h"
#include "Settings.h"
extern void configureDisplay(void);
// ABI shared with the PE32 compiler. Keep its macros separate from the Win32 host.
typedef struct Cpu {
    uint32_t eax, ecx, edx, ebx, esp, ebp, esi, edi, fs_base;
    double st[8];
    uint32_t top;
    uint16_t sw, cw;
    uint64_t mm[8];
    uint32_t df, mxcsr, abi_skip, eflags_ext, eflags, xmm[8][4];
} Cpu;
#define M32(addr) (*(uint32_t *)(G + (uint32_t)(addr)))

extern const win32hle_shim enigmo_apis[], enigmo_graphics[], enigmo_sound[];
extern void enigmo_configure_screen(void);
extern const uint32_t guest_func_addr[];
extern void (*const guest_func_ptr[])(Cpu *);
extern const unsigned guest_func_count;
uint8_t *G;
static _Thread_local Cpu *active;
static _Thread_local uint32_t lastTarget, lastCaller;
static int trace;
void enigmo_dialog(uint32_t hwnd, uint32_t id);
static void save(Cpu *c) {
    c->eax = g_eax;
    c->ebx = g_ebx;
    c->ecx = g_ecx;
    c->edx = g_edx;
    c->esi = g_esi;
    c->edi = g_edi;
    c->ebp = g_ebp;
    c->esp = g_esp;
    c->fs_base = g_fs_base;
    c->cw = g_fpu_cw;
    c->mxcsr = g_mxcsr;
    c->top = (-g_fp_top) & 7;
    for (int i = 0; i < 8; i++)
        c->st[(c->top + i) & 7] = g_st[i];
    memcpy(c->xmm, g_xmm, sizeof c->xmm);
    memcpy(c->mm, g_mm, sizeof c->mm);
}
static void restore(const Cpu *c) {
    g_eax = c->eax;
    g_ebx = c->ebx;
    g_ecx = c->ecx;
    g_edx = c->edx;
    g_esi = c->esi;
    g_edi = c->edi;
    g_ebp = c->ebp;
    g_esp = c->esp;
    g_fs_base = c->fs_base;
    g_fpu_cw = c->cw;
    g_mxcsr = c->mxcsr;
    g_fp_top = -(int)c->top;
    for (int i = 0; i < 8; i++)
        g_st[i] = c->st[(c->top + i) & 7];
    memcpy(g_xmm, c->xmm, sizeof c->xmm);
    memcpy(g_mm, c->mm, sizeof c->mm);
}

void enigmo_enter(void (*body)(Cpu *)) {
    Cpu cpu = {0};
    Cpu *parent = active;
    if (parent)
        cpu = *parent;
    save(&cpu);
    active = &cpu;
    body(&cpu);
    restore(&cpu);
    active = parent;
}

void dispatch(Cpu *c, uint32_t address) {
    lastTarget = address;
    lastCaller = M32(c->esp);
    unsigned first = 0, end = guest_func_count;
    while (first < end) {
        unsigned index = first + (end - first) / 2;
        uint32_t addr = guest_func_addr[index];
        if (addr == address) {
            guest_func_ptr[index](c);
            return;
        }
        if (addr < address)
            first = index + 1;
        else
            end = index;
    }
    restore(c);
    recomp_func_t shim = recomp_lookup_import(address);
    if (!shim)
        hle_fatal("Unresolved target %08x, caller %08x", address, lastCaller);
    if (trace && (getenv("ENIGMO_TRACE_ALL") || !strncmp(hle_name(address), "MessageBox", 10)))
        fprintf(stderr, "[api] %s caller=%08x esp=%08x\n", hle_name(address), lastCaller, c->esp);
    Cpu *parent = active;
    active = c;
    shim();
    active = parent;
    save(c);
}

void host_import(Cpu *c, uint32_t slot) {
    dispatch(c, M32(slot));
}
uint64_t host_ticks(void) {
    return hle_ticks();
}
void host_cpuid(Cpu *c) {
    uint32_t leaf = c->eax;
    c->eax = c->ebx = c->ecx = c->edx = 0;
    if (leaf == 0) {
        c->eax = 1;
        c->ebx = 0x756e6547;
        c->edx = 0x49656e69;
        c->ecx = 0x6c65746e;
    } else if (leaf == 1) {
        c->eax = 0x633;
        c->edx = 0x0080fbff;
    }
}
void untranslated(Cpu *c, uint32_t a) {
    hle_fatal("Unsupported instruction %08x (caller %08x)", a, M32(c->esp));
}
void bad_jump(Cpu *c, uint32_t a) {
    hle_fatal("Bad jump %08x (caller %08x)", a, M32(c->esp));
}
void guest_divide_error(Cpu *c, uint32_t a) {
    hle_fatal("Division exception at %08x", a);
}
void guest_breakpoint(Cpu *c, uint32_t a) {
    hle_fatal("Breakpoint at %08x", a);
}

static void fault(int signal_number, siginfo_t *info, void *ctx) {
    (void)ctx;
    dprintf(2, "[fault] signal=%d addr=%p base=%p target=%08x caller=%08x\n", signal_number, info->si_addr, G,
            lastTarget, lastCaller);
    void *stack[32];
    int count = backtrace(stack, 32);
    backtrace_symbols_fd(stack, count, 2);
    _exit(128 + signal_number);
}

static int verify(const char *file) {
    FILE *f = fopen(file, "rb");
    if (!f)
        return 0;
    CC_SHA256_CTX hash;
    CC_SHA256_Init(&hash);
    unsigned char buf[16384], digest[CC_SHA256_DIGEST_LENGTH];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        CC_SHA256_Update(&hash, buf, (CC_LONG)n);
    int ok = !ferror(f);
    fclose(f);
    CC_SHA256_Final(digest, &hash);
    char hex[65] = {0};
    for (unsigned i = 0; i < sizeof digest; i++)
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    return ok && !strcmp(hex, "d9b6040a51c813144b3d9560ba6bf658286fe3cec42c6eb170733a8bdc1fe0f4");
}

// Enigmo 2.05 reads the saved language after its locale defaults. Update the
// in-memory setting before it builds any localized dialogs or menus.
void enigmo_apply_language(void) {
    if (getenv("ENIGMO_LANGUAGE")) {
        MEM32(0x4f6148) = gameLanguage();
        if (trace)
            fprintf(stderr, "[language] %s\n", languages[gameLanguage()].code);
    }
}

int main(int argc, char **argv) {
    if (argc != 3 || argv[1][0] != '/' || argv[2][0] != '/')
        return 64;
    if (chdir(argv[1]) || !verify("Enigmo Deluxe.exe"))
        return 65;
    hle_set_drive('C', argv[1]);
    hle_set_overlay(argv[1], argv[2]);
    hle_set_command_line("\"C:\\Enigmo Deluxe.exe\"");
    hle_mem_init();
    G = (uint8_t *)g_mem_base;
    win32hle_register(enigmo_apis);
    win32hle_register(enigmo_graphics);
    win32hle_register(enigmo_sound);
    recomp_host_init();
    trace = getenv("ENIGMO_TRACE") != NULL;
    if (getenv("ENIGMO_FAULT_TRACE")) {
        struct sigaction sa = {0};
        sa.sa_sigaction = fault;
        sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGBUS, &sa, NULL);
        sigaction(SIGSEGV, &sa, NULL);
        sigaction(SIGABRT, &sa, NULL);
    }
    if (recomp_host_boot("Enigmo Deluxe.exe"))
        return 66;
    if (getenv("ENIGMO_AUDIT"))
        return 0;
    configureDisplay();
    if (hle_screen_open("Enigmo Deluxe", getenv("ENIGMO_FULLSCREEN") != NULL, 0))
        return 70;
    enigmo_configure_screen();
    hle_dialog_hook = enigmo_dialog;
    hle_mark_main_thread();
    return (int)recomp_host_run();
}

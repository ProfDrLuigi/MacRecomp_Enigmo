#include "win32hle.h"
#include "metal.h"
#include "Settings.h"
extern void sizeWindow(int width, int height);
#include <SDL2/SDL.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static EnigmoSize display = {1280, 960};
void enigmo_enum_modes(void) {
    uint32_t n = A32(1), out = A32(2);
    if (!out || (n >= gameModeCount && n != ~0u && n != ~1u))
        RET(0, 3);
    EnigmoSize m = n < gameModeCount ? renderModes[n] : display;
    MEM32(out + 40) = 0x5c0000;
    MEM32(out + 104) = 32;
    MEM32(out + 108) = m.width;
    MEM32(out + 112) = m.height;
    MEM32(out + 120) = 60;
    RET(1, 3);
}
void enigmo_configure_screen(void) {
    unsigned mode = renderMode();
    display = renderModes[mode < gameModeCount ? mode : gameModeCount - 1];
    hle_screen_confine(0);
    hle_set_screen_size(display.width, display.height);
    sizeWindow(display.width, display.height);
}

static uint32_t d3d, device;
#define INVALID 0x8876086cu
#define NOTAVAILABLE 0x8876086au
#define UNKNOWN(prefix)                                                                                      \
    {prefix ".QueryInterface", hle_com_QueryInterface}, {prefix ".AddRef", hle_com_AddRef}, {                \
        prefix ".Release", hle_com_Release                                                                   \
    }
static void adapter_count(void) {
    RET(1, 1);
}
static void adapter_identifier(void) {
    uint32_t out = A32(3);
    if (A32(1) || !out)
        RET(INVALID, 4);
    memset(APTR(3), 0, 1068);
    strcpy(APTR(3), "PCNative");
    strcpy(hle_ptr(out + 512), "Apple Metal");
    MEM32(out + 1028) = 0x0006000e;
    MEM32(out + 1032) = 0x106b;
    RET(0, 4);
}
static void count_modes(void) {
    RET(A32(1) ? 0 : gameModeCount, 2);
}
static void set_mode(uint32_t addr, EnigmoSize m) {
    MEM32(addr) = m.width;
    MEM32(addr + 4) = m.height;
    MEM32(addr + 8) = 60;
    MEM32(addr + 12) = 22;
}
static void enum_modes(void) {
    if (A32(1) || A32(2) >= gameModeCount || !A32(3))
        RET(INVALID, 4);
    set_mode(A32(3), renderModes[A32(2)]);
    RET(0, 4);
}
static void current_mode(void) {
    if (A32(1) || !A32(2))
        RET(INVALID, 3);
    set_mode(A32(2), display);
    RET(0, 3);
}
static void check_type(void) {
    RET(A32(1) || A32(2) != 1 ? NOTAVAILABLE : 0, 6);
}
static void check_format(void) {
    uint32_t fmt = A32(6);
    int ok = (fmt >= 20 && fmt <= 26) || fmt == 28 || fmt == 50 || fmt == 51 || fmt == 70 || fmt == 75 ||
             fmt == 77 || fmt == 80 || fmt == 81;
    RET(ok ? 0 : NOTAVAILABLE, 7);
}
static void check_sample(void) {
    RET(A32(5) ? NOTAVAILABLE : 0, 6);
}
static void check_depth(void) {
    RET(A32(5) == 75 || A32(5) == 80 || A32(5) == 77 ? 0 : NOTAVAILABLE, 6);
}
static void caps(uint32_t p) {
    uint32_t *c = hle_ptr(p);
    memset(c, 0, 212);
    c[0] = 1;
    c[5] = 0x80000001;
    c[7] = 0x19ff0;
    c[8] = 0x1fcc;
    c[9] = 0x01000010;
    c[10] = c[13] = 255;
    c[11] = c[12] = 0x1fff;
    c[14] = 0x80008;
    c[15] = 5;
    c[16] = 0x03030700;
    c[19] = 31;
    c[21] = 31;
    c[22] = c[23] = 4096;
    c[25] = 8192;
    c[26] = 4096;
    c[27] = 1;
    c[28] = 0x4f000000;
    c[34] = 255;
    c[35] = 8;
    c[36] = 0x1ffffff;
    c[37] = 4;
    c[38] = 4;
    c[39] = 9;
    c[40] = 8;
    c[44] = 0x3f800000;
    c[45] = 1048575;
    c[46] = 1048575;
    c[47] = 8;
    c[48] = 256;
}
static void adapter_caps(void) {
    if (!A32(3))
        RET(INVALID, 4);
    caps(A32(3));
    RET(0, 4);
}
static void monitor(void) {
    RET(1, 2);
}
static void unsupported(void) {
    hle_fatal("Unsupported D3D8 method %s", g_cur_import);
}
static void ok1(void) {
    RET(0, 1);
}
static void ok2(void) {
    RET(0, 2);
}
static void ok3(void) {
    RET(0, 3);
}
static unsigned create_params[4];
static void get_parameters(void) {
    memcpy(APTR(1), create_params, sizeof create_params);
    RET(0, 2);
}
static void get_direct3d(void) {
    MEM32(A32(1)) = d3d;
    MEM32(d3d + 4)++;
    RET(0, 2);
}
static void dev_caps(void) {
    caps(A32(1));
    RET(0, 2);
}
static void dev_mode(void) {
    set_mode(A32(1), display);
    RET(0, 2);
}
static void available(void) {
    RET(512 * 1024 * 1024, 1);
}
static uint32_t rs[256], ts[8][32], tex[8], format, vertices, stride, index_buffer, base_index;
static float matrices[260][16], mat[17], lights[8][26];
static unsigned enabled[8], view[6];
static void get_render_state(void) {
    if (A32(1) >= 256)
        RET(INVALID, 3);
    MEM32(A32(2)) = rs[A32(1)];
    RET(0, 3);
}
static void get_stage_state(void) {
    if (A32(1) >= 8 || A32(2) >= 32)
        RET(INVALID, 4);
    MEM32(A32(3)) = ts[A32(1)][A32(2)];
    RET(0, 4);
}
static void get_transform(void) {
    if (A32(1) >= 260)
        RET(INVALID, 3);
    memcpy(APTR(2), matrices[A32(1)], 64);
    RET(0, 3);
}
static void get_view(void) {
    memcpy(APTR(1), view, sizeof view);
    RET(0, 2);
}
static void get_material(void) {
    memcpy(APTR(1), mat, sizeof mat);
    RET(0, 2);
}
static void get_light(void) {
    if (A32(1) >= 8)
        RET(INVALID, 3);
    memcpy(APTR(2), lights[A32(1)], sizeof lights[0]);
    RET(0, 3);
}
static void get_enabled(void) {
    if (A32(1) >= 8)
        RET(INVALID, 3);
    MEM32(A32(2)) = enabled[A32(1)];
    RET(0, 3);
}
static void get_texture(void) {
    if (A32(1) >= 8)
        RET(INVALID, 3);
    uint32_t t = tex[A32(1)];
    if (t)
        MEM32(t + 4)++;
    MEM32(A32(2)) = t;
    RET(0, 3);
}
static void get_fvf(void) {
    MEM32(A32(1)) = format;
    RET(0, 2);
}
static void render_state(void) {
    if (getenv("ENIGMO_TRACE_ALL"))
        fprintf(stderr, "[rs] %d %x\n", A32(1), A32(2));
    if (A32(1) < 256)
        rs[A32(1)] = A32(2);
    RET(0, 3);
}
static void stage_state(void) {
    if (getenv("ENIGMO_TRACE_ALL"))
        fprintf(stderr, "[ts] %d %d %x\n", A32(1), A32(2), A32(3));
    if (A32(1) < 8 && A32(2) < 32)
        ts[A32(1)][A32(2)] = A32(3);
    RET(0, 4);
}
static void transform(void) {
    if (A32(1) < 260)
        memcpy(matrices[A32(1)], APTR(2), 64);
    RET(0, 3);
}
static void viewport(void) {
    memcpy(view, APTR(1), sizeof view);
    RET(0, 2);
}
static void material(void) {
    memcpy(mat, APTR(1), sizeof mat);
    RET(0, 2);
}
static void light(void) {
    if (A32(1) < 8)
        memcpy(lights[A32(1)], APTR(2), sizeof lights[0]);
    RET(0, 3);
}
static void light_enable(void) {
    if (A32(1) < 8)
        enabled[A32(1)] = A32(2);
    RET(0, 3);
}
static void fvf(void) {
    format = A32(1);
    RET(0, 2);
}
static void texture(void) {
    if (A32(1) < 8)
        tex[A32(1)] = A32(2);
    RET(0, 3);
}
static void stream(void) {
    vertices = A32(2);
    stride = A32(3);
    RET(0, 4);
}
static void indices(void) {
    index_buffer = A32(1);
    base_index = A32(2);
    RET(0, 3);
}
typedef struct {
    uint32_t vt, refs, mem, size, width, height, pitch, format, levels, usage, pool;
    unsigned dirty, parent, level;
    unsigned textSprite, language;
    void *native;
} Resource;
static Resource *resource(uint32_t addr) {
    return addr ? hle_ptr(addr) : NULL;
}

// Enigmo's texture ID indexes the OpenGL compatibility table. Tag the
// native texture so a language change can redraw it from the original pixels.
void enigmo_sprite_texture(unsigned index, unsigned texture) {
    if (texture >= 512 || !((index >= 9 && index <= 14) || (index >= 19 && index <= 21) || index == 24))
        return;
    Resource *r = resource(MEM32(0x4e3400 + texture * 44));
    if (r)
        r->textSprite = index;
}

static void release_resource(void) {
    Resource *r = APTR(0);
    uint32_t refs = --r->refs;
    if (!refs) {
        if (r->native)
            metal_drop(r->native);
        if (r->parent) {
            Resource *t = resource(r->parent);
            t->dirty = 1;
            if (!--t->refs) {
                if (t->native)
                    metal_drop(t->native);
                hle_free(hle_ptr(t->mem));
                hle_com_free(r->parent);
            }
        } else
            hle_free(hle_ptr(r->mem));
        hle_com_free(A32(0));
    }
    RET(refs, 1);
}
#define RESOURCE(prefix)                                                                                     \
    {prefix ".QueryInterface", hle_com_QueryInterface}, {prefix ".AddRef", hle_com_AddRef},                  \
        {prefix ".Release", release_resource}, {prefix ".GetDevice", get_device},                            \
        {prefix ".SetPrivateData", unsupported}, {prefix ".GetPrivateData", unsupported}, {                  \
        prefix ".FreePrivateData", unsupported                                                               \
    }
#define MANAGED(prefix)                                                                                      \
    RESOURCE(prefix), {prefix ".SetPriority", ok2}, {prefix ".GetPriority", ok1}, {prefix ".PreLoad", ok1},  \
    {                                                                                                        \
        prefix ".GetType", get_type                                                                          \
    }
static void get_device(void) {
    MEM32(A32(1)) = device;
    MEM32(device + 4)++;
    RET(0, 2);
}
static void get_type(void) {
    Resource *r = APTR(0);
    RET(r->width ? 3 : r->format == 101 || r->format == 102 ? 7 : 6, 1);
}
static void lock_buffer(void) {
    Resource *r = APTR(0);
    unsigned start = A32(1), len = A32(2);
    if (start > r->size || len > r->size - start || !A32(3))
        RET(INVALID, 5);
    MEM32(A32(3)) = r->mem + start;
    RET(0, 5);
}
static void make_buffer(void) {
    static const win32hle_shim api[] = {MANAGED("Buffer8"),
                                        {"Buffer8.Lock", lock_buffer},
                                        {"Buffer8.Unlock", ok1},
                                        {"Buffer8.GetDesc", unsupported},
                                        {NULL, NULL}};
    static uint32_t vt;
    if (!vt)
        vt = hle_com_vtable(api);
    unsigned size = A32(1);
    if (!size || size > 64 * 1024 * 1024 || !A32(5))
        RET(INVALID, 6);
    uint32_t addr = hle_com_new(vt, sizeof(Resource));
    Resource *r = resource(addr);
    r->mem = hle_va(hle_alloc(size));
    r->size = size;
    r->format = A32(3);
    r->usage = A32(2);
    r->pool = A32(4);
    MEM32(A32(5)) = addr;
    RET(0, 6);
}
static void get_levels(void) {
    RET(((Resource *)APTR(0))->levels, 1);
}
static void describe(Resource *r, uint32_t level, uint32_t out) {
    unsigned w = r->width >> level, h = r->height >> level;
    if (!w)
        w = 1;
    if (!h)
        h = 1;
    uint32_t desc[] = {r->format, 1, r->usage, r->pool, w * h * r->pitch / r->width, 0, w, h};
    memcpy(hle_ptr(out), desc, sizeof desc);
}
static void level_desc(void) {
    describe(APTR(0), A32(1), A32(2));
    RET(0, 3);
}
static void surface_desc(void) {
    describe(APTR(0), 0, A32(1));
    RET(0, 2);
}
static void lock_image(int texture) {
    Resource *r = APTR(0);
    unsigned level = texture ? A32(1) : 0, out = A32(1 + texture);
    if (level >= r->levels || !out)
        RET(INVALID, texture + 4);
    unsigned w = r->width, h = r->height, offset = 0, bpp = r->pitch / r->width;
    for (unsigned i = 0; i < level; i++) {
        offset += w * h * bpp;
        if (w > 1)
            w /= 2;
        if (h > 1)
            h /= 2;
    }
    if (A32(2 + texture)) {
        int *rect = APTR(2 + texture);
        if (rect[0] < 0 || rect[1] < 0 || rect[2] > (int)w || rect[3] > (int)h || rect[0] >= rect[2] ||
            rect[1] >= rect[3])
            RET(INVALID, texture + 4);
        offset += (rect[1] * w + rect[0]) * bpp;
    }
    MEM32(out) = w * bpp;
    MEM32(out + 4) = r->mem + offset;
    r->dirty = 1;
    RET(0, texture + 4);
}
static void lock_tex(void) {
    lock_image(1);
}
static void lock_surface(void) {
    lock_image(0);
}
static void surface_level(void);
static uint32_t image_resource(unsigned w, unsigned h, unsigned levels, unsigned fmt, unsigned usage,
                               unsigned pool, int texture) {
    static const win32hle_shim texture_api[] = {MANAGED("Texture8"),
                                                {"Texture8.SetLOD", ok2},
                                                {"Texture8.GetLOD", ok1},
                                                {"Texture8.GetLevelCount", get_levels},
                                                {"Texture8.GetLevelDesc", level_desc},
                                                {"Texture8.GetSurfaceLevel", surface_level},
                                                {"Texture8.LockRect", lock_tex},
                                                {"Texture8.UnlockRect", ok2},
                                                {"Texture8.AddDirtyRect", ok2},
                                                {NULL, NULL}};
    static const win32hle_shim surface_api[] = {RESOURCE("Surface8"),
                                                {"Surface8.GetContainer", unsupported},
                                                {"Surface8.GetDesc", surface_desc},
                                                {"Surface8.LockRect", lock_surface},
                                                {"Surface8.UnlockRect", ok1},
                                                {NULL, NULL}};
    static uint32_t vt[2];
    if (!vt[texture])
        vt[texture] = hle_com_vtable(texture ? texture_api : surface_api);
    unsigned bpp = fmt == 20 ? 3 : fmt == 21 || fmt == 22 ? 4 : fmt == 28 || fmt == 50 ? 1 : 2;
    if (!w || !h || w > 4096 || h > 4096 || levels > 13)
        return 0;
    if (!levels) {
        for (unsigned n = w > h ? w : h; n; n /= 2)
            levels++;
    }
    unsigned size = 0;
    for (unsigned i = 0; i < levels; i++)
        size += (w >> i ? w >> i : 1) * (h >> i ? h >> i : 1) * bpp;
    uint32_t addr = hle_com_new(vt[texture], sizeof(Resource));
    Resource *r = resource(addr);
    r->width = w;
    r->height = h;
    r->pitch = w * bpp;
    r->levels = levels;
    r->format = fmt;
    r->size = size;
    r->usage = usage;
    r->pool = pool;
    r->dirty = 1;
    r->mem = hle_va(hle_alloc(size));
    return addr;
}
static void surface_level(void) {
    Resource *t = APTR(0);
    unsigned level = A32(1);
    if (level >= t->levels || !A32(2))
        RET(INVALID, 3);
    unsigned w = t->width, h = t->height, bpp = t->pitch / w, offset = 0;
    for (unsigned i = 0; i < level; i++) {
        offset += w * h * bpp;
        if (w > 1)
            w /= 2;
        if (h > 1)
            h /= 2;
    }
    uint32_t addr = image_resource(w, h, 1, t->format, t->usage, t->pool, 0);
    Resource *s = resource(addr);
    hle_free(hle_ptr(s->mem));
    s->mem = t->mem + offset;
    s->parent = A32(0);
    s->level = level;
    t->refs++;
    MEM32(A32(2)) = addr;
    RET(0, 3);
}
static void make_texture(void) {
    uint32_t a = image_resource(A32(1), A32(2), A32(3), A32(5), A32(4), A32(6), 1);
    MEM32(A32(7)) = a;
    if (getenv("ENIGMO_TRACE_ALL"))
        fprintf(stderr, "tex %d %d %d %d %d %d\n", A32(1), A32(2), A32(3), A32(4), A32(5), A32(6));
    RET(a ? 0 : INVALID, 8);
}
static void make_surface(void) {
    uint32_t a = image_resource(A32(1), A32(2), 1, A32(3), 0, 2, 0);
    MEM32(A32(4)) = a;
    RET(a ? 0 : INVALID, 5);
}
static void copy_rects(void) {
    Resource *src = APTR(1), *dst = APTR(4);
    if (!src || !dst || src->format != dst->format || src->size > dst->size)
        RET(INVALID, 6);
    memcpy(hle_ptr(dst->mem), hle_ptr(src->mem), src->size);
    dst->dirty = 1;
    RET(0, 6);
}
static float word_float(unsigned v) {
    float f;
    memcpy(&f, &v, 4);
    return f;
}
static void unpack(float *f, uint32_t c) {
    f[0] = ((c >> 16) & 255) / 255.f;
    f[1] = ((c >> 8) & 255) / 255.f;
    f[2] = (c & 255) / 255.f;
    f[3] = (c >> 24) / 255.f;
}
static void *upload(Resource *r) {
    if (!r)
        return NULL;
    unsigned language = r->textSprite ? MEM32(0x4f6148) : 0;
    if (!r->dirty && r->language == language)
        return r->native;
    unsigned count = r->width * r->height;
    uint8_t *data = hle_ptr(r->mem);
    uint32_t *pixels = (uint32_t *)data;
    if (r->format != 21) {
        pixels = malloc(count * 4);
        for (unsigned i = 0; i < count; i++) {
            uint32_t p;
            if (r->format == 22)
                p = ((uint32_t *)data)[i] | 0xff000000;
            else if (r->format == 20)
                p = 0xff000000 | data[i * 3] | data[i * 3 + 1] << 8 | data[i * 3 + 2] << 16;
            else if (r->format == 28)
                p = data[i] << 24 | 0xffffff;
            else if (r->format == 50)
                p = 0xff000000 | data[i] * 0x10101u;
            else {
                unsigned v = ((uint16_t *)data)[i];
                if (r->format == 26)
                    p = ((v & 15) | ((v >> 4) & 15) << 8 | ((v >> 8) & 15) << 16 | (v >> 12) << 24) * 17u;
                else {
                    unsigned a = r->format == 25 && !(v & 0x8000) ? 0 : 255;
                    unsigned red = r->format == 23 ? (v >> 11) : (v >> 10) & 31;
                    unsigned green =
                        r->format == 23 ? ((v >> 5) & 63) * 255 / 63 : ((v >> 5) & 31) * 255 / 31;
                    p = (a << 24) | (red * 255 / 31 << 16) | (green << 8) | (v & 31) * 255 / 31;
                }
            }
            pixels[i] = p;
        }
    }
    if (language) {
        if (pixels == (uint32_t *)data) {
            pixels = malloc(count * 4);
            if (!pixels)
                return r->native;
            memcpy(pixels, data, count * 4);
        }
        extern void enigmo_sprite(unsigned, uint32_t *, unsigned);
        enigmo_sprite(r->textSprite, pixels, count * 4);
    }
    r->language = language;
    r->native = metal_image(r->native, r->width, r->height, pixels);
    if (pixels != (uint32_t *)data)
        free(pixels);
    r->dirty = 0;
    return r->native;
}
static void render(unsigned type, unsigned count, uint32_t ptr, unsigned step, uint32_t indices,
                   unsigned is32, unsigned start, unsigned maxCount) {
    if (!ptr || !count || type > 6 || !type || count > 100000 || step < 12 || step > 256)
        return;
    const unsigned counts[] = {0, count, count * 2, count + 1, count * 3, count + 2, count + 2};
    unsigned n = counts[type], out = type == 6 ? count * 3 : n;
    Vertex *v = calloc(out, sizeof *v);
    for (unsigned i = 0; i < out; i++) {
        unsigned j = type == 6 ? (i % 3 == 0 ? 0 : i / 3 + i % 3) : i;
        if (indices)
            j = is32 ? MEM32(indices + j * 4) : MEM16(indices + j * 2);
        if (j + start >= maxCount) {
            free(v);
            return;
        }
        const uint8_t *src = hle_ptr(ptr + (j + start) * step);
        Vertex *dst = v + i;
        memcpy(&dst->x, src, 12);
        unsigned pos = 12;
        if ((format & 0xe) == 4) {
            memcpy(&dst->w, src + pos, 4);
            pos += 4;
        }
        if (format & 0x10) {
            memcpy(&dst->nx, src + pos, 12);
            pos += 12;
        }
        dst->color = 0xffffffff;
        if (format & 0x40) {
            memcpy(&dst->color, src + pos, 4);
            pos += 4;
        }
        if (format & 0x80)
            pos += 4;
        if ((format & 0xf00) && pos + 8 <= step)
            memcpy(&dst->u, src + pos, 8);
    }
    Resource *t = resource(tex[0]);
    Uniforms u = {0};
    memcpy(u.world, matrices[256], 64);
    memcpy(u.view, matrices[2], 64);
    memcpy(u.projection, matrices[3], 64);
    memcpy(u.diffuse, mat, 16);
    memcpy(u.ambient, mat + 4, 16);
    memcpy(u.emissive, mat + 12, 16);
    unpack(u.globalAmbient, rs[139]);
    u.transformed = (format & 0xe) == 4;
    u.lighting = rs[137] && (format & 0x10);
    u.texture = t != NULL;
    u.alphaTest = rs[15];
    u.alphaRef = (rs[24] & 255) / 255.f;
    u.screenWidth = display.width;
    u.screenHeight = display.height;
    for (int i = 0; i < 8; i++)
        if (enabled[i]) {
            memcpy(u.lightColor, lights[i] + 1, 16);
            memcpy(u.lightDirection, lights[i] + 16, 12);
            break;
        }
    RenderState s = {rs[7],
                     rs[14],
                     rs[23],
                     rs[27],
                     rs[19],
                     rs[20],
                     rs[22],
                     rs[25],
                     ts[0][16],
                     ts[0][13],
                     ts[0][14],
                     view[0],
                     view[1],
                     view[2],
                     view[3],
                     word_float(view[4]),
                     word_float(view[5])};
    metal_draw(type, v, out, &u, &s, upload(t));
    free(v);
}
static void draw(void) {
    Resource *r = resource(vertices);
    if (r && stride)
        render(A32(1), A32(3), r->mem, stride, 0, 0, A32(2), r->size / stride);
    RET(0, 4);
}
static void draw_indexed(void) {
    Resource *r = resource(vertices), *idx = resource(index_buffer);
    if (r && idx && stride)
        render(A32(1), A32(5), r->mem, stride, idx->mem + A32(4) * (idx->format == 102 ? 4 : 2),
               idx->format == 102, base_index, r->size / stride);
    RET(0, 6);
}
static void draw_up(void) {
    render(A32(1), A32(2), A32(3), A32(4), 0, 0, 0, UINT32_MAX);
    RET(0, 5);
}
static void draw_indexed_up(void) {
    render(A32(1), A32(4), A32(7), A32(8), A32(5), A32(6) == 102, 0, A32(2) + A32(3));
    RET(0, 9);
}
static void clear(void) {
    metal_clear(A32(3), A32(4), word_float(A32(5)));
    RET(0, 7);
}
static void present(void) {
    metal_present();
    hle_screen_pump();
    RET(0, 5);
}
static void reset(void) {
    RET(0, 2);
}

static void create_device(void) {
    static const win32hle_shim api[] = {UNKNOWN("Device8"),
                                        {"Device8.TestCooperativeLevel", ok1},
                                        {"Device8.GetAvailableTextureMem", available},
                                        {"Device8.ResourceManagerDiscardBytes", unsupported},
                                        {"Device8.GetDirect3D", get_direct3d},
                                        {"Device8.GetDeviceCaps", dev_caps},
                                        {"Device8.GetDisplayMode", dev_mode},
                                        {"Device8.GetCreationParameters", get_parameters},
                                        {"Device8.SetCursorProperties", unsupported},
                                        {"Device8.SetCursorPosition", unsupported},
                                        {"Device8.ShowCursor", unsupported},
                                        {"Device8.CreateAdditionalSwapChain", unsupported},
                                        {"Device8.Reset", reset},
                                        {"Device8.Present", present},
                                        {"Device8.GetBackBuffer", unsupported},
                                        {"Device8.GetRasterStatus", unsupported},
                                        {"Device8.SetGammaRamp", ok3},
                                        {"Device8.GetGammaRamp", unsupported},
                                        {"Device8.CreateTexture", make_texture},
                                        {"Device8.CreateVolumeTexture", unsupported},
                                        {"Device8.CreateCubeTexture", unsupported},
                                        {"Device8.CreateVertexBuffer", make_buffer},
                                        {"Device8.CreateIndexBuffer", make_buffer},
                                        {"Device8.CreateRenderTarget", unsupported},
                                        {"Device8.CreateDepthStencilSurface", unsupported},
                                        {"Device8.CreateImageSurface", make_surface},
                                        {"Device8.CopyRects", copy_rects},
                                        {"Device8.UpdateTexture", unsupported},
                                        {"Device8.GetFrontBuffer", unsupported},
                                        {"Device8.SetRenderTarget", unsupported},
                                        {"Device8.GetRenderTarget", unsupported},
                                        {"Device8.GetDepthStencilSurface", unsupported},
                                        {"Device8.BeginScene", ok1},
                                        {"Device8.EndScene", ok1},
                                        {"Device8.Clear", clear},
                                        {"Device8.SetTransform", transform},
                                        {"Device8.GetTransform", get_transform},
                                        {"Device8.MultiplyTransform", unsupported},
                                        {"Device8.SetViewport", viewport},
                                        {"Device8.GetViewport", get_view},
                                        {"Device8.SetMaterial", material},
                                        {"Device8.GetMaterial", get_material},
                                        {"Device8.SetLight", light},
                                        {"Device8.GetLight", get_light},
                                        {"Device8.LightEnable", light_enable},
                                        {"Device8.GetLightEnable", get_enabled},
                                        {"Device8.SetClipPlane", unsupported},
                                        {"Device8.GetClipPlane", unsupported},
                                        {"Device8.SetRenderState", render_state},
                                        {"Device8.GetRenderState", get_render_state},
                                        {"Device8.BeginStateBlock", unsupported},
                                        {"Device8.EndStateBlock", unsupported},
                                        {"Device8.ApplyStateBlock", unsupported},
                                        {"Device8.CaptureStateBlock", unsupported},
                                        {"Device8.DeleteStateBlock", unsupported},
                                        {"Device8.CreateStateBlock", unsupported},
                                        {"Device8.SetClipStatus", unsupported},
                                        {"Device8.GetClipStatus", unsupported},
                                        {"Device8.GetTexture", get_texture},
                                        {"Device8.SetTexture", texture},
                                        {"Device8.GetTextureStageState", get_stage_state},
                                        {"Device8.SetTextureStageState", stage_state},
                                        {"Device8.ValidateDevice", unsupported},
                                        {"Device8.GetInfo", unsupported},
                                        {"Device8.SetPaletteEntries", unsupported},
                                        {"Device8.GetPaletteEntries", unsupported},
                                        {"Device8.SetCurrentTexturePalette", unsupported},
                                        {"Device8.GetCurrentTexturePalette", unsupported},
                                        {"Device8.DrawPrimitive", draw},
                                        {"Device8.DrawIndexedPrimitive", draw_indexed},
                                        {"Device8.DrawPrimitiveUP", draw_up},
                                        {"Device8.DrawIndexedPrimitiveUP", draw_indexed_up},
                                        {"Device8.ProcessVertices", unsupported},
                                        {"Device8.CreateVertexShader", unsupported},
                                        {"Device8.SetVertexShader", fvf},
                                        {"Device8.GetVertexShader", get_fvf},
                                        {"Device8.DeleteVertexShader", unsupported},
                                        {"Device8.SetVertexShaderConstant", unsupported},
                                        {"Device8.GetVertexShaderConstant", unsupported},
                                        {"Device8.GetVertexShaderDeclaration", unsupported},
                                        {"Device8.GetVertexShaderFunction", unsupported},
                                        {"Device8.SetStreamSource", stream},
                                        {"Device8.GetStreamSource", unsupported},
                                        {"Device8.SetIndices", indices},
                                        {"Device8.GetIndices", unsupported},
                                        {"Device8.CreatePixelShader", unsupported},
                                        {"Device8.SetPixelShader", ok2},
                                        {"Device8.GetPixelShader", unsupported},
                                        {"Device8.DeletePixelShader", unsupported},
                                        {"Device8.SetPixelShaderConstant", unsupported},
                                        {"Device8.GetPixelShaderConstant", unsupported},
                                        {"Device8.GetPixelShaderFunction", unsupported},
                                        {"Device8.DrawRectPatch", unsupported},
                                        {"Device8.DrawTriPatch", unsupported},
                                        {"Device8.DeletePatch", unsupported},
                                        {NULL, NULL}};
    uint32_t p = A32(5);
    fprintf(stderr, "Device request %ux%u format %u windowed %u, depth %u\n", MEM32(p), MEM32(p + 4),
            MEM32(p + 8), MEM32(p + 28), MEM32(p + 36));
    if (!MEM32(p))
        MEM32(p) = display.width;
    if (!MEM32(p + 4))
        MEM32(p + 4) = display.height;
    view[2] = MEM32(p);
    view[3] = MEM32(p + 4);
    view[5] = 0x3f800000;
    rs[7] = rs[14] = rs[137] = rs[136] = 1;
    rs[19] = 2;
    rs[20] = 1;
    rs[22] = 3;
    rs[23] = 4;
    rs[25] = 8;
    rs[168] = 15;
    for (int i = 0; i < 8; i++) {
        ts[i][1] = i ? 1 : 4;
        ts[i][2] = 2;
        ts[i][3] = 1;
        ts[i][4] = i ? 1 : 2;
        ts[i][5] = 2;
        ts[i][6] = 1;
        ts[i][13] = ts[i][14] = ts[i][16] = ts[i][17] = 1;
    }
    for (int i = 0; i < 260; i++)
        for (int j = 0; j < 16; j++)
            matrices[i][j] = (j % 5 == 0);
    create_params[0] = A32(1);
    create_params[1] = A32(2);
    create_params[2] = A32(3);
    create_params[3] = A32(4);
    if (!metal_open(view[2], view[3]))
        RET(NOTAVAILABLE, 7);
    MEM32(d3d + 4)++;
    device = hle_com_new(hle_com_vtable(api), 8);
    MEM32(A32(6)) = device;
    RET(0, 7);
}
static void no_software(void) {
    RET(NOTAVAILABLE, 2);
}
static void d3d_create(void) {
    static const win32hle_shim api[] = {UNKNOWN("D3D8"),
                                        {"D3D8.RegisterSoftwareDevice", no_software},
                                        {"D3D8.GetAdapterCount", adapter_count},
                                        {"D3D8.GetAdapterIdentifier", adapter_identifier},
                                        {"D3D8.GetAdapterModeCount", count_modes},
                                        {"D3D8.EnumAdapterModes", enum_modes},
                                        {"D3D8.GetAdapterDisplayMode", current_mode},
                                        {"D3D8.CheckDeviceType", check_type},
                                        {"D3D8.CheckDeviceFormat", check_format},
                                        {"D3D8.CheckDeviceMultiSampleType", check_sample},
                                        {"D3D8.CheckDepthStencilMatch", check_depth},
                                        {"D3D8.GetDeviceCaps", adapter_caps},
                                        {"D3D8.GetAdapterMonitor", monitor},
                                        {"D3D8.CreateDevice", create_device},
                                        {NULL, NULL}};
    if (A32(0) != 220)
        RET(0, 1);
    d3d = hle_com_new(hle_com_vtable(api), 8);
    RET(d3d, 1);
}
const win32hle_shim enigmo_graphics[] = {{"Direct3DCreate8", d3d_create}, {NULL, NULL}};

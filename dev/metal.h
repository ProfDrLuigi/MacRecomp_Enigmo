#pragma once
#include <stdint.h>
typedef struct {
    float x, y, z, w;
    float nx, ny, nz;
    uint32_t color;
    float u, v;
} Vertex;
typedef struct {
    float world[16], view[16], projection[16];
    float diffuse[4], ambient[4], emissive[4], lightColor[4], lightDirection[4], globalAmbient[4];
    uint32_t transformed, lighting, texture, alphaTest;
    float alphaRef, screenWidth, screenHeight, unused;
} Uniforms;
typedef struct {
    unsigned depth, depthWrite, depthFunc, blend, source, dest, cull, alphaFunc;
    unsigned filter, addressU, addressV;
    unsigned x, y, width, height;
    float minZ, maxZ;
} RenderState;
int metal_open(unsigned width, unsigned height);
void metal_clear(unsigned flags, uint32_t color, float depth);
void metal_draw(unsigned primitive, const Vertex *v, unsigned count, const Uniforms *u, const RenderState *s,
                void *texture);
void metal_present(void);
void *metal_image(void *old, unsigned w, unsigned h, const void *pixels);
void metal_drop(void *image);

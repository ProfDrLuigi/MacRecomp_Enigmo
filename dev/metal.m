#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <SDL2/SDL.h>
#include "win32hle.h"
#include "metal.h"
#include "Settings.h"

extern SDL_Renderer *enigmo_renderer(void);
static CAMetalLayer *layer;
static id<MTLDevice> gpu;
static id<MTLCommandQueue> queue;
static id<MTLTexture> color, multisample, depth;
static id<MTLCommandBuffer> commands;
static id<MTLRenderCommandEncoder> encoder;
static id<MTLFunction> vertexFunction, fragmentFunction;
static id<MTLRenderPipelineState> presentation;
static NSMutableDictionary *pipelines, *samplers, *depthStates;
static unsigned width, height;
static unsigned targetWidth, targetHeight;
static unsigned samples = 1, anisotropy = 1;
static BOOL firstFrame;
static const char *shader =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "struct V { packed_float3 p; float w; packed_float3 n; uint color; float2 uv; };\n"
    "struct U { float4x4 world,view,projection; float4 "
    "diffuse,ambient,emissive,lightColor,lightDirection,globalAmbient; uint "
    "transformed,lighting,texture,alphaTest; float alphaRef,screenWidth,screenHeight,unused; };\n"
    "struct O { float4 position [[position]]; float4 color; float2 uv; };\n"
    "vertex O game_vertex(uint i [[vertex_id]],constant V *vertices [[buffer(0)]],constant U &u "
    "[[buffer(1)]]) {\n"
    " V v=vertices[i]; O o; float4 p=float4(v.p,1);\n"
    " if(u.transformed) {float w=1.0f/max(v.w,0.00001f); "
    "o.position=float4((p.x+0.5f)*2/u.screenWidth-1,1-(p.y+0.5f)*2/u.screenHeight,p.z,1)*w;}\n"
    " else o.position=u.projection*u.view*u.world*p;\n"
    " o.uv=v.uv; o.color=float4((v.color>>16)&255,(v.color>>8)&255,v.color&255,v.color>>24)/255.0f;\n"
    " if (u.lighting) {float3 n=normalize((u.world*float4(v.n,0)).xyz); float "
    "f=max(dot(n,-u.lightDirection.xyz),0.0f);\n"
    " o.color=float4(saturate(u.emissive.rgb+u.ambient.rgb*u.globalAmbient.rgb+u.diffuse.rgb*u.lightColor."
    "rgb*f),u.diffuse.a);}\n"
    " return o; }\n"
    "fragment float4 game_fragment(O in [[stage_in]],constant U& u [[buffer(1)]],texture2d<float> t "
    "[[texture(0)]],sampler s [[sampler(0)]]){\n"
    " float4 c=in.color; if (u.texture) c*=t.sample(s,in.uv);\n"
    " if(u.alphaTest && c.a<=u.alphaRef)discard_fragment(); return c; }\n"
    "vertex O display_vertex(uint i [[vertex_id]]) { O o; float2 p=float2((i<<1)&2,i&2); o.uv=p; "
    "o.position=float4(p*float2(2,-2)+float2(-1,1),0,1);o.color=1;return o;}\n"
    "fragment float4 display_fragment(O in [[stage_in]],texture2d<float> t [[texture(0)]]) { constexpr "
    "sampler s(filter::linear,address::clamp_to_edge);return float4(t.sample(s,in.uv).rgb,1); }\n";

static id<MTLRenderPipelineState> make_pipeline(id<MTLFunction> v, id<MTLFunction> f, const RenderState *s) {
    MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = v;
    desc.fragmentFunction = f;
    MTLRenderPipelineColorAttachmentDescriptor *attachment = desc.colorAttachments[0];
    attachment.pixelFormat = MTLPixelFormatBGRA8Unorm;
    if (s) {
        desc.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
        desc.rasterSampleCount = samples;
        if (s->blend) {
            static const MTLBlendFactor factors[] = {MTLBlendFactorZero,
                                                     MTLBlendFactorZero,
                                                     MTLBlendFactorOne,
                                                     MTLBlendFactorSourceColor,
                                                     MTLBlendFactorOneMinusSourceColor,
                                                     MTLBlendFactorSourceAlpha,
                                                     MTLBlendFactorOneMinusSourceAlpha,
                                                     MTLBlendFactorDestinationAlpha,
                                                     MTLBlendFactorOneMinusDestinationAlpha,
                                                     MTLBlendFactorDestinationColor,
                                                     MTLBlendFactorOneMinusDestinationColor,
                                                     MTLBlendFactorSourceAlphaSaturated};
            attachment.blendingEnabled = YES;
            attachment.sourceRGBBlendFactor = attachment.sourceAlphaBlendFactor =
                factors[s->source < 12 ? s->source : 5];
            attachment.destinationRGBBlendFactor = attachment.destinationAlphaBlendFactor =
                factors[s->dest < 12 ? s->dest : 6];
        }
    }
    NSError *error;
    id<MTLRenderPipelineState> result = [gpu newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!result)
        fprintf(stderr, "Metal pipeline: %s\n", error.localizedDescription.UTF8String);
    return result;
}
int metal_open(unsigned w, unsigned h) {
    @autoreleasepool {
        if (!gpu) {
            SDL_Renderer *renderer = enigmo_renderer();
            layer = (__bridge CAMetalLayer *)SDL_RenderGetMetalLayer(renderer);
            if (!layer) {
                fprintf(stderr, "Metal layer: %s\n", SDL_GetError());
                return 0;
            }
            gpu = layer.device;
            queue = [gpu newCommandQueue];
            layer.displaySyncEnabled = !getenv("ENIGMO_NO_VSYNC");
            unsigned requested = getenv("ENIGMO_MSAA") ? atoi(getenv("ENIGMO_MSAA")) : 1;
            if ((requested == 2 || requested == 4 || requested == 8) &&
                [gpu supportsTextureSampleCount:requested])
                samples = requested;
            unsigned filter = getenv("ENIGMO_ANISOTROPY") ? atoi(getenv("ENIGMO_ANISOTROPY")) : 1;
            if (filter == 2 || filter == 4 || filter == 8 || filter == 16)
                anisotropy = filter;
            NSError *error;
            MTLCompileOptions *options = [MTLCompileOptions new];
            options.languageVersion = MTLLanguageVersion4_0;
            id<MTLLibrary> lib = [gpu newLibraryWithSource:@(shader) options:options error:&error];
            if (!lib) {
                fprintf(stderr, "Metal shader: %s\n", error.localizedDescription.UTF8String);
                return 0;
            }
            vertexFunction = [lib newFunctionWithName:@"game_vertex"];
            fragmentFunction = [lib newFunctionWithName:@"game_fragment"];
            presentation = make_pipeline([lib newFunctionWithName:@"display_vertex"],
                                         [lib newFunctionWithName:@"display_fragment"], NULL);
            if (!presentation)
                return 0;
            pipelines = [NSMutableDictionary dictionary];
            depthStates = [NSMutableDictionary dictionary];
            samplers = [NSMutableDictionary dictionary];
        }
        // The game uses its own 4:3 coordinates for the cursor and world.
        // Scale the raster viewport independently of the D3D8 back buffer.
        width = w;
        height = h;
        EnigmoSize target = renderModes[renderMode()];
        targetWidth = target.width;
        targetHeight = target.height;
        if (color && color.width == targetWidth && color.height == targetHeight) {
            firstFrame = YES;
            return 1;
        }
        color = nil;
        depth = nil;
        multisample = nil;
        MTLTextureDescriptor *desc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                               width:targetWidth
                                                              height:targetHeight
                                                           mipmapped:NO];
        desc.storageMode = MTLStorageModePrivate;
        desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        color = [gpu newTextureWithDescriptor:desc];
        desc.usage = MTLTextureUsageRenderTarget;
        if (samples > 1) {
            desc.textureType = MTLTextureType2DMultisample;
            desc.sampleCount = samples;
            multisample = [gpu newTextureWithDescriptor:desc];
        }
        desc.pixelFormat = MTLPixelFormatDepth32Float;
        depth = [gpu newTextureWithDescriptor:desc];
        firstFrame = YES;
        fprintf(stderr, "[metal] %s internal %ux%u, guest %ux%u, MSAA %u, AF %u, VSync %d\n",
                gpu.name.UTF8String, targetWidth, targetHeight, w, h, samples, anisotropy,
                layer.displaySyncEnabled);
        return color && depth && (samples == 1 || multisample);
    }
}
void *metal_image(void *old, unsigned w, unsigned h, const void *pixels) {
    @autoreleasepool {
        id<MTLTexture> t = (__bridge id<MTLTexture>)old;
        if (!t) {
            MTLTextureDescriptor *desc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                   width:w
                                                                  height:h
                                                               mipmapped:anisotropy > 1];
            desc.storageMode = MTLStorageModeShared;
            desc.usage = MTLTextureUsageShaderRead;
            t = [gpu newTextureWithDescriptor:desc];
        }
        [t replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:pixels bytesPerRow:w * 4];
        if (t.mipmapLevelCount > 1) {
            // Finish any pending render pass before encoding mip generation.
            if (encoder) {
                [encoder endEncoding];
                encoder = nil;
            }
            if (!commands)
                commands = [queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [commands blitCommandEncoder];
            [blit generateMipmapsForTexture:t];
            [blit endEncoding];
        }
        return old ? old : (__bridge_retained void *)t;
    }
}
void metal_drop(void *image) {
    if (image)
        CFRelease(image);
}
static void start_pass(unsigned flags, uint32_t c, float z) {
    if (encoder)
        [encoder endEncoding];
    if (!commands)
        commands = [queue commandBuffer];
    MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = multisample ?: color;
    if (multisample)
        pass.colorAttachments[0].resolveTexture = color;
    pass.colorAttachments[0].loadAction = firstFrame || flags & 1 ? MTLLoadActionClear : MTLLoadActionLoad;
    pass.colorAttachments[0].storeAction =
        multisample ? MTLStoreActionStoreAndMultisampleResolve : MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(((c >> 16) & 255) / 255., ((c >> 8) & 255) / 255.,
                                                            (c & 255) / 255., (c >> 24) / 255.);
    pass.depthAttachment.texture = depth;
    pass.depthAttachment.loadAction = firstFrame || flags & 2 ? MTLLoadActionClear : MTLLoadActionLoad;
    pass.depthAttachment.clearDepth = z;
    pass.depthAttachment.storeAction = MTLStoreActionStore;
    firstFrame = NO;
    encoder = [commands renderCommandEncoderWithDescriptor:pass];
}
void metal_clear(unsigned flags, uint32_t c, float z) {
    @autoreleasepool {
        start_pass(flags, c, z);
    }
}
static MTLSamplerAddressMode address(unsigned mode) {
    return mode == 1   ? MTLSamplerAddressModeRepeat
           : mode == 2 ? MTLSamplerAddressModeMirrorRepeat
                       : MTLSamplerAddressModeClampToEdge;
}
void metal_draw(unsigned primitive, const Vertex *v, unsigned count, const Uniforms *u, const RenderState *s,
                void *texture) {
    @autoreleasepool {
        if (!encoder)
            start_pass(0, 0, 1);
        NSNumber *key = @(s->blend ? (s->source << 8) | s->dest : 0);
        id<MTLRenderPipelineState> pipeline = pipelines[key];
        if (!pipeline) {
            pipeline = make_pipeline(vertexFunction, fragmentFunction, s);
            if (!pipeline)
                return;
            pipelines[key] = pipeline;
        }
        [encoder setRenderPipelineState:pipeline];
        key = @((s->depth << 8) | (s->depthWrite << 4) | s->depthFunc);
        id<MTLDepthStencilState> state = depthStates[key];
        if (!state) {
            MTLDepthStencilDescriptor *desc = [MTLDepthStencilDescriptor new];
            desc.depthWriteEnabled = s->depth && s->depthWrite;
            desc.depthCompareFunction = s->depth && s->depthFunc >= 1 && s->depthFunc <= 8
                                            ? s->depthFunc - 1
                                            : MTLCompareFunctionAlways;
            state = [gpu newDepthStencilStateWithDescriptor:desc];
            depthStates[key] = state;
        }
        [encoder setDepthStencilState:state];
        [encoder setFrontFacingWinding:MTLWindingClockwise];
        [encoder setCullMode:s->cull == 3   ? MTLCullModeBack
                             : s->cull == 2 ? MTLCullModeFront
                                            : MTLCullModeNone];
        double scaleX = (double)targetWidth / width, scaleY = (double)targetHeight / height;
        [encoder setViewport:(MTLViewport){s->x * scaleX, s->y * scaleY, s->width * scaleX,
                                           s->height * scaleY, s->minZ, s->maxZ}];
        key = @((s->filter << 16) | (s->addressU << 8) | s->addressV);
        id<MTLSamplerState> sampler = samplers[key];
        if (!sampler) {
            MTLSamplerDescriptor *desc = [MTLSamplerDescriptor new];
            desc.sAddressMode = address(s->addressU);
            desc.tAddressMode = address(s->addressV);
            desc.minFilter = desc.magFilter =
                s->filter == 1 ? MTLSamplerMinMagFilterNearest : MTLSamplerMinMagFilterLinear;
            if (anisotropy > 1 && s->filter != 1) {
                desc.maxAnisotropy = anisotropy;
                desc.mipFilter = MTLSamplerMipFilterLinear;
            }
            sampler = [gpu newSamplerStateWithDescriptor:desc];
            samplers[key] = sampler;
        }
        [encoder setFragmentSamplerState:sampler atIndex:0];
        [encoder setFragmentTexture:(__bridge id<MTLTexture>)texture atIndex:0];
        [encoder setVertexBytes:u length:sizeof *u atIndex:1];
        [encoder setFragmentBytes:u length:sizeof *u atIndex:1];
        unsigned bytes = count * sizeof *v;
        if (bytes <= 4096)
            [encoder setVertexBytes:v length:bytes atIndex:0];
        else {
            id<MTLBuffer> buffer = [gpu newBufferWithBytes:v
                                                    length:bytes
                                                   options:MTLResourceStorageModeShared];
            [encoder setVertexBuffer:buffer offset:0 atIndex:0];
        }
        static const MTLPrimitiveType types[] = {MTLPrimitiveTypePoint,    MTLPrimitiveTypePoint,
                                                 MTLPrimitiveTypeLine,     MTLPrimitiveTypeLineStrip,
                                                 MTLPrimitiveTypeTriangle, MTLPrimitiveTypeTriangleStrip,
                                                 MTLPrimitiveTypeTriangle};
        [encoder drawPrimitives:types[primitive] vertexStart:0 vertexCount:count];
    }
}
void metal_present(void) {
    @autoreleasepool {
        if (!encoder)
            start_pass(0, 0, 1);
        [encoder endEncoding];
        encoder = nil;
        id<CAMetalDrawable> drawable = [layer nextDrawable];
        if (drawable) {
            MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
            pass.colorAttachments[0].texture = drawable.texture;
            pass.colorAttachments[0].loadAction = MTLLoadActionClear;
            pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
            pass.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> e = [commands renderCommandEncoderWithDescriptor:pass];
            unsigned pw = drawable.texture.width, ph = drawable.texture.height;
            static unsigned lastW, lastH;
            if (getenv("ENIGMO_TRACE") && (lastW != pw || lastH != ph)) {
                fprintf(stderr, "[metal] Output %ux%u\n", pw, ph);
                lastW = pw;
                lastH = ph;
            }
            unsigned w = pw, h = ph;
            if ((uint64_t)pw * height > (uint64_t)ph * width)
                w = ph * width / height;
            else
                h = pw * height / width;
            unsigned x = (pw - w) / 2, y = (ph - h) / 2;
            hle_screen_gl_picture(width, height, x, y, w, h);
            [e setViewport:(MTLViewport){x, y, w, h, 0, 1}];
            [e setRenderPipelineState:presentation];
            [e setFragmentTexture:color atIndex:0];
            [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            [e endEncoding];
            [commands presentDrawable:drawable];
        }
        [commands commit];
        commands = nil;
    }
}

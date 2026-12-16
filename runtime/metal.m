// MetalFX: upscale the 2x-rendered picture to the window's real pixels with the spatial scaler.
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
#import <QuartzCore/CAMetalLayer.h>
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static id<MTLDevice> dev; static id<MTLCommandQueue> q; static id<MTLRenderPipelineState> pso; static CAMetalLayer *layer;
static id<MTLFXSpatialScaler> scaler; static id<MTLTexture> in[3], out; static dispatch_semaphore_t sem; static int ring, iw, ih, ow, oh;
int mfx_supported(void){ @autoreleasepool { id<MTLDevice> d=MTLCreateSystemDefaultDevice(); return d&&[MTLFXSpatialScalerDescriptor supportsDevice:d]; } }
static const char *src="#include <metal_stdlib>\nusing namespace metal; struct V{float4 p[[position]];float2 t;};"
 "vertex V vs(uint i[[vertex_id]]){float2 t=float2((i<<1)&2,i&2);V v;v.p=float4(t*float2(2,-2)+float2(-1,1),0,1);v.t=t;return v;}"
 "fragment float4 fs(V v[[stage_in]],texture2d<float> x[[texture(0)]]){constexpr sampler s(filter::linear,address::clamp_to_edge);return float4(x.sample(s,v.t).rgb,1);}";
static int setup(int w,int h,int W,int H){
    if(scaler&&w==iw&&h==ih&&W==ow&&H==oh) return 1;
    MTLFXSpatialScalerDescriptor*d=[MTLFXSpatialScalerDescriptor new]; d.inputWidth=w; d.inputHeight=h; d.outputWidth=W; d.outputHeight=H;
    d.colorTextureFormat=d.outputTextureFormat=MTLPixelFormatBGRA8Unorm; d.colorProcessingMode=MTLFXSpatialScalerColorProcessingModePerceptual;
    scaler=[d newSpatialScalerWithDevice:dev]; if(!scaler) return 0;
    MTLTextureDescriptor*t=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:w height:h mipmapped:NO]; t.usage=scaler.colorTextureUsage|MTLTextureUsageShaderRead; t.storageMode=MTLStorageModeShared;
    for(int i=0;i<3;i++) in[i]=[dev newTextureWithDescriptor:t];
    t=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:W height:H mipmapped:NO]; t.usage=scaler.outputTextureUsage|MTLTextureUsageShaderRead; t.storageMode=MTLStorageModePrivate; out=[dev newTextureWithDescriptor:t];
    iw=w;ih=h;ow=W;oh=H; return 1;
}
int mfx_start(void*l){ @autoreleasepool {
    layer=(__bridge CAMetalLayer*)l; dev=layer?layer.device:MTLCreateSystemDefaultDevice(); if(!dev) return 0; q=[dev newCommandQueue]; sem=dispatch_semaphore_create(3); NSError*e=nil;
    id<MTLLibrary> lib=[dev newLibraryWithSource:[NSString stringWithUTF8String:src] options:nil error:&e]; if(!lib){ fprintf(stderr,"metal: %s\n",e.localizedDescription.UTF8String); return 0; }
    MTLRenderPipelineDescriptor*p=[MTLRenderPipelineDescriptor new]; p.vertexFunction=[lib newFunctionWithName:@"vs"]; p.fragmentFunction=[lib newFunctionWithName:@"fs"]; p.colorAttachments[0].pixelFormat=layer?layer.pixelFormat:MTLPixelFormatBGRA8Unorm;
    pso=[dev newRenderPipelineStateWithDescriptor:p error:&e]; if(!pso){ fprintf(stderr,"metal: %s\n",e.localizedDescription.UTF8String); return 0; }
    return layer!=nil||getenv("WIPEOUT_MFX_OFFSCREEN"); } }
static int show(const uint32_t*px,int w,int h,float aspect,CGSize ds){ @autoreleasepool {
    double W=ds.width,H=ds.height; if(W/H>aspect) W=round(H*aspect); else H=round(W/aspect);
    int tw=(int)W<w?w:(int)W, th=(int)H<h?h:(int)H; if(!setup(w,h,tw,th)) return 0;
    dispatch_semaphore_wait(sem,DISPATCH_TIME_FOREVER); id<MTLTexture> t=in[ring]; ring=(ring+1)%3; [t replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:px bytesPerRow:w*4];
    id<MTLCommandBuffer> cb=[q commandBuffer]; dispatch_semaphore_t s=sem; [cb addCompletedHandler:^(id<MTLCommandBuffer> b){ (void)b; dispatch_semaphore_signal(s); }];
    scaler.colorTexture=t; scaler.outputTexture=out; scaler.inputContentWidth=w; scaler.inputContentHeight=h; [scaler encodeToCommandBuffer:cb];
    if(layer){ id<CAMetalDrawable> dr=[layer nextDrawable]; if(dr){ MTLRenderPassDescriptor*r=[MTLRenderPassDescriptor renderPassDescriptor]; r.colorAttachments[0].texture=dr.texture; r.colorAttachments[0].loadAction=MTLLoadActionClear; r.colorAttachments[0].storeAction=MTLStoreActionStore; r.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,1);
        id<MTLRenderCommandEncoder> en=[cb renderCommandEncoderWithDescriptor:r]; [en setRenderPipelineState:pso]; [en setViewport:(MTLViewport){floor((ds.width-W)/2),floor((ds.height-H)/2),W,H,0,1}]; [en setFragmentTexture:out atIndex:0]; [en drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3]; [en endEncoding]; [cb presentDrawable:dr]; } }
    [cb commit]; return 1; } }
// Waiting for the display happens on a thread of its own: the game must never stall on it. It shows the newest picture.
static pthread_mutex_t mx=PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv=PTHREAD_COND_INITIALIZER; static uint32_t*box; static int bw,bh,fresh,failed; static float basp; static CGSize bds;
static void*shower(void*u){ (void)u; pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE,0); uint32_t*mine=malloc(1024*480*4);
    for(;;){ pthread_mutex_lock(&mx); while(!fresh)pthread_cond_wait(&cv,&mx); fresh=0; int w=bw,h=bh; float a=basp; CGSize d=bds; memcpy(mine,box,(size_t)w*h*4); pthread_mutex_unlock(&mx); if(!show(mine,w,h,a,d))failed=1; } return 0; }
int mfx_present(const uint32_t*px,int w,int h,float aspect){
    if(!layer)return show(px,w,h,aspect,CGSizeMake(2560,1440));
    if(failed||(size_t)w*h>1024*480)return 0;
    CGSize b=layer.bounds.size; CGFloat k=layer.contentsScale; CGSize ds=CGSizeMake(round(b.width*k),round(b.height*k)); if(ds.width<16||ds.height<16) return 1; if(!CGSizeEqualToSize(layer.drawableSize,ds)) layer.drawableSize=ds;
    if(!box){ box=malloc(1024*480*4); layer.displaySyncEnabled=YES; pthread_t t; pthread_create(&t,0,shower,0); pthread_detach(t); }
    pthread_mutex_lock(&mx); memcpy(box,px,(size_t)w*h*4); bw=w;bh=h;basp=aspect;bds=ds;fresh=1; pthread_cond_signal(&cv); pthread_mutex_unlock(&mx); return 1; }
void mfx_dump(const char*f){ @autoreleasepool { // tests: save the last upscaled picture
    if(!out) { fprintf(stderr,"mfx: nothing presented\n"); return; } id<MTLBuffer> b=[dev newBufferWithLength:(NSUInteger)ow*oh*4 options:MTLResourceStorageModeShared]; id<MTLCommandBuffer> cb=[q commandBuffer]; id<MTLBlitCommandEncoder> e=[cb blitCommandEncoder];
    [e copyFromTexture:out sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(ow,oh,1) toBuffer:b destinationOffset:0 destinationBytesPerRow:ow*4 destinationBytesPerImage:(NSUInteger)ow*oh*4]; [e endEncoding]; [cb commit]; [cb waitUntilCompleted];
    FILE*o=fopen(f,"wb"); if(!o) return; uint8_t h[54]={'B','M'}; uint32_t v; v=54+(uint32_t)ow*oh*4; memcpy(h+2,&v,4); v=54; memcpy(h+10,&v,4); v=40; memcpy(h+14,&v,4); int32_t d=ow; memcpy(h+18,&d,4); d=-oh; memcpy(h+22,&d,4); h[26]=1; h[28]=32; fwrite(h,1,54,o); fwrite(b.contents,4,(size_t)ow*oh,o); fclose(o); fprintf(stderr,"mfx shot %dx%d -> %dx%d %s\n",iw,ih,ow,oh,f); } }

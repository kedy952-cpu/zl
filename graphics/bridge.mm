#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#include <cstdio>
#include <cstring>
#include <vector>
#import <CoreText/CoreText.h>
#include <deque>
#include <string>
// ---- input for zgraphics widgets: events are queued here and read with zg_poll ----
struct ZgEv{int type;double x,y;int code;std::string text;};
static std::deque<ZgEv> zg_events;
static NSWindow *win; static NSImageView *view;
static void zg_push(int t,double x,double y,int c,const std::string& s=""){if(zg_events.size()>512)zg_events.pop_front();zg_events.push_back({t,x,y,c,s});}
static NSPoint zg_pos(NSEvent* e){NSPoint p=[view convertPoint:e.locationInWindow fromView:nil];p.y=view.bounds.size.height-p.y;return p;}
static void zg_watch(){static id mon=nil;if(mon)return;
 mon=[NSEvent addLocalMonitorForEventsMatchingMask:(NSEventMaskLeftMouseDown|NSEventMaskLeftMouseUp|NSEventMaskLeftMouseDragged|NSEventMaskMouseMoved|NSEventMaskScrollWheel|NSEventMaskKeyDown) handler:^NSEvent*(NSEvent* e){
  if(!win||e.window!=win)return e;
  switch(e.type){
   case NSEventTypeMouseMoved: case NSEventTypeLeftMouseDragged:{NSPoint p=zg_pos(e);zg_push(1,p.x,p.y,0);return e;}
   case NSEventTypeLeftMouseDown:{NSPoint p=zg_pos(e);zg_push(1,p.x,p.y,0);zg_push(2,p.x,p.y,0);return e;}
   case NSEventTypeLeftMouseUp:{NSPoint p=zg_pos(e);zg_push(3,p.x,p.y,0);return e;}
   case NSEventTypeScrollWheel:{zg_push(6,0,e.scrollingDeltaY*(e.hasPreciseScrollingDeltas?0.1:1),0);return e;}
   case NSEventTypeKeyDown:{
    NSEventModifierFlags m=e.modifierFlags;
    if(m&NSEventModifierFlagCommand){NSString* c=e.charactersIgnoringModifiers.lowercaseString;
     if([c isEqualToString:@"v"]){NSString* t=[[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];if(t)zg_push(4,0,0,0,t.UTF8String);}
     else if([c isEqualToString:@"q"]||[c isEqualToString:@"w"])[win close];
     return nil;}
    switch(e.keyCode){case 51:zg_push(5,0,0,1);return nil;case 117:zg_push(5,0,0,2);return nil;case 123:zg_push(5,0,0,3);return nil;case 124:zg_push(5,0,0,4);return nil;
     case 115:zg_push(5,0,0,5);return nil;case 119:zg_push(5,0,0,6);return nil;case 36:case 76:zg_push(5,0,0,7);return nil;case 48:zg_push(5,0,0,8);return nil;case 53:zg_push(5,0,0,9);return nil;
     case 126:zg_push(5,0,0,10);return nil;case 125:zg_push(5,0,0,11);return nil;}
    NSString* t=e.characters;if(t.length){unichar ch=[t characterAtIndex:0];if(ch>=32&&!(ch>=0xF700&&ch<=0xF8FF))zg_push(4,0,0,0,t.UTF8String);}
    return nil;}
   default:return e;}}];}
extern "C" int zg_poll(int* type,double* x,double* y,int* code,char* text,int cap){if(zg_events.empty())return 0;ZgEv e=zg_events.front();zg_events.pop_front();*type=e.type;*x=e.x;*y=e.y;*code=e.code;size_t n=std::min((size_t)cap-1,e.text.size());memcpy(text,e.text.data(),n);text[n]=0;return 1;}
extern "C" double zg_scale(){return win?win.backingScaleFactor:[NSScreen mainScreen].backingScaleFactor;}
extern "C" int zg_dark(){if(@available(macOS 10.14,*)){NSString* n=[NSApp.effectiveAppearance bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua,NSAppearanceNameDarkAqua]];return [n isEqualToString:NSAppearanceNameDarkAqua];}return 0;}
extern "C" void zg_cursor(int k){if(k==1)[[NSCursor IBeamCursor] set];else if(k==2)[[NSCursor pointingHandCursor] set];else [[NSCursor arrowCursor] set];}
extern "C" void zg_close(){if(win)[win close];}
// text -> 8-bit coverage mask (top row first), drawn with the system font (San Francisco)
extern "C" int zg_text_mask(const char* utf8,double size,int bold,unsigned char** out,int* w,int* h,int* ascent){@autoreleasepool{
 NSString* s=[NSString stringWithUTF8String:utf8];if(!s)return 1;NSFont* f=bold?[NSFont boldSystemFontOfSize:size]:[NSFont systemFontOfSize:size];
 NSDictionary* at=@{(id)kCTFontAttributeName:f,(id)kCTForegroundColorFromContextAttributeName:@YES};
 NSAttributedString* nas=[[NSAttributedString alloc] initWithString:s attributes:at];
 CTLineRef line=CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)nas);CGFloat asc=0,desc=0,lead=0;double width=CTLineGetTypographicBounds(line,&asc,&desc,&lead);
 int W=(int)ceil(width)+2,H=(int)ceil(asc+desc)+2;unsigned char* buf=(unsigned char*)calloc((size_t)W*H,1);
 CGColorSpaceRef gray=CGColorSpaceCreateDeviceGray();CGContextRef ctx=CGBitmapContextCreate(buf,W,H,8,W,gray,kCGImageAlphaNone);CGColorSpaceRelease(gray);
 if(!ctx){CFRelease(line);free(buf);return 2;}
 CGContextSetGrayFillColor(ctx,1,1);CGContextSetAllowsAntialiasing(ctx,true);CGContextSetShouldSmoothFonts(ctx,false);
 CGContextSetTextPosition(ctx,1,ceil(desc)+1);CTLineDraw(line,ctx);CGContextRelease(ctx);CFRelease(line);
 *out=buf;*w=W;*h=H;*ascent=(int)ceil(asc)+1;return 0;}}
extern "C" int zg_open(int w,int h,const char*title){@autoreleasepool{[NSApplication sharedApplication];[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];win=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,w,h) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];if(!win)return 1;win.releasedWhenClosed=NO;win.title=[NSString stringWithUTF8String:title];view=[[NSImageView alloc] initWithFrame:NSMakeRect(0,0,w,h)];view.imageScaling=NSImageScaleAxesIndependently;win.contentView=view;win.acceptsMouseMovedEvents=YES;zg_watch();[win center];[win makeKeyAndOrderFront:nil];[NSApp activateIgnoringOtherApps:YES];return 0;}}
extern "C" int zg_running(){@autoreleasepool{NSEvent*e;while((e=[NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES]))[NSApp sendEvent:e];[NSApp updateWindows];return win&&win.visible;}}
extern "C" int zg_present(void*p,int w,int h){@autoreleasepool{if(!win||!view)return 1;NSBitmapImageRep *rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bitmapFormat:NSBitmapFormatAlphaNonpremultiplied bytesPerRow:w*4 bitsPerPixel:32];if(!rep)return 1;memcpy(rep.bitmapData,p,(size_t)w*h*4);NSImage*img=[[NSImage alloc] initWithSize:NSMakeSize(w,h)];[img addRepresentation:rep];view.image=img;[view displayIfNeeded];zg_running();return 0;}}

// ZL_GPU_CACHE_V1

extern "C" int zg_dispatch(
    const char* path,
    const char* entry,
    size_t n,
    void** ptr,
    size_t* len,
    size_t count
) {
    @autoreleasepool {
        static id<MTLDevice> dev =
            MTLCreateSystemDefaultDevice();

        if (!dev) return 1;

        static id<MTLCommandQueue> queue =
            [dev newCommandQueue];

        static NSMutableDictionary* cache =
            [[NSMutableDictionary alloc] init];

        NSError* err = nil;

        NSString* source =
            [NSString stringWithContentsOfFile:
                [NSString stringWithUTF8String:path]
                encoding:NSUTF8StringEncoding
                error:&err];

        if (!source) return 2;

        NSString* key = [NSString stringWithFormat:
            @"%@\n%@", source,
            [NSString stringWithUTF8String:entry]];

        id<MTLComputePipelineState> pipe =
            cache[key];

        if (!pipe) {
            id<MTLLibrary> lib =
                [dev newLibraryWithSource:source
                    options:nil error:&err];

            if (!lib) {
                fprintf(stderr,"Metal: %s\n",
                    err.localizedDescription.UTF8String);
                return 3;
            }

            id<MTLFunction> fun =
                [lib newFunctionWithName:
                    [NSString stringWithUTF8String:entry]];

            if (!fun) return 4;

            pipe =
                [dev newComputePipelineStateWithFunction:fun
                    error:&err];

            if (!pipe) return 5;

            cache[key] = pipe;
        }

        NSMutableArray* buffers =
            [NSMutableArray array];

        id<MTLCommandBuffer> cmd =
            [queue commandBuffer];

        id<MTLComputeCommandEncoder> enc =
            [cmd computeCommandEncoder];

        if (!enc) return 6;

        [enc setComputePipelineState:pipe];

        for (size_t i=0; i<count; i++) {
            id<MTLBuffer> b =
                [dev newBufferWithBytes:ptr[i]
                    length:len[i]
                    options:MTLResourceStorageModeShared];

            if (!b) return 7;

            [buffers addObject:b];

            [enc setBuffer:b offset:0 atIndex:i];
        }

        NSUInteger width =
            MIN(pipe.maxTotalThreadsPerThreadgroup,
                (NSUInteger)256);

        [enc dispatchThreads:MTLSizeMake(n,1,1)
            threadsPerThreadgroup:MTLSizeMake(width,1,1)];

        [enc endEncoding];
        [cmd commit];

        while (
            cmd.status != MTLCommandBufferStatusCompleted &&
            cmd.status != MTLCommandBufferStatusError
        ) {
            zg_running();

            [NSThread sleepForTimeInterval:0.001];
        }

        if (cmd.status != MTLCommandBufferStatusCompleted)
            return 8;

        for (size_t i=0; i<count; i++) {
            id<MTLBuffer> b = buffers[i];

            memcpy(ptr[i], b.contents, len[i]);
        }

        return 0;
    }
}

// ZL_METAL_FP32_V1
extern "C" int zg_float_op(
    int op, float a, float b, float* out
) {
    @autoreleasepool {
        static id<MTLDevice> dev =
            MTLCreateSystemDefaultDevice();

        if (!dev || !out) return 1;

        static id<MTLCommandQueue> queue =
            [dev newCommandQueue];

        static id<MTLComputePipelineState> pipeline = nil;

        if (!pipeline) {
            NSString* source = @
                "#include <metal_stdlib>\n"
                "using namespace metal;\n"
                "kernel void zl_float_calc("
                "device const float* v [[buffer(0)]],"
                "device float* r [[buffer(1)]]) {"
                "float a=v[0], b=v[1];"
                "int op=int(v[2]);"
                "switch(op){"
                "case 43:r[0]=a+b;break;"
                "case 45:r[0]=a-b;break;"
                "case 42:r[0]=a*b;break;"
                "case 47:r[0]=a/b;break;"
                "case 37:r[0]=fmod(a,b);break;"
                "default:r[0]=0;break;"
                "}}";

            NSError* error = nil;

            id<MTLLibrary> lib =
                [dev newLibraryWithSource:source
                options:nil error:&error];

            if (!lib) {
                fprintf(stderr, "%s\n",
                    error.localizedDescription.UTF8String);
                return 2;
            }

            id<MTLFunction> fun =
                [lib newFunctionWithName:@"zl_float_calc"];

            pipeline =
                [dev newComputePipelineStateWithFunction:fun
                error:&error];

            if (!pipeline) return 3;
        }

        float values[3] = {a, b, (float)op};

        id<MTLBuffer> input =
            [dev newBufferWithBytes:values
            length:sizeof(values)
            options:MTLResourceStorageModeShared];

        id<MTLBuffer> output =
            [dev newBufferWithLength:sizeof(float)
            options:MTLResourceStorageModeShared];

        if (!input || !output || !queue) return 4;

        id<MTLCommandBuffer> cmd = [queue commandBuffer];

        id<MTLComputeCommandEncoder> enc =
            [cmd computeCommandEncoder];

        if (!enc) return 5;

        [enc setComputePipelineState:pipeline];
        [enc setBuffer:input offset:0 atIndex:0];
        [enc setBuffer:output offset:0 atIndex:1];

        [enc dispatchThreadgroups:MTLSizeMake(1,1,1)
            threadsPerThreadgroup:MTLSizeMake(1,1,1)];

        [enc endEncoding];
        [cmd commit];
        [cmd waitUntilCompleted];

        if (cmd.status != MTLCommandBufferStatusCompleted)
            return 6;

        *out = *(float*)output.contents;

        return 0;
    }
}

#include <cstdint>
// ZL_PARALLEL_V1
extern "C" int zg_parallel_source(const char* src,size_t n,void** ptr,size_t* len,size_t count){
 @autoreleasepool {
  static id<MTLDevice> dev=MTLCreateSystemDefaultDevice();
  static id<MTLCommandQueue> queue=[dev newCommandQueue];
  static NSMutableDictionary<NSString*,id<MTLComputePipelineState>>* cache=[NSMutableDictionary new];
  if(!dev||!queue||!n||count<4||count>31)return 1;
  NSString* source=[NSString stringWithUTF8String:src]; if(!source)return 2;
  id<MTLComputePipelineState> pipe=cache[source]; NSError* error=nil;
  if(!pipe){MTLCompileOptions* options=[MTLCompileOptions new];options.fastMathEnabled=NO;
   id<MTLLibrary> lib=[dev newLibraryWithSource:source options:options error:&error];
   if(!lib){fprintf(stderr,"Metal: %s\n",error.localizedDescription.UTF8String);return 3;}
   id<MTLFunction> fn=[lib newFunctionWithName:@"zl_parallel"]; if(!fn)return 4;
   pipe=[dev newComputePipelineStateWithFunction:fn error:&error];if(!pipe)return 5;
   if(cache.count>=64)[cache removeAllObjects];cache[source]=pipe;
  }
  NSMutableArray<id<MTLBuffer>>* buffers=[NSMutableArray array];
  id<MTLCommandBuffer> cmd=[queue commandBuffer];id<MTLComputeCommandEncoder> enc=[cmd computeCommandEncoder];if(!enc)return 6;
  [enc setComputePipelineState:pipe];
  for(size_t i=0;i<count;i++){id<MTLBuffer> b=[dev newBufferWithBytes:ptr[i] length:len[i] options:MTLResourceStorageModeShared];if(!b)return 7;[buffers addObject:b];[enc setBuffer:b offset:0 atIndex:i];}
  NSUInteger w=MIN(pipe.maxTotalThreadsPerThreadgroup,(NSUInteger)256);[enc dispatchThreads:MTLSizeMake(n,1,1) threadsPerThreadgroup:MTLSizeMake(w,1,1)];[enc endEncoding];[cmd commit];
  while(cmd.status!=MTLCommandBufferStatusCompleted&&cmd.status!=MTLCommandBufferStatusError){if(win&&[NSThread isMainThread])zg_running();[NSThread sleepForTimeInterval:0.001];}
  if(cmd.status!=MTLCommandBufferStatusCompleted)return 8;
  // Do not commit partial writes if shader reported an invalid offset.
  if(*(int32_t*)buffers[count-1].contents){memcpy(ptr[count-1],buffers[count-1].contents,4);return 0;}
  for(size_t i=0;i<count-3;i++)memcpy(ptr[i],buffers[i].contents,len[i]);return 0;
 }
}

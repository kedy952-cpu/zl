// ZL media player window (macOS): sharp video layer + player controls + AVAudioPlayer sound.
// Built by install.sh into ~/.zl/media/player.so and used by the `media` library.
//   clang++ -shared -fobjc-arc -O2 -framework Cocoa -framework AVFoundation -framework QuartzCore -framework CoreImage -framework CoreMedia player.mm -o player.so
#import <Cocoa/Cocoa.h>
#import <AVFoundation/AVFoundation.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreImage/CoreImage.h>
#include <cmath>
#include <algorithm>
#include <cstring>

static NSWindow* pwin;
static NSView* video;
static NSVisualEffectView* bar;
static NSButton* playBtn;
static NSButton* fsBtn;
static NSSlider* seekSlider;
static NSSlider* volSlider;
static NSTextField* curLabel;
static NSTextField* totLabel;
static AVAudioPlayer* sound;
// hardware path: AVPlayer decodes h264 / hevc / 4k / 8k on the GPU and draws straight to the screen
static AVPlayer* avp;
static AVPlayerLayer* avlayer;
// AI layer: noise cleanup, high quality upscale, detail sharpening and Apple's automatic image analysis
static bool aiOn = false;
static int aiW = 0, aiH = 0;
static CIContext* ciContext;
static NSArray* autoFilters;
static NSObject* autoLock;

static CIImage* enhance(CIImage* src, CGSize target, bool ai) {
    CGRect ext = src.extent;
    CIImage* img = [src imageByClampingToExtent];
    if (ai) {
        CIFilter* nr = [CIFilter filterWithName:@"CINoiseReduction"];
        [nr setValue:img forKey:kCIInputImageKey];
        [nr setValue:@0.015 forKey:@"inputNoiseLevel"];
        [nr setValue:@0.45 forKey:@"inputSharpness"];
        img = [nr.outputImage imageByCroppingToRect:ext];
    } else {
        img = [img imageByCroppingToRect:ext];
    }
    double s = 1.0;
    if (target.width > 0 && target.height > 0) s = MIN(target.width / ext.size.width, target.height / ext.size.height);
    if (fabs(s - 1.0) > 0.001) {
        CIFilter* up = [CIFilter filterWithName:@"CILanczosScaleTransform"];
        [up setValue:img forKey:kCIInputImageKey];
        [up setValue:@(s) forKey:kCIInputScaleKey];
        [up setValue:@1.0 forKey:kCIInputAspectRatioKey];
        img = up.outputImage;
    }
    if (ai) {
        CIFilter* sh = [CIFilter filterWithName:@"CIUnsharpMask"];
        [sh setValue:[img imageByClampingToExtent] forKey:kCIInputImageKey];
        [sh setValue:@(1.0 * MAX(1.0, s)) forKey:kCIInputRadiusKey];
        [sh setValue:@0.45 forKey:kCIInputIntensityKey];
        CGRect r = img.extent;
        img = [sh.outputImage imageByCroppingToRect:r];
        // Apple's image analysis decides tone / colour fixes once, from the first frames
        if (!autoLock) autoLock = [NSObject new];
        @synchronized(autoLock) {
            if (!autoFilters) autoFilters = [img autoAdjustmentFiltersWithOptions:@{kCIImageAutoAdjustRedEye: @NO, kCIImageAutoAdjustCrop: @NO}] ?: @[];
        }
        for (CIFilter* f in autoFilters) {
            [f setValue:img forKey:kCIInputImageKey];
            img = [f.outputImage imageByCroppingToRect:r];
        }
    }
    // centre on a black picture of exactly the target size
    if (target.width > 0 && target.height > 0) {
        CGRect r = img.extent;
        img = [img imageByApplyingTransform:CGAffineTransformMakeTranslation(floor((target.width - r.size.width) / 2) - r.origin.x, floor((target.height - r.size.height) / 2) - r.origin.y)];
        CGRect full = CGRectMake(0, 0, target.width, target.height);
        img = [img imageByCompositingOverImage:[[CIImage imageWithColor:[CIColor blackColor]] imageByCroppingToRect:full]];
        img = [img imageByCroppingToRect:full];
    }
    return img;
}
static double duration = 0, seekTarget = 0, curTime = 0;
static int events[64];
static int nevents = 0;
static bool closed = false;
static const double BAR = 46;

static void push(int e) { if (nevents < 64) events[nevents++] = e; }

static NSString* timeText(double t) {
    if (!(t >= 0)) t = 0;
    int s = (int)t;
    if (s >= 3600) return [NSString stringWithFormat:@"%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60];
    return [NSString stringWithFormat:@"%d:%02d", s / 60, s % 60];
}

static NSImage* symbol(NSString* name) {
    NSImage* img = [NSImage imageWithSystemSymbolName:name accessibilityDescription:nil];
    NSImageSymbolConfiguration* cfg = [NSImageSymbolConfiguration configurationWithPointSize:16 weight:NSFontWeightSemibold];
    return [img imageWithSymbolConfiguration:cfg];
}

@interface ZLPlayerTarget : NSObject <NSWindowDelegate>
@end
@implementation ZLPlayerTarget
- (void)toggle:(id)sender { push(1); }
- (void)seek:(NSSlider*)sender { seekTarget = sender.doubleValue; push(2); }
- (void)volume:(NSSlider*)sender { if (sound) sound.volume = sender.floatValue; if (avp) avp.volume = sender.floatValue; }
- (void)fullscreen:(id)sender { [pwin toggleFullScreen:nil]; }
- (void)windowWillClose:(NSNotification*)n { closed = true; push(3); }
@end
static ZLPlayerTarget* target;

static NSTextField* label(NSRect r, NSTextAlignment align) {
    NSTextField* l = [NSTextField labelWithString:@"0:00"];
    l.frame = r;
    l.alignment = align;
    l.font = [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium];
    l.textColor = NSColor.whiteColor;
    return l;
}

static NSButton* button(NSRect r, NSString* sym, SEL action) {
    NSButton* b = [NSButton buttonWithImage:symbol(sym) target:target action:action];
    b.frame = r;
    b.bordered = NO;
    b.contentTintColor = NSColor.whiteColor;
    return b;
}

extern "C" int zg_media_open(int w, int h, const char* title) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        if (!target) target = [ZLPlayerTarget new];
        closed = false;
        nevents = 0;
        // fit the picture on the screen (90%), keep its shape
        NSRect vf = NSScreen.mainScreen.visibleFrame;
        double k = 1.0;
        if (w * k > vf.size.width * 0.9) k = vf.size.width * 0.9 / w;
        if (h * k > vf.size.height * 0.9 - BAR) k = (vf.size.height * 0.9 - BAR) / h;
        double W = std::max(480.0, std::floor(w * k)), H = std::max(200.0, std::floor(h * k));
        pwin = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, W, H + BAR)
                                           styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                             backing:NSBackingStoreBuffered defer:NO];
        if (!pwin) return 1;
        pwin.releasedWhenClosed = NO;
        pwin.title = [NSString stringWithUTF8String:title];
        pwin.backgroundColor = NSColor.blackColor;
        pwin.delegate = target;
        pwin.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
        pwin.contentMinSize = NSMakeSize(480, 200 + BAR);
        NSView* root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, W, H + BAR)];
        // video: a layer that keeps the shape and scales smoothly on Retina screens
        video = [[NSView alloc] initWithFrame:NSMakeRect(0, BAR, W, H)];
        video.wantsLayer = YES;
        video.layer.backgroundColor = NSColor.blackColor.CGColor;
        video.layer.contentsGravity = kCAGravityResizeAspect;
        video.layer.magnificationFilter = kCAFilterLinear;
        video.layer.minificationFilter = kCAFilterTrilinear;
        video.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        [root addSubview:video];
        // control bar
        bar = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, W, BAR)];
        bar.material = NSVisualEffectMaterialHUDWindow;
        bar.blendingMode = NSVisualEffectBlendingModeWithinWindow;
        bar.state = NSVisualEffectStateActive;
        bar.autoresizingMask = NSViewWidthSizable | NSViewMaxYMargin;
        playBtn = button(NSMakeRect(10, 7, 32, 32), @"pause.fill", @selector(toggle:));
        curLabel = label(NSMakeRect(46, 14, 62, 18), NSTextAlignmentRight);
        seekSlider = [NSSlider sliderWithValue:0 minValue:0 maxValue:1 target:target action:@selector(seek:)];
        seekSlider.frame = NSMakeRect(116, 12, W - 116 - 70 - 120 - 44, 22);
        seekSlider.continuous = NO;
        seekSlider.autoresizingMask = NSViewWidthSizable;
        totLabel = label(NSMakeRect(W - 70 - 120 - 44 + 4, 14, 62, 18), NSTextAlignmentLeft);
        totLabel.autoresizingMask = NSViewMinXMargin;
        NSImageView* speaker = [NSImageView imageViewWithImage:symbol(@"speaker.wave.2.fill")];
        speaker.frame = NSMakeRect(W - 120 - 44, 13, 20, 20);
        speaker.contentTintColor = NSColor.whiteColor;
        speaker.autoresizingMask = NSViewMinXMargin;
        volSlider = [NSSlider sliderWithValue:1 minValue:0 maxValue:1 target:target action:@selector(volume:)];
        volSlider.frame = NSMakeRect(W - 120 - 44 + 24, 12, 90, 22);
        volSlider.autoresizingMask = NSViewMinXMargin;
        fsBtn = button(NSMakeRect(W - 40, 7, 32, 32), @"arrow.up.left.and.arrow.down.right", @selector(fullscreen:));
        fsBtn.autoresizingMask = NSViewMinXMargin;
        for (NSView* v in @[playBtn, curLabel, seekSlider, totLabel, speaker, volSlider, fsBtn]) [bar addSubview:v];
        [root addSubview:bar];
        pwin.contentView = root;
        [pwin center];
        [pwin makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        return 0;
    }
}

// show one RGBA frame (copied, so the caller can reuse its buffer)
extern "C" int zg_media_frame(void* p, int w, int h) {
    @autoreleasepool {
        if (!pwin || closed) return 1;
        CFDataRef data = CFDataCreate(NULL, (const UInt8*)p, (CFIndex)w * h * 4);
        CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGImageRef img = CGImageCreate(w, h, 8, 32, (size_t)w * 4, cs, kCGBitmapByteOrderDefault | kCGImageAlphaNoneSkipLast, prov, NULL, true, kCGRenderingIntentDefault);
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        if (aiOn && aiW > 0) {
            if (!ciContext) ciContext = [CIContext contextWithOptions:@{kCIContextUseSoftwareRenderer: @NO}];
            CIImage* better = enhance([CIImage imageWithCGImage:img], CGSizeMake(aiW, aiH), true);
            CGImageRef out = [ciContext createCGImage:better fromRect:better.extent];
            if (out) {
                video.layer.contents = (__bridge id)out;
                CGImageRelease(out);
            } else video.layer.contents = (__bridge id)img;
        } else video.layer.contents = (__bridge id)img;
        [CATransaction commit];
        CGImageRelease(img);
        CGColorSpaceRelease(cs);
        CGDataProviderRelease(prov);
        CFRelease(data);
        return 0;
    }
}

extern "C" int zg_media_audio(const char* path) {
    @autoreleasepool {
        NSError* err = nil;
        sound = [[AVAudioPlayer alloc] initWithContentsOfURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:path]] error:&err];
        if (!sound) return 1;
        sound.volume = volSlider ? volSlider.floatValue : 1.0f;
        [sound prepareToPlay];
        return 0;
    }
}

// AI layer for frames that come from ffmpeg (target size w x h)
extern "C" int zg_media_set_ai(int on, int w, int h) { aiOn = on != 0; aiW = w; aiH = h; autoFilters = nil; return 0; }

extern "C" int zg_media_duration(double d);

// open a file with the hardware player; returns 1 if macOS cannot play this format (then ffmpeg is used)
extern "C" int zg_media_open_av(const char* path, const char* title, int ai, int tw, int th) {
    @autoreleasepool {
        NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL:url options:@{AVURLAssetPreferPreciseDurationAndTimingKey: @YES}];
        if (!asset.isPlayable) return 1;
        NSArray* tracks = [asset tracksWithMediaType:AVMediaTypeVideo];
        if (tracks.count == 0) return 1;
        AVAssetTrack* t = tracks[0];
        CGSize ns = CGSizeApplyAffineTransform(t.naturalSize, t.preferredTransform);
        int w = (int)fabs(ns.width), h = (int)fabs(ns.height);
        if (w <= 0 || h <= 0) return 1;
        int dw = tw > 0 ? tw : w, dh = th > 0 ? th : h;
        if (zg_media_open(dw, dh, title) != 0) return 1;
        AVPlayerItem* item = [AVPlayerItem playerItemWithAsset:asset];
        if (ai || dw != w || dh != h) {
            aiOn = ai != 0;
            autoFilters = nil;
            bool useAi = aiOn;
            AVMutableVideoComposition* vc = [AVMutableVideoComposition videoCompositionWithAsset:asset applyingCIFiltersWithHandler:^(AVAsynchronousCIImageFilteringRequest* req) {
                [req finishWithImage:enhance(req.sourceImage, req.renderSize, useAi) context:nil];
            }];
            vc.renderSize = CGSizeMake(dw, dh);
            item.videoComposition = vc;
        }
        avp = [AVPlayer playerWithPlayerItem:item];
        avp.volume = volSlider.floatValue;
        avlayer = [AVPlayerLayer playerLayerWithPlayer:avp];
        avlayer.frame = video.bounds;
        avlayer.videoGravity = AVLayerVideoGravityResizeAspect;
        avlayer.autoresizingMask = kCALayerWidthSizable | kCALayerHeightSizable;
        [video.layer addSublayer:avlayer];
        zg_media_duration(CMTimeGetSeconds(asset.duration));
        return 0;
    }
}

extern "C" int zg_media_play(int on) {
    if (sound) { if (on) [sound play]; else [sound pause]; }
    if (avp) { if (on) [avp play]; else [avp pause]; }
    if (playBtn) playBtn.image = symbol(on ? @"pause.fill" : @"play.fill");
    return 0;
}

extern "C" int zg_media_audio_playing() {
    if (avp) return avp.rate > 0 ? 1 : 0;
    return sound && sound.playing ? 1 : 0;
}
extern "C" double zg_media_time() {
    if (avp) return CMTimeGetSeconds(avp.currentTime);
    return sound ? sound.currentTime : -1;
}
extern "C" int zg_media_seek(double t) {
    if (sound) sound.currentTime = t;
    if (avp) [avp seekToTime:CMTimeMakeWithSeconds(t, 600) toleranceBefore:kCMTimeZero toleranceAfter:kCMTimeZero];
    return 0;
}
extern "C" double zg_media_seek_target() { return seekTarget; }

extern "C" int zg_media_duration(double d) {
    duration = d;
    if (seekSlider) seekSlider.maxValue = d > 0 ? d : 1;
    if (totLabel) totLabel.stringValue = timeText(d);
    return 0;
}

extern "C" int zg_media_set_time(double t) {
    curTime = t;
    if (curLabel) curLabel.stringValue = timeText(t);
    if (seekSlider) seekSlider.doubleValue = t;
    return 0;
}

// handle window events; returns 0 = nothing, 1 = play/pause, 2 = seek (see zg_media_seek_target), 3 = closed
// keys: space play/pause, left/right 5 s, up/down volume, f fullscreen, esc leave fullscreen, q close
extern "C" int zg_media_poll() {
    @autoreleasepool {
        NSEvent* e;
        while ((e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES])) {
            if (e.type == NSEventTypeKeyDown && e.window == pwin) {
                unsigned short k = e.keyCode;
                NSString* c = e.charactersIgnoringModifiers;
                if (k == 49) push(1);
                else if (k == 123) { seekTarget = std::max(0.0, curTime - 5); push(2); }
                else if (k == 124) { seekTarget = std::min(duration, curTime + 5); push(2); }
                else if (k == 126 || k == 125) {
                    double v = volSlider.doubleValue + (k == 126 ? 0.1 : -0.1);
                    volSlider.doubleValue = std::min(1.0, std::max(0.0, v));
                    if (sound) sound.volume = volSlider.floatValue;
                    if (avp) avp.volume = volSlider.floatValue;
                }
                else if ([c isEqualToString:@"f"]) [pwin toggleFullScreen:nil];
                else if (k == 53) { if (pwin.styleMask & NSWindowStyleMaskFullScreen) [pwin toggleFullScreen:nil]; }
                else if ([c isEqualToString:@"q"]) [pwin performClose:nil];
                continue;
            }
            [NSApp sendEvent:e];
        }
        [NSApp updateWindows];
        if (nevents > 0) {
            int ev = events[0];
            memmove(events, events + 1, (size_t)(--nevents) * sizeof(int));
            return ev;
        }
        return closed ? 3 : 0;
    }
}

extern "C" int zg_media_close() {
    @autoreleasepool {
        if (sound) { [sound stop]; sound = nil; }
        if (avp) { [avp pause]; [avlayer removeFromSuperlayer]; avlayer = nil; avp = nil; }
        aiOn = false; aiW = 0; aiH = 0; autoFilters = nil;
        if (pwin) { pwin.delegate = nil; if (!closed) [pwin close]; pwin = nil; }
        video = nil; bar = nil; playBtn = nil; fsBtn = nil; seekSlider = nil; volSlider = nil; curLabel = nil; totLabel = nil;
        return 0;
    }
}

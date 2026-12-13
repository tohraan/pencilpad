// Films the trackpad and the ink into one side-by-side video, on the same clock as the CSV log. Saved locally in logs/.
#import <Cocoa/Cocoa.h>
#import <AVFoundation/AVFoundation.h>
#import <CoreImage/CoreImage.h>
#include <IOKit/hid/IOHIDManager.h>
#define CAM 800 // camera panel is CAM x CAM, ink panel is 1000 x CAM
#define MAXSECS 90

void filmLog(const char *s); // PencilPad.m: notes an event in the CSV
@interface Quiet : NSPanel @end
@implementation Quiet - (BOOL)canBecomeKeyWindow { return NO; } @end // must never take the keyboard from PencilPad

int lidAngle(void) { // degrees, or -1 without a sensor
  static IOHIDDeviceRef dev; static BOOL tried;
  if (!tried) { tried = YES; IOHIDManagerRef m = IOHIDManagerCreate(0,0);
    IOHIDManagerSetDeviceMatching(m,(__bridge CFDictionaryRef)@{@kIOHIDDeviceUsagePageKey:@0x20,@kIOHIDDeviceUsageKey:@0x8A});
    NSSet *s = CFBridgingRelease(IOHIDManagerCopyDevices(m)); id d = s.anyObject;
    if (d && !IOHIDDeviceOpen((__bridge IOHIDDeviceRef)d,0)) dev = (IOHIDDeviceRef)CFBridgingRetain(d); }
  uint8_t r[8] = {0}; CFIndex l = sizeof r;
  return dev && !IOHIDDeviceGetReport(dev,kIOHIDReportTypeFeature,1,r,&l) && l>=3 ? (r[1]|r[2]<<8) : -1; }

@interface Film : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate> { @public NSView *pad; NSWindow *win; NSView *view; AVCaptureSession *ses; AVAssetWriter *wr; AVAssetWriterInput *in; AVAssetWriterInputPixelBufferAdaptor *ad;
  CIContext *ci; NSString *dir, *path, *camName; double t0, opened, seen; int lid, n, frames, takes; BOOL turn, phone; } @end
@implementation Film
- (BOOL)setup { // picks the camera and its tallest view; does not turn it on
  if (ses.running) [ses stopRunning]; ses = [AVCaptureSession new];
  AVCaptureDevice *cam = nil; AVCaptureDeviceDiscoverySession *ds = [AVCaptureDeviceDiscoverySession discoverySessionWithDeviceTypes:@[AVCaptureDeviceTypeBuiltInWideAngleCamera,AVCaptureDeviceTypeContinuityCamera,AVCaptureDeviceTypeExternal] mediaType:AVMediaTypeVideo position:AVCaptureDevicePositionUnspecified];
  for (AVCaptureDevice *d in ds.devices) if ((d.deviceType!=AVCaptureDeviceTypeBuiltInWideAngleCamera)==phone) { cam = d; break; }
  if (!cam) { printf("%s camera not found\n",phone?"iPhone":"Mac"); filmLog("camera_not_found"); return NO; }
  AVCaptureDevice.centerStageControlMode = AVCaptureCenterStageControlModeApp; AVCaptureDevice.centerStageEnabled = NO; // no auto-following
  NSError *e = nil; AVCaptureDeviceInput *i = [AVCaptureDeviceInput deviceInputWithDevice:cam error:&e];
  if (!i || ![ses canAddInput:i]) { printf("cannot use camera: %s\n",e.localizedDescription.UTF8String); filmLog("camera_refused"); return NO; }
  [ses addInput:i]; AVCaptureVideoDataOutput *o = [AVCaptureVideoDataOutput new]; o.videoSettings = @{(id)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_32BGRA)};
  o.alwaysDiscardsLateVideoFrames = YES; [o setSampleBufferDelegate:self queue:dispatch_get_main_queue()]; [ses addOutput:o];
  AVCaptureDeviceFormat *best = nil; int bh = 0; for (AVCaptureDeviceFormat *f in cam.formats) { CMVideoDimensions d = CMVideoFormatDescriptionGetDimensions(f.formatDescription);
    int s = MIN(d.width,d.height); if (s>bh && d.width>=d.height) { bh = s; best = f; } }
  if (best && [cam lockForConfiguration:nil]) { cam.activeFormat = best; [cam unlockForConfiguration]; }
  CMVideoDimensions d = CMVideoFormatDescriptionGetDimensions(cam.activeFormat.formatDescription); camName = cam.localizedName; turn = !phone;
  printf("camera: %s %dx%d\n",camName.UTF8String,d.width,d.height); fflush(stdout); opened = CFAbsoluteTimeGetCurrent(); seen = 0; filmLog(phone?"camera_iphone":"camera_mac"); return YES; }
- (CGImageRef)inkPanel CF_RETURNS_RETAINED {
  NSBitmapImageRep *b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:1000 pixelsHigh:666 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
  b.size = pad.bounds.size; [pad cacheDisplayInRect:pad.bounds toBitmapImageRep:b];
  CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef c = CGBitmapContextCreate(NULL,1000,CAM,8,0,cs,kCGImageAlphaPremultipliedLast); CGColorSpaceRelease(cs);
  CGContextSetGrayFillColor(c,0,1); CGContextFillRect(c,CGRectMake(0,0,1000,CAM)); CGFloat fw = MIN(1000,666*pad.bounds.size.width/pad.bounds.size.height); CGContextDrawImage(c,CGRectMake(0,0,fw,fw*pad.bounds.size.height/pad.bounds.size.width),b.CGImage);
  [NSGraphicsContext saveGraphicsState]; NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:c flipped:NO];
  [[NSString stringWithFormat:@"t %.2f    lid %d°    %@",CFAbsoluteTimeGetCurrent(),lid,wr?[NSString stringWithFormat:@"REC %.1fs",CFAbsoluteTimeGetCurrent()-t0]:@""] drawAtPoint:NSMakePoint(20,710) withAttributes:@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:34 weight:NSFontWeightMedium],NSForegroundColorAttributeName:NSColor.whiteColor}];
  [NSGraphicsContext restoreGraphicsState]; CGImageRef r = CGBitmapContextCreateImage(c); CGContextRelease(c); return r; }
- (void)frame:(CVPixelBufferRef)px {
  if (!seen) filmLog("camera_first_picture"); seen = CFAbsoluteTimeGetCurrent();
  if (n++%10==0) { lid = lidAngle(); win.title = [NSString stringWithFormat:@"%@%@ | lid %d° | R record, V switch camera, F flip",wr?@"● RECORDING | ":@"",camName,lid]; }
  CIImage *c = [CIImage imageWithCVPixelBuffer:px]; CGFloat w = c.extent.size.width, h = c.extent.size.height, s = CAM/MAX(w,h);
  if (turn) c = [c imageByApplyingTransform:CGAffineTransformMake(-1,0,0,-1,w,h)];
  c = [c imageByApplyingTransform:CGAffineTransformMake(s,0,0,s,(CAM-w*s)/2,(CAM-h*s)/2)];
  c = [c imageByCompositingOverImage:[[CIImage imageWithColor:CIColor.blackColor] imageByCroppingToRect:CGRectMake(0,0,CAM,CAM)]];
  CGImageRef g = [ci createCGImage:c fromRect:CGRectMake(0,0,CAM,CAM)]; view.layer.contents = (__bridge id)g; CGImageRelease(g);
  if (!wr) return; double t = CFAbsoluteTimeGetCurrent()-t0; if (t>MAXSECS) { [self stop]; return; }
  if (!in.readyForMoreMediaData) return;
  CVPixelBufferRef out = NULL; if (CVPixelBufferPoolCreatePixelBuffer(NULL,ad.pixelBufferPool,&out)) return;
  CGImageRef ink = [self inkPanel]; CIImage *k = [[CIImage imageWithCGImage:ink] imageByApplyingTransform:CGAffineTransformMakeTranslation(CAM,0)];
  [ci render:[k imageByCompositingOverImage:c] toCVPixelBuffer:out]; if ([ad appendPixelBuffer:out withPresentationTime:CMTimeMakeWithSeconds(t,600)]) frames++;
  CGImageRelease(ink); CVPixelBufferRelease(out); }
- (void)captureOutput:(AVCaptureOutput*)o didOutputSampleBuffer:(CMSampleBufferRef)b fromConnection:(AVCaptureConnection*)c { CVPixelBufferRef p = CMSampleBufferGetImageBuffer(b); if (p) @autoreleasepool { [self frame:p]; } }
- (void)start { path = [dir stringByAppendingFormat:@"/film-%.2f.mov",NSDate.date.timeIntervalSince1970]; NSError *e = nil;
  AVAssetWriter *a = [AVAssetWriter assetWriterWithURL:[NSURL fileURLWithPath:path] fileType:AVFileTypeQuickTimeMovie error:&e];
  in = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:@{AVVideoCodecKey:AVVideoCodecTypeH264,AVVideoWidthKey:@(CAM+1000),AVVideoHeightKey:@CAM,AVVideoCompressionPropertiesKey:@{AVVideoAverageBitRateKey:@6000000}}]; in.expectsMediaDataInRealTime = YES;
  ad = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:in sourcePixelBufferAttributes:@{(id)kCVPixelBufferPixelFormatTypeKey:@(kCVPixelFormatType_32BGRA),(id)kCVPixelBufferWidthKey:@(CAM+1000),(id)kCVPixelBufferHeightKey:@CAM}];
  [a addInput:in]; if (![a startWriting]) { printf("cannot record: %s\n",a.error.localizedDescription.UTF8String); filmLog("film_failed"); return; }
  [a startSessionAtSourceTime:kCMTimeZero]; t0 = CFAbsoluteTimeGetCurrent(); frames = 0; n = 0; wr = a; takes++; filmLog("film_start"); printf("recording started (stops by itself after %d s)\n",MAXSECS); fflush(stdout); }
- (void)stop { if (!wr) return; AVAssetWriter *a = wr; wr = nil; n = 0; filmLog("film_stop"); [in markAsFinished]; dispatch_semaphore_t s = dispatch_semaphore_create(0);
  [a finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(s); }]; dispatch_semaphore_wait(s,dispatch_time(DISPATCH_TIME_NOW,5*NSEC_PER_SEC));
  if (a.status==AVAssetWriterStatusCompleted) printf("saved %d frames to %s\n",frames,path.UTF8String); else printf("recording FAILED: %s\n",a.error.localizedDescription.UTF8String); fflush(stdout); NSBeep(); }
@end

static Film *film;
Film *filmMake(NSView *pad, NSString *dir) { film = [Film new]; film->pad = pad; film->dir = dir; film->ci = [CIContext context]; return film; }
BOOL filmOpen(NSView *pad, NSString *dir) { filmMake(pad,dir); if (![film setup]) return NO;
  film->win = [[Quiet alloc] initWithContentRect:NSMakeRect(20,60,420,420) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO]; film->win.releasedWhenClosed = NO;
  film->view = [[NSView alloc] initWithFrame:NSMakeRect(0,0,420,420)]; film->view.wantsLayer = YES; film->win.contentView = film->view; film->win.hidesOnDeactivate = NO; [film->win orderFront:nil];
  [film->ses startRunning]; return YES; }
void filmKey(unichar c) { if (!film) return; if (c=='r') { static double last; double t = CFAbsoluteTimeGetCurrent(); if (t-last<1) return; last = t; if (film->wr) [film stop]; else [film start]; } else if (c=='f') film->turn = !film->turn;
  else if (c=='v' && !film->wr) { film->phone = !film->phone; if (![film setup]) { film->phone = !film->phone; [film setup]; } [film->ses startRunning]; } }
void filmInk(void) { if (film && !film->wr && !film->takes && film->seen) [film start]; } // first stroke starts the first take
NSString *filmStatus(void) { if (!film) return nil; double t = CFAbsoluteTimeGetCurrent();
  if (t-MAX(film->seen,film->opened)>3) return @"CAMERA IS NOT SENDING PICTURES: press V to switch camera";
  if (film->wr) return [NSString stringWithFormat:@"● RECORDING %.0f s: press R to stop",t-film->t0];
  return film->takes ? @"VIDEO SAVED: press Q to quit, or R to record again" : @"NOT RECORDING YET: press R, or just start drawing"; }
void filmClose(void) { [film stop]; [film->ses stopRunning]; }

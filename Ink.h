// Ink over any app: the see-through layer, tools, the life-size box, the toolbar, and sending strokes to apps as a pen. Included by Type.h.
#include <CommonCrypto/CommonDigest.h>
enum { MARK, DRAW, WORDS }; enum { PEN, HIGH, ERASE };
#define MINE 0x50504431           // tags our own pen events, so the pointer lock lets them through
typedef struct { CGFloat x, y, w; } Dot; // screen points from the bottom left, and line width
@interface Mark : NSObject { @public NSData *d; int tool, col; BOOL hush; } @end // hush: made while a password field was active, so it never goes to disk
@implementation Mark @end
static CFMachPortRef keyTap; static double frameT; static BOOL pressed;
static NSPanel *glass, *bar; static NSView *inkView, *liveView, *barView; static NSMutableDictionary *inks, *undos; static NSString *front = @"none"; static int tool, colour = 1; static BOOL whole, whitePage, held, wasHeld, cand; static NSRect box; static CGPoint hold, boxPtr = {-1,-1}; static double firstT, landT0, landX, landY, clearT; static int lastN; static dispatch_queue_t penQ; static NSData *going;
static NSColor *inkColour(int i) { CGFloat c[5][3] = {{.08,.09,.11},{.10,.42,.98},{.90,.18,.16},{.10,.62,.32},{.98,.75,.05}}; return [NSColor colorWithSRGBRed:c[i][0] green:c[i][1] blue:c[i][2] alpha:1]; }
static NSRect desk; static void inkShow(void);   // the display the ink is on, in screen points
static NSMutableArray *marks(void) { return inks[front] ?: (inks[front] = [NSMutableArray array]); }
static void keep(void) { NSMutableArray *u = undos[front] ?: (undos[front] = [NSMutableArray array]); [u addObject:[marks() copy]]; if (u.count>60) [u removeObjectAtIndex:0]; }
static void undo(void) { NSMutableArray *u = undos[front]; if (!u.count) return; inks[front] = [u.lastObject mutableCopy]; [u removeLastObject]; inkShow(); }
static int mode(void) { int m = getenv("MODE") ? atoi(getenv("MODE")) : [[NSUserDefaults.standardUserDefaults dictionaryForKey:@"modes"][front] intValue]; return m==WORDS && !M.nets ? MARK : m; } // typing needs a trained reader
static void setMode(int m) { if (m==WORDS && !M.nets) { say(@"Typing needs a reader trained on your writing. See the README"); return; } NSMutableDictionary *d = [[NSUserDefaults.standardUserDefaults dictionaryForKey:@"modes"] mutableCopy] ?: [NSMutableDictionary dictionary]; d[front] = @(m); [NSUserDefaults.standardUserDefaults setObject:d forKey:@"modes"]; [pad clear]; seen = 0; guess = nil; }

// The same stroke, evenly spaced and lightly smoothed, in screen points. Uses the trimmed stroke unless trimming took a real piece of it.
static NSData *lastStroke(NSData *d) { const Pt *p = d.bytes; long n = d.length/sizeof(Pt), s = n-1; if (n<1) return nil; while (s>0 && !p[s].start) s--; return [d subdataWithRange:NSMakeRange(s*sizeof(Pt),(n-s)*sizeof(Pt))]; }
static CGFloat thick(double f) { return tool==HIGH && mode()==MARK ? 15 : 2.6*(.65+.9*MAX(0,MIN(1,(f-90)/330))); }
// The place a share v of the way from reading j to the next, on a curve that leaves and arrives in the direction of the readings around it. Straight pieces show when the pen is fast, and across a click.
static void between(const Pt *p, long n, long j, double v, double *o) { const Pt *P[4] = {p+MAX(0,j-1),p+j,p+MIN(n-1,j+1),p+MIN(n-1,j+2)}; double T = MAX(1e-3,P[2]->t-P[1]->t), a = P[1]->t-P[0]->t, b = P[3]->t-P[2]->t, m[2][2];
  double D[3][2]; for (int k=0;k<3;k++) { D[k][0] = (P[k+1]->x-P[k]->x)*MMX; D[k][1] = (P[k+1]->y-P[k]->y)*MMY; } double L = hypot(D[1][0],D[1][1]);
  for (int c=0;c<2;c++) { m[0][c] = a>1e-4?(D[0][c]/a*T+D[1][c]/T*a)/(a+T)*T:D[1][c]; m[1][c] = b>1e-4?(D[2][c]/b*T+D[1][c]/T*b)/(b+T)*T:D[1][c]; }
  for (int k=0;k<2;k++) { double l = hypot(m[k][0],m[k][1]), s = l>1.5*L?1.5*L/l:1; m[k][0] *= s; m[k][1] *= s; } double w = v*v, z = w*v;
  for (int c=0;c<2;c++) o[c] = (c?P[1]->y:P[1]->x)+((z-2*w+v)*m[0][c]+(3*w-2*z)*D[1][c]+(z-w)*m[1][c])/(c?MMY:MMX); }
static NSData *clean(NSData *d, double sigma) { const Pt *p = d.bytes; long n = d.length/sizeof(Pt); if (!n) return nil; double *L = malloc(n*sizeof *L); L[0] = 0; for (long i=1;i<n;i++) L[i] = L[i-1]+hypot((p[i].x-p[i-1].x)*MMX,(p[i].y-p[i-1].y)*MMY);
  long m = MAX(2,(long)(L[n-1]/.4)), j = 0; double *q = malloc(3*m*sizeof *q); for (long i=0;i<m;i++) { double u = L[n-1]*i/(m-1); while (j<n-2 && L[j+1]<u) j++; double v = n>1&&L[j+1]>L[j]?MAX(0,MIN(1,(u-L[j])/(L[j+1]-L[j]))):0; const Pt *a = p+j, *b = p+MIN(j+1,n-1); between(p,n,j,v,q+3*i); q[3*i+2] = a->f+(b->f-a->f)*v; }
  NSMutableData *o = [NSMutableData dataWithLength:m*sizeof(Dot)]; Dot *e = o.mutableBytes; int R = sigma>0?ceil(3*sigma/.4):0;
  for (long i=0;i<m;i++) { double s[3] = {0}, W = 0; int r = MIN(R,MIN(i,m-1-i)); for (int k=-r;k<=r;k++) { double g = exp(-.5*pow(k*.4/MAX(sigma,1e-6),2)); W += g; for (int c=0;c<3;c++) s[c] += g*q[3*(i+k)+c]; }   // the window narrows at the ends, so the ends stay put
    e[i] = (Dot){box.origin.x+s[0]/W*box.size.width,box.origin.y+s[1]/W*box.size.height,thick(s[2]/W)}; }
  free(L); free(q); return o; }
static NSRect bounds(NSData *d) { const Dot *p = d.bytes; long n = d.length/sizeof(Dot); CGFloat a=1e9,b=1e9,c=-1e9,e=-1e9; for (long i=0;i<n;i++) { a=MIN(a,p[i].x); b=MIN(b,p[i].y); c=MAX(c,p[i].x); e=MAX(e,p[i].y); } return n?NSInsetRect(NSMakeRect(a,b,c-a,e-b),-10,-10):NSZeroRect; }
static void paint(NSData *d, int tl, NSColor *c) { const Dot *p = d.bytes; long n = d.length/sizeof(Dot); if (!n) return; CGContextRef g = NSGraphicsContext.currentContext.CGContext; CGContextSaveGState(g); CGContextSetLineCap(g,kCGLineCapRound); CGContextSetLineJoin(g,kCGLineJoinRound); CGContextSetStrokeColorWithColor(g,[tl==HIGH?[c colorWithAlphaComponent:.35]:c CGColor]);
  #define MID(a,b) ((p[a].x+p[b].x)/2),((p[a].y+p[b].y)/2)
  if (n<3) { CGContextSetLineWidth(g,p[0].w); CGContextMoveToPoint(g,p[0].x,p[0].y); CGContextAddLineToPoint(g,p[n-1].x+.01,p[n-1].y); CGContextStrokePath(g); }
  else if (tl==HIGH) { CGContextSetLineWidth(g,p[0].w); CGContextMoveToPoint(g,p[0].x,p[0].y); for (long i=1;i<n-1;i++) CGContextAddQuadCurveToPoint(g,p[i].x,p[i].y,MID(i,i+1)); CGContextAddLineToPoint(g,p[n-1].x,p[n-1].y); CGContextStrokePath(g); }
  else for (long i=0;i<n-1;i++) { CGContextSetLineWidth(g,p[i].w); if (i) { CGContextMoveToPoint(g,MID(i-1,i)); CGContextAddQuadCurveToPoint(g,p[i].x,p[i].y,MID(i,i+1)); } else { CGContextMoveToPoint(g,p[0].x,p[0].y); CGContextAddLineToPoint(g,MID(0,1)); } if (i==n-2) CGContextAddLineToPoint(g,p[n-1].x,p[n-1].y); CGContextStrokePath(g); }
  CGContextRestoreGState(g); }
static void paintMarks(void) { for (int pass=0;pass<2;pass++) for (Mark *m in inks[front]) if ((m->tool!=HIGH)==pass) paint(m->d,m->tool,inkColour(m->col)); } // highlighter under the pen
// Finished ink is kept as a picture, so a new stroke costs one stroke and not all of them. The picture knows which marks are in it and mends only where that differs from
// the marks there are now, so undo, erase, clear and changing app need nothing special. Another display or sharpness starts it afresh.
static CGContextRef inkPic; static NSArray *inkIn; static CGFloat inkScale; static NSRect inkDesk;
static void inkDrop(void) { CGContextRelease(inkPic); inkPic = NULL; }
static NSRect inkMend(CGFloat scale) { NSArray *now = [inks[front] copy] ?: @[]; NSRect d = NSZeroRect; BOOL fresh = !inkPic || scale!=inkScale || !NSEqualRects(desk,inkDesk);
  if (fresh) { inkDrop(); inkScale = scale; inkDesk = desk; inkIn = @[]; CGColorSpaceRef c = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); inkPic = CGBitmapContextCreate(NULL,ceil(desk.size.width*scale),ceil(desk.size.height*scale),8,0,c,kCGImageAlphaPremultipliedFirst|kCGBitmapByteOrder32Host); CGColorSpaceRelease(c); if (!inkPic) return desk; CGContextScaleCTM(inkPic,scale,scale); CGContextTranslateCTM(inkPic,-desk.origin.x,-desk.origin.y); }
  NSSet *was = [NSSet setWithArray:inkIn], *is = [NSSet setWithArray:now]; BOOL top = YES; for (Mark *m in inkIn) if (![is containsObject:m]) { top = NO; d = NSUnionRect(d,bounds(m->d)); }
  long i = 0; for (Mark *m in now) { if (![was containsObject:m]) { d = NSUnionRect(d,bounds(m->d)); top &= m->tool!=HIGH && i>=inkIn.count; } i++; }
  if (!NSIsEmptyRect(d)) { [NSGraphicsContext saveGraphicsState]; NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:inkPic flipped:NO]; CGContextSaveGState(inkPic); d = NSIntegralRect(d);
    if (top) { for (long k=inkIn.count;k<now.count;k++) { Mark *m = now[k]; paint(m->d,m->tool,inkColour(m->col)); } }   // only new pen strokes, which lie above everything
    else { CGContextClipToRect(inkPic,d); CGContextClearRect(inkPic,d); for (int pass=0;pass<2;pass++) for (Mark *m in now) if ((m->tool!=HIGH)==pass && NSIntersectsRect(bounds(m->d),d)) paint(m->d,m->tool,inkColour(m->col)); }
    CGContextRestoreGState(inkPic); [NSGraphicsContext restoreGraphicsState]; }
  inkIn = now; return fresh ? desk : d; }
static CGFloat sharp(void) { return inkView.window.backingScaleFactor ?: 2; }
// Marks are saved a few seconds after a change and when the app quits, one file for each app that was written on, so only that one is written again. Only this user can read them. Clearing the marks removes the file.
#define MOST 1000 // marks saved for each app, the newest
static BOOL write_all(int o, NSData *b) { const char *p = b.bytes; size_t n = b.length; while (n) { ssize_t k = write(o,p,n); if (k<=0) return NO; p += k; n -= k; } return YES; }
static NSString *inkDir; static NSMutableSet *unsaved; static dispatch_queue_t saveQ; static BOOL saveSoon; static int secure = -1; // tests only: pretend a password field is active or not
static BOOL secret(void) { return secure>=0 ? secure : !dry && IsSecureEventInputEnabled(); }
static NSString *support(void) { NSString *d = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/PencilPad"]; [NSFileManager.defaultManager createDirectoryAtPath:d withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:nil]; return d; }
static NSString *inkFile(NSString *f) { unsigned char h[CC_SHA256_DIGEST_LENGTH]; NSData *d = [f dataUsingEncoding:NSUTF8StringEncoding]; CC_SHA256(d.bytes,(CC_LONG)d.length,h); NSMutableString *n = [NSMutableString string]; for (int i=0;i<16;i++) [n appendFormat:@"%02x",h[i]]; return [[inkDir stringByAppendingPathComponent:n] stringByAppendingString:@".ink"]; } // a hash: names may be long, or differ only in capitals. The name itself is inside
static BOOL saveFailed; static void saveInk(BOOL wait);
static void saveLater(NSString *f) { if (!inkDir) return; [unsaved = unsaved ?: [NSMutableSet set] addObject:f]; if (saveSoon) return; saveSoon = YES; dispatch_after(dispatch_time(DISPATCH_TIME_NOW,5*NSEC_PER_SEC),dispatch_get_main_queue(),^{ if (saveSoon) saveInk(NO); }); }
static void saveInk(BOOL wait) { saveSoon = NO; if (!inkDir) return; if (!saveQ) saveQ = dispatch_queue_create("save",NULL); for (NSString *f in unsaved) { NSMutableArray *a = [NSMutableArray array]; for (Mark *m in inks[f]) if (!m->hush) [a addObject:@[m->d,@(m->tool),@(m->col)]]; if (a.count>MOST) [a removeObjectsInRange:NSMakeRange(0,a.count-MOST)]; NSString *to = inkFile(f);
  void (^write)(void) = ^{ const char *n = [to stringByAppendingString:@".new"].fileSystemRepresentation; BOOL ok = !unlink(n) || errno==ENOENT; if (!a.count) ok &= !unlink(to.fileSystemRepresentation) || errno==ENOENT; else { NSData *b = [NSPropertyListSerialization dataWithPropertyList:@{f:a} format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil]; int o = open(n,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600); ok = o>=0 && b.length && write_all(o,b); if (o>=0) close(o); ok = ok && !rename(n,to.fileSystemRepresentation); if (!ok) unlink(n); }
    if (!ok) { saveFailed = YES; dispatch_async(dispatch_get_main_queue(),^{ saveLater(f); }); } }; // try again in a while
  dispatch_async(saveQ,write); } [unsaved removeAllObjects]; if (wait) dispatch_sync(saveQ,^{}); }
static BOOL loadFile(NSString *path, BOOL named) { NSData *b = [NSData dataWithContentsOfFile:path]; NSDictionary *all = b ? [NSPropertyListSerialization propertyListWithData:b options:0 format:NULL error:nil] : nil; if (![all isKindOfClass:NSDictionary.class] || named!=(all.count==1 && [inkFile(all.allKeys[0]) isEqual:path])) return NO;
  for (NSString *f in all) { if (!named && inks[f]) continue; NSMutableArray *o = [NSMutableArray array]; if ([all[f] isKindOfClass:NSArray.class]) for (NSArray *a in all[f]) { if (![a isKindOfClass:NSArray.class] || a.count!=3 || ![a[0] isKindOfClass:NSData.class] || ![a[1] isKindOfClass:NSNumber.class] || ![a[2] isKindOfClass:NSNumber.class]) continue; // a damaged file must not stop the app
    Mark *m = [Mark new]; m->d = a[0]; m->tool = [a[1] intValue]; m->col = [a[2] intValue]; const Dot *p = m->d.bytes; long n = m->d.length/sizeof(Dot); BOOL ok = n && m->d.length%sizeof(Dot)==0 && (m->tool==PEN || m->tool==HIGH) && m->col>=0 && m->col<5; for (long i=0;i<n && ok;i++) ok = fabs(p[i].x)<1e5 && fabs(p[i].y)<1e5 && p[i].w>0 && p[i].w<100; if (ok) [o addObject:m]; } if (o.count) { inks[f] = o; if (!named) [unsaved = unsaved ?: [NSMutableSet set] addObject:f]; } } return YES; }
// Files under any other name are from an earlier version: take them in once, save them under the right name, and only then delete them.
static void loadInk(void) { NSMutableArray *old = [NSMutableArray array]; for (int named=1;named>=0;named--) for (NSString *n in [NSFileManager.defaultManager contentsOfDirectoryAtPath:inkDir error:nil]) if ([n hasSuffix:@".ink"] || [n isEqual:@"ink.plist"]) { NSString *p = [inkDir stringByAppendingPathComponent:n]; if (loadFile(p,named) && !named) [old addObject:p]; }
  if (!old.count) return; saveFailed = NO; saveInk(YES); if (!saveFailed) for (NSString *p in old) unlink(p.fileSystemRepresentation); }
static void inkShow(void) { saveLater(front); if (dry) return; NSRect d = inkMend(sharp()); if (!NSIsEmptyRect(d)) [inkView setNeedsDisplayInRect:d]; }   // after any change to the marks
static void copyInk(void) { NSRect r = NSZeroRect; for (Mark *m in marks()) r = NSUnionRect(r,bounds(m->d)); if (NSIsEmptyRect(r)) { say(@"No ink to copy"); return; } r = NSIntegralRect(NSInsetRect(r,-12,-12)); NSBitmapImageRep *b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:r.size.width*2 pixelsHigh:r.size.height*2 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0]; b.size = r.size;
  [NSGraphicsContext saveGraphicsState]; NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:b]; [NSColor.whiteColor setFill]; NSRectFill(NSMakeRect(0,0,r.size.width,r.size.height)); CGContextTranslateCTM(NSGraphicsContext.currentContext.CGContext,-r.origin.x,-r.origin.y); paintMarks(); [NSGraphicsContext restoreGraphicsState];
  NSData *png = [b representationUsingType:NSBitmapImageFileTypePNG properties:@{}]; if (dry) { [png writeToFile:@(getenv("COPY")?:"/dev/null") atomically:NO]; return; } NSPasteboard *q = NSPasteboard.generalPasteboard; [q clearContents]; [q setData:png forType:NSPasteboardTypePNG]; say(@"Ink copied. Paste it with Command-V"); }

// Sends one finished stroke to the app underneath as a pen: touch down, drag with pressure, lift.
static int PACE;
static void penEvent(CGEventType k, CGPoint p, double f) { CGEventRef e = CGEventCreateMouseEvent(NULL,k,p,kCGMouseButtonLeft); CGEventSetFlags(e,0); CGEventSetIntegerValueField(e,kCGEventSourceUserData,MINE); if (!getenv("PLAIN")) { CGEventSetIntegerValueField(e,kCGMouseEventSubtype,kCGEventMouseSubtypeTabletPoint); CGEventSetDoubleValueField(e,kCGTabletEventPointPressure,f); CGEventSetIntegerValueField(e,kCGTabletEventDeviceID,7); } CGEventSetDoubleValueField(e,kCGMouseEventPressure,f); CGEventPost(kCGHIDEventTap,e); CFRelease(e); usleep(PACE); }
static void penNear(BOOL in, BOOL rub) { CGEventRef e = CGEventCreate(NULL); CGEventSetType(e,kCGEventTabletProximity); CGEventSetIntegerValueField(e,kCGEventSourceUserData,MINE); CGEventSetIntegerValueField(e,kCGTabletProximityEventEnterProximity,in); CGEventSetIntegerValueField(e,kCGTabletProximityEventPointerType,rub?3:1); CGEventSetIntegerValueField(e,kCGTabletProximityEventDeviceID,7); CGEventPost(kCGHIDEventTap,e); CFRelease(e); usleep(2000); }
// Apps read about one point per 4 ms and drop the rest, so send only the points that matter: those that bend the line, and one every 14 points of length.
static double SLIP = .35; static int PACE = 4000; // microseconds
static void corners(const Dot *p, long a, long b, char *k) { double dx = p[b].x-p[a].x, dy = p[b].y-p[a].y, L = MAX(hypot(dx,dy),1e-6), worst = 0; long at = -1; for (long i=a+1;i<b;i++) { double t = MAX(0,MIN(1,((p[i].x-p[a].x)*dx+(p[i].y-p[a].y)*dy)/L/L)), d = hypot(p[i].x-p[a].x-t*dx,p[i].y-p[a].y-t*dy); if (d>worst) { worst = d; at = i; } } if (at>0 && (worst>SLIP || L>14)) { if (worst<=SLIP) at = (a+b)/2; k[at] = 1; corners(p,a,at,k); corners(p,at,b,k); } }
static NSData *fewer(NSData *d) { const Dot *p = d.bytes; long n = d.length/sizeof(Dot); if (n<3) return d; char *k = calloc(n,1); k[0] = k[n-1] = 1; corners(p,0,n-1,k); if (hypot(p[0].x-p[n-1].x,p[0].y-p[n-1].y)<1) { k[n/2] = 1; corners(p,0,n/2,k); corners(p,n/2,n-1,k); } NSMutableData *o = [NSMutableData data]; for (long i=0;i<n;i++) if (k[i]) [o appendBytes:p+i length:sizeof(Dot)]; free(k); return o; }
static void sendStroke(NSData *d) { if (!penQ) penQ = dispatch_queue_create("pen",NULL); CGFloat H = NSScreen.screens[0].frame.size.height; CGPoint back = hold; going = d; BOOL rub = tool==ERASE;
  if (getenv("DUMPINK")) { FILE *f = fopen(getenv("DUMPINK"),"a"); const Dot *p = d.bytes; for (long i=0;i<d.length/sizeof(Dot);i++) fprintf(f,"%s%.1f,%.1f",i?" ":"",p[i].x,H-p[i].y); fputs("\n",f); fclose(f); } // tests only
  dispatch_async(penQ,^{ NSData *s = fewer(d); const Dot *p = s.bytes; long n = s.length/sizeof(Dot); BOOL pen = !getenv("PLAIN");
    #define PRESS(i) MAX(.1,MIN(1,.15+.8*(p[i].w/2.6-.65)/.9))
    #define AT(i) CGPointMake(p[i].x,H-p[i].y)
    if (pen) penNear(YES,rub); penEvent(kCGEventMouseMoved,AT(0),0); usleep(16000);   // let the app see the pen arrive before it touches, or it joins this stroke to the last
    penEvent(kCGEventLeftMouseDown,AT(0),PRESS(0)); for (long i=1;i<n;i++) penEvent(kCGEventLeftMouseDragged,AT(i),PRESS(i)); penEvent(kCGEventLeftMouseUp,AT(n-1),0); if (pen) penNear(NO,rub); usleep(8000); CGWarpMouseCursorPosition(back);
    #undef AT
    dispatch_async(dispatch_get_main_queue(),^{ if (going==d) going = nil; liveView.needsDisplay = YES; }); }); }

// The resting finger: landing in a bottom corner and pressing there turns the trackpad into paper. Anywhere else it stays a normal trackpad.
static CGFloat deskMM; static CGDirectDisplayID deskID; static CGFloat barWidth(void); static CGFloat barTop; // the ink's display: its width in mm, and which one it is
static CGFloat topY(void) { return NSScreen.screens.count ? NSScreen.screens[0].frame.size.height : desk.size.height; } // the pointer counts down from the top of the main display, windows count up from its bottom
static void placeBox(void) { NSRect s = desk; CGFloat k = whole ? MIN(s.size.width/MMX,s.size.height/MMY) : s.size.width/MAX(1,deskMM), w = k*MMX, h = k*MMY, x = whole?NSMidX(s)-w/2:boxPtr.x-w/2, y = whole?NSMidY(s)-h/2:topY()-boxPtr.y-h/2; box = NSMakeRect(MAX(s.origin.x,MIN(NSMaxX(s)-w,x)),MAX(s.origin.y,MIN(NSMaxY(s)-h,y)),w,h); }
static CGDirectDisplayID idOf(NSScreen *s) { return [s.deviceDescription[@"NSScreenNumber"] unsignedIntValue]; }
static long deskAt(CGPoint p, const NSRect *r, long n, CGFloat top) { for (long i=0;i<n;i++) if (p.x>=NSMinX(r[i]) && p.x<NSMaxX(r[i]) && top-p.y>NSMinY(r[i]) && top-p.y<=NSMaxY(r[i])) return i; return 0; }
static NSScreen *screenAt(CGPoint p) { NSArray *a = NSScreen.screens; NSRect r[16]; long n = MIN(16,a.count); for (long i=0;i<n;i++) r[i] = [a[i] frame]; return n ? a[deskAt(p,r,n,topY())] : nil; }
static void useScreen(NSScreen *s) { if (!s) return; desk = s.frame; deskID = idOf(s); deskMM = CGDisplayScreenSize(deskID).width; [glass setFrame:desk display:NO]; for (NSView *v in @[inkView,liveView]) { [v setFrame:NSMakeRect(0,0,desk.size.width,desk.size.height)]; [v setBounds:desk]; v.needsDisplay = YES; } // both draw in screen points
  CGFloat w = barWidth(), low = s.visibleFrame.origin.y+10; barTop = low+44; [bar setFrame:NSMakeRect(NSMidX(desk)-w/2,low,w,44) display:YES]; }
static CGPoint pointer(void) { CGEventRef e = CGEventCreate(NULL); CGPoint p = CGEventGetLocation(e); CFRelease(e); return p; }
// A click in a corner is held back until it is clear what the finger is doing: a quick one is passed on, one that comes from settling down to write is not.
static CGEventRef early; static double earlyT; static BOOL owed; static NSMutableArray *posted; // owed: we sent the button-down ourselves, so its real up must follow through the same door or it may arrive first. Tests look at `posted`
static void post(CGEventRef e) { CGEventSetIntegerValueField(e,kCGEventSourceUserData,MINE); if (dry) [posted addObject:@(CGEventGetType(e))]; else CGEventPost(kCGHIDEventTap,e); }
static void clickLater(BOOL real) { if (!early) return; if (real) { post(early); pressed = owed = YES; } CFRelease(early); early = NULL; }
static void letGo(void);
static BOOL refit; // a display changed during a hold: wait for the finger to lift
static void screensChanged(void) { if (held) { refit = YES; return; } refit = NO; letGo(); NSScreen *s = nil; for (NSScreen *q in NSScreen.screens) if (idOf(q)==deskID) s = q; useScreen(s ?: NSScreen.screens.firstObject); placeBox(); } // a display was added, removed or resized
static void letGo(void) { clickLater(YES); if (held) clickOn(); cand = held = NO; if (keyTap) CGEventTapEnable(keyTap,false); liveView.needsDisplay = barView.needsDisplay = YES; if (refit) screensChanged(); }
static BOOL boxSet, firm; // the box has its place for this session; the finger has been firm enough during this hold
static NSString *hint(void) { if (!held) firm = NO; else if (pad->b0>=FIRM) firm = YES; // what is wrong, if anything. Never while writing, except the one thing that stops the ink
  if (pad->hand) return @"Your writing hand is touching the trackpad"; if (pad->down || pad->clk-pad->inkT<3) return nil; if (pad->b0<(firm?.7:1)*FIRM) return @"Press your resting finger firmer"; return pad->dt>.02 && pad->clk-pad->stillT>2.5 ? @"Roll your resting finger a tiny bit" : nil; } // only if readings really come slowly: rolling bends the ink
static double limpT; // since when there has been no push at all; 0 while there is some
static void look(double t) { [pad settle:t]; if (held && !pad->down && limpT && t-limpT>.3) { letGo(); lastN = 0; } // still listed, but not pressing: gone. If it does press again, it counts as a new landing
  if (early && t-earlyT>.3) clickLater(YES); if (held || cand ? !pad->anchor || (!held && pad->hand) : NO) letGo(); } // the hold lasts as long as the pad believes in the finger, so both ride through the same flickers
static void fingerAt(int n, double x, double y, double t) { frameT = t; // `look` ends a rest, settled or not, once the pad stops believing in the finger. If it flickers while settling, the wait starts again
  if (lastN!=1 && n==1 && !held && CORNER(x,y)) { cand = YES; landT0 = firstT = t; landX = x; landY = y; if (!dry) hold = pointer(); }
  else if (cand && !held && n==1 && CORNER(x,y)) { if (hypot((x-landX)*MMX,(y-landY)*MMY)>2) { if (!dry && t-firstT>.4) hold = pointer(); landT0 = t; landX = x; landY = y; } } // still sliding: wait until it rests
  lastN = n; }
static void pressAt(double f, double t) { limpT = f>=5 ? 0 : limpT ?: t; if (!cand || held || lastN!=1 || pad->waiting || !pad->anchor || pad->hand || pressed || owed || f<40 || t-landT0<.12) return; held = wasHeld = YES; clickLater(NO); if (setClick) setClick(trackpad,false); if (keyTap) CGEventTapEnable(keyTap,true); if (!dry) CGWarpMouseCursorPosition(hold); if (!dry) { NSScreen *s = screenAt(hold); if (s && idOf(s)!=deskID) { useScreen(s); boxSet = NO; } } if (!boxSet) { boxSet = YES; boxPtr = hold; } placeBox(); } // the box stays where it was first put, until B

static void eraseAlong(NSData *d) { const Dot *p = d.bytes; long n = d.length/sizeof(Dot); NSMutableArray *gone = [NSMutableArray array]; for (Mark *m in marks()) { NSRect r = NSInsetRect(bounds(m->d),-6,-6); BOOL hit = NO; for (long i=0;i<n && !hit;i++) if (NSPointInRect(NSMakePoint(p[i].x,p[i].y),r)) { const Dot *q = m->d.bytes; for (long k=0;k<m->d.length/sizeof(Dot);k++) if (hypot(q[k].x-p[i].x,q[k].y-p[i].y)<9+q[k].w/2) { hit = YES; break; } } if (hit) [gone addObject:m]; }
  if (gone.count) { keep(); [marks() removeObjectsInArray:gone]; inkShow(); } }
static NSPoint sentEnd; static NSString *sentApp;   // where the last stroke sent to an app ended, and which app
static BOOL lastEnd(NSPoint *e) { // the exact last point of the last finished stroke
  if (mode()==DRAW) { *e = sentEnd; return [sentApp isEqual:front]; } Mark *k = marks().lastObject; if (!k || !k->d.length) return NO; NSData *d = k->d; const Dot *p = (const Dot*)d.bytes+d.length/sizeof(Dot)-1; *e = NSMakePoint(p->x,p->y); return YES; }
static BOOL hushed, leaving; // a password field was active during this stroke; the app is being left
static void inkAt(double t) { // called 60 times a second in Mark and Draw
  hushed |= secret(); if (pad->down) { if (held && tool==ERASE && mode()==MARK) eraseAlong(clean(lastStroke(pad->pts),0)); return; }
  BOOL hush = hushed; hushed = NO; if (!pad->drawn.length) return; if (!wasHeld) { [pad clear]; return; }
  // everything finished since the last call, oldest first
  const Pt *p = pad->drawn.bytes; long n = pad->drawn.length/sizeof(Pt), a = 0;
  while (a<n) { long b = a+1; while (b<n && !p[b].start) b++; NSData *s = [NSData dataWithBytes:p+a length:(b-a)*sizeof(Pt)]; a = b;
    NSData *d = clean(s,0); if (!d) continue; if (mode()==MARK && tool==ERASE) { eraseAlong(d); continue; }
    if (mode()==DRAW && tool==ERASE && (hush || leaving)) continue; if (mode()==DRAW && hush) say(@"Password field: kept as a mark, not drawn in the app");
    if (mode()==DRAW && !hush && !leaving) { const Dot *z = (const Dot*)d.bytes+d.length/sizeof(Dot)-1; sentEnd = NSMakePoint(z->x,z->y); sentApp = front; dry ? (void)(going = d) : sendStroke(d); continue; }
    static BOOL told; if (hush && !told && mode()==MARK) { told = YES; say(@"A password field is active: ink made now is not saved for later"); }
    Mark *k = [Mark new]; k->d = d; k->tool = mode()==DRAW ? PEN : tool; k->col = colour; k->hush = hush; keep(); [marks() addObject:k]; inkShow(); }
  [pad clear]; }
static void lastInk(void) { [pad finish]; if (mode()!=WORDS) inkAt(pad->clk); } // the stroke in progress, before something ends it
static void switchTo(NSString *f) { if ([f isEqual:front]) return; if (writing) { leaving = YES; lastInk(); leaving = NO; } front = f; whitePage = NO; [pad clear]; seen = 0; guess = nil; } // a Draw stroke cut off here stays as a mark in the app it was made in

@interface InkView : NSView @end
@implementation InkView - (void)drawRect:(NSRect)r { if (whitePage) { [NSColor.whiteColor setFill]; NSRectFill(r); } inkMend(sharp()); if (!inkPic) { paintMarks(); return; } CGContextRef g = NSGraphicsContext.currentContext.CGContext; CGContextSaveGState(g); CGContextClipToRect(g,r); CGImageRef i = CGBitmapContextCreateImage(inkPic); CGContextDrawImage(g,desk,i); CGImageRelease(i); CGContextRestoreGState(g); } @end
static double slowFrame;
static void pill(NSString *s, CGFloat x, CGFloat y) { NSDictionary *a = @{NSFontAttributeName:[NSFont systemFontOfSize:13 weight:NSFontWeightMedium],NSForegroundColorAttributeName:NSColor.whiteColor}; NSSize z = [s sizeWithAttributes:a]; [[NSColor colorWithWhite:.12 alpha:.88] setFill]; [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x-z.width/2-12,y-z.height/2-6,z.width+24,z.height+12) xRadius:13 yRadius:13] fill]; [s drawAtPoint:NSMakePoint(x-z.width/2,y-z.height/2) withAttributes:a]; }
static void faint(NSData *d, int tl, NSColor *c) { CGContextRef g = NSGraphicsContext.currentContext.CGContext; CGContextSaveGState(g); CGContextSetAlpha(g,.6); CGContextBeginTransparencyLayer(g,NULL); paint(d,tl,c); CGContextEndTransparencyLayer(g); CGContextRestoreGState(g); } // a stroke not finished yet
static void ring(NSPoint c, double r, NSColor *k, BOOL full) { NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x-r,c.y-r,2*r,2*r)]; [NSColor.whiteColor setStroke]; o.lineWidth = full?2:4; [o stroke]; if (full) { [k setFill]; [o fill]; } else { [k setStroke]; o.lineWidth = 2; [o stroke]; } }
@interface LiveView : NSView @end
@implementation LiveView - (void)drawRect:(NSRect)r { double z = CFAbsoluteTimeGetCurrent(); [self draw]; slowFrame = MAX(slowFrame,CFAbsoluteTimeGetCurrent()-z); }
- (void)draw { double now = CFAbsoluteTimeGetCurrent(); if (now-noteT<4 && mode()!=WORDS) pill(note,NSMidX(self.bounds),barTop+22);
  if (mode()==WORDS) return; if (going) faint(going,PEN,inkColour(colour)); if (!held) return; NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(box,1,1) xRadius:14 yRadius:14]; [[NSColor colorWithWhite:.5 alpha:.05] setFill]; [b fill]; [[NSColor.systemBlueColor colorWithAlphaComponent:.55] setStroke]; b.lineWidth = 1.5; [b stroke]; NSString *h = hint(); if (h) pill(h,NSMidX(box),NSMaxY(box)-24);
  BOOL seen = pad->clk-pad->pt<.12, ready = !pad->hand && pad->b0>=FIRM; // tracking state: amber = not ready, green = ready, blue = Pencil felt
  ring(NSMakePoint(NSMinX(box)+16,NSMaxY(box)-16),5,!ready?NSColor.systemOrangeColor:pad->down||seen?NSColor.systemBlueColor:NSColor.systemGreenColor,YES);
  NSPoint e; if (!pad->down && lastEnd(&e)) { ring(e,7,inkColour(colour),NO); ring(e,1.5,inkColour(colour),YES); }      // the last stroke ended here
  if (pad->down) { NSMutableData *u = [lastStroke(pad->pts) mutableCopy]; NSData *k = inkStroke(u.bytes,u.length/sizeof(Pt),pad->anchor,pad->ax,pad->ay); NSData *d = clean(k,0); if (tool==ERASE) { const Dot *p = d.bytes; long n = d.length/sizeof(Dot); if (n) { NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(p[n-1].x-10,p[n-1].y-10,20,20)]; [NSColor.systemRedColor setStroke]; [o stroke]; } } else { faint(d,mode()==MARK?tool:PEN,inkColour(colour)); long n = d.length/sizeof(Dot); if (n) { const Dot *p = (const Dot*)d.bytes+n-1; ring(NSMakePoint(p->x,p->y),4,inkColour(colour),YES); } } }  // unfinished: lighter, with a dot at the tip
  else if (pad->clk-pad->pt<.12) { NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(box.origin.x+pad->px*box.size.width-4,box.origin.y+pad->py*box.size.height-4,8,8)]; [inkColour(colour) setStroke]; [o stroke]; } } @end // light press: shows where the Pencil is

static const struct { const char *sym, *tip; unichar key; } btn[] = { {"highlighter","Mark",'m'},{"pencil.and.outline","Draw in app",'d'},{"character.cursor.ibeam","Type",'t'},{0},{"pencil.tip","Pen",'p'},{"pencil.line","Highlighter",'h'},{"eraser","Eraser",'e'},{0},{"1",0,'1'},{"2",0,'2'},{"3",0,'3'},{"4",0,'4'},{"5",0,'5'},{0},{"arrow.uturn.backward","Undo",'z'},{"doc.on.doc","Copy",'c'},{"trash","Clear",'x'},{0},{"arrow.up.left.and.arrow.down.right","Whole screen",'f'},{"rectangle.fill","White page",'w'} };
#define NB (int)(sizeof btn/sizeof *btn)
static void wordKeys(BOOL on);
static void refresh(void) { if (!glass) return; inkView.needsDisplay = liveView.needsDisplay = barView.needsDisplay = YES; glass.ignoresMouseEvents = !whitePage; if (writing && mode()==WORDS) [strip orderFrontRegardless]; else [strip orderOut:nil]; wordKeys(writing && mode()==WORDS); }
static BOOL inkKey(unichar c, BOOL click) { int m = mode(); switch (c) { case 'm': setMode(MARK); break; case 'd': setMode(DRAW); break; case 't': setMode(WORDS); break; case 'p': tool = PEN; break; case 'h': tool = HIGH; colour = 4; break; case 'e': tool = ERASE; break; case '1': case '2': case '3': case '4': case '5': colour = c-'1'; break;
    case 'z': if (m==DRAW) { if (!dry) for (int d=1;d>=0;d--) { CGEventRef e = CGEventCreateKeyboardEvent(NULL,kVK_ANSI_Z,d); CGEventSetFlags(e,kCGEventFlagMaskCommand); CGEventSetIntegerValueField(e,kCGEventSourceUserData,MINE); CGEventPost(kCGHIDEventTap,e); CFRelease(e); } } else undo(); break;
    case 'c': copyInk(); break; case 'x': if (!marks().count) break; if (click || CFAbsoluteTimeGetCurrent()-clearT<2) { keep(); [marks() removeAllObjects]; inkShow(); } else { clearT = CFAbsoluteTimeGetCurrent(); say(@"Press X again to clear"); } break;
    case 'f': whole = !whole; if (!dry) [NSUserDefaults.standardUserDefaults setBool:whole forKey:@"whole"]; placeBox(); break; case 'b': boxPtr = hold; placeBox(); break; case 'w': whitePage = !whitePage; break; default: return NO; }
  if (colour==4 && c=='p') colour = 1; refresh(); return YES; }
@interface BarView : NSView @end
@implementation BarView - (BOOL)acceptsFirstMouse:(NSEvent*)e { return YES; }
- (int)at:(CGFloat)x { CGFloat a = 34; for (int i=0;i<NB;i++) { CGFloat w = btn[i].sym?30:12; if (btn[i].sym && x>=a && x<a+w) return i; a += w; } return -1; }
- (void)mouseDown:(NSEvent*)e { int i = [self at:[self convertPoint:e.locationInWindow fromView:nil].x]; if (i>=0) inkKey(btn[i].key,YES); else { [self.window performWindowDragWithEvent:e]; barTop = NSMaxY(self.window.frame); } }
- (void)drawRect:(NSRect)r { CGFloat H = self.bounds.size.height, a = 34; BOOL ok = held && !pad->hand && pad->b0>=FIRM; [(held?ok?NSColor.systemGreenColor:NSColor.systemOrangeColor:NSColor.tertiaryLabelColor) setFill]; [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(15,H/2-5,10,10)] fill]; int m = mode();
  for (int i=0;i<NB;i++) { CGFloat w = btn[i].sym?30:12; unichar c = btn[i].key; if (!btn[i].sym) { [NSColor.separatorColor setFill]; NSRectFill(NSMakeRect(a+5.5,11,1,H-22)); a += w; continue; } NSRect q = NSMakeRect(a+1,H/2-14,28,28);
    BOOL on = (c=='m'&&m==MARK)||(c=='d'&&m==DRAW)||(c=='t'&&m==WORDS)||(m==MARK&&((c=='p'&&tool==PEN)||(c=='h'&&tool==HIGH)||(c=='e'&&tool==ERASE)))||(c=='f'&&whole)||(c=='w'&&whitePage);
    if (c>='1'&&c<='5') { [inkColour(c-'1') setFill]; NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(q,7,7)]; [o fill]; [[NSColor.labelColor colorWithAlphaComponent:.3] setStroke]; [o stroke]; if (colour==c-'1') { NSBezierPath *z = [NSBezierPath bezierPathWithOvalInRect:NSInsetRect(q,3.5,3.5)]; z.lineWidth = 2; [NSColor.labelColor setStroke]; [z stroke]; } }
    else { if (on) { [NSColor.controlAccentColor setFill]; [[NSBezierPath bezierPathWithRoundedRect:q xRadius:8 yRadius:8] fill]; } NSImage *g = [[NSImage imageWithSystemSymbolName:@(btn[i].sym) accessibilityDescription:@(btn[i].tip)] imageWithSymbolConfiguration:[[NSImageSymbolConfiguration configurationWithPointSize:14 weight:NSFontWeightMedium] configurationByApplyingConfiguration:[NSImageSymbolConfiguration configurationWithHierarchicalColor:on?NSColor.whiteColor:NSColor.labelColor]]]; NSSize s = g.size; [g drawInRect:NSMakeRect(NSMidX(q)-s.width/2,NSMidY(q)-s.height/2,s.width,s.height)]; }
    a += w; } } @end
static CGFloat barWidth(void) { CGFloat a = 46; for (int i=0;i<NB;i++) a += btn[i].sym?30:12; return a; }
static NSPanel *panel(NSRect r, int level) { NSPanel *p = [[NSPanel alloc] initWithContentRect:r styleMask:NSWindowStyleMaskBorderless|NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO]; p.level = level; p.opaque = NO; p.backgroundColor = NSColor.clearColor; p.hidesOnDeactivate = NO; p.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces|NSWindowCollectionBehaviorFullScreenAuxiliary|NSWindowCollectionBehaviorStationary; return p; }
static void endPen(void) { if (penQ) dispatch_sync(penQ,^{}); } // never quit with the pen still down
static void buildInk(void) { atexit(endPen); inks = [NSMutableDictionary dictionary]; undos = [NSMutableDictionary dictionary]; NSRect s = NSScreen.screens[0].frame; s.origin = NSZeroPoint; inkView = [[InkView alloc] initWithFrame:s]; liveView = [[LiveView alloc] initWithFrame:s]; useScreen(NSScreen.screens[0]); if (dry) return; inkDir = support(); loadInk(); whole = [NSUserDefaults.standardUserDefaults boolForKey:@"whole"];
  glass = panel(s,NSStatusWindowLevel-1); glass.ignoresMouseEvents = YES; glass.hasShadow = NO; NSView *v = [[NSView alloc] initWithFrame:s]; v.wantsLayer = YES; [v addSubview:inkView]; [v addSubview:liveView]; glass.contentView = v;
  CGFloat w = barWidth(), low = NSScreen.screens[0].visibleFrame.origin.y+10; bar = panel(NSMakeRect((s.size.width-w)/2,low,w,44),NSStatusWindowLevel); bar.hasShadow = YES; NSVisualEffectView *e = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0,0,w,44)]; e.material = NSVisualEffectMaterialPopover; e.state = NSVisualEffectStateActive; e.wantsLayer = YES; e.layer.cornerRadius = 14; e.layer.masksToBounds = YES; barView = [[BarView alloc] initWithFrame:e.bounds]; [e addSubview:barView]; bar.contentView = e;
  void (^now)(NSRunningApplication*) = ^(NSRunningApplication *a) { if (a.processIdentifier==getpid()) return; switchTo(a.bundleIdentifier ?: a.localizedName ?: @"none"); refresh(); }; now(NSWorkspace.sharedWorkspace.frontmostApplication);
  [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidChangeScreenParametersNotification object:nil queue:nil usingBlock:^(NSNotification *n) { screensChanged(); }];
  [NSWorkspace.sharedWorkspace.notificationCenter addObserverForName:NSWorkspaceDidActivateApplicationNotification object:nil queue:nil usingBlock:^(NSNotification *n) { now(n.userInfo[NSWorkspaceApplicationKey]); }]; }

// Draw on the MacBook trackpad with any stylus, using the trackpad's force centroid (where the push is centred).
// Reads the trackpad through Apple's private MultitouchSupport; the only setting it changes is the click. Draw and Type send pen and key events to the app in front.
// Switches the trackpad's own click off while a finger rests to write (the recording tools: while open) and back on after. After a crash: ./PencilPad --clickon
// Build: ./build.sh
#import <Cocoa/Cocoa.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <spawn.h>
#include <sys/file.h>
BOOL filmOpen(NSView *pad, NSString *dir); void filmKey(unichar c); void filmClose(void); void filmInk(void); NSString *filmStatus(void); // Film.m
static void *trackpad; static int (*setClick)(void*,bool); static bool (*getClick)(void*);
static void clickOn(void) { if (trackpad && setClick) setClick(trackpad,true); }
typedef struct { int32_t frame, pad; double ts; float nx, ny, xmm, ymm, force; } Centroid;
typedef struct { int32_t frame; double ts; int32_t path, state, finger, hand; float x, y, vx, vy, size; int32_t z; float angle, major, minor; float mm[4]; int32_t u[2]; float density; } Touch;
typedef struct { CGFloat x, y, f; BOOL start; CGFloat rx, ry; double t; } Pt; // smoothed, then raw position

typedef struct { const char *name, *text; double secs; CGFloat x, y; int shape; } Step; // shape: 0 none 1 dot 2 line 3 circle
static Step usual[] = {
  {"ready","Get ready: everything off the trackpad",4,0,0,0},
  {"hold_alone","Pencil only: press in the middle and HOLD STILL",5,.5,.5,1}, {"lift1","Lift the Pencil",2,0,0,0},
  {"finger","Now rest one finger of your other hand in the corner, very lightly. Leave it there",5,.92,.1,1},
  {"f_hold","Finger stays. Press the Pencil in the middle and HOLD STILL",5,.5,.5,1}, {"f_lift1","Lift only the Pencil",2,0,0,0},
  {"f_line","Finger stays. ONE slow line, left to right",6,0,0,2}, {"f_lift2","Lift only the Pencil",2,0,0,0},
  {"f_circle","Finger stays. ONE slow circle, without lifting",8,0,0,3}, {"f_lift3","Lift only the Pencil",2,0,0,0},
  {"f_scribble","Finger stays. Scribble without lifting",8,0,0,0} };
static Step alone[] = { // --alone: can the Pencil be read with no finger down? Tests the fade, what a stroke leaves behind for the next one, and real letters
  {"ready","Everything off the trackpad. No finger at all until I ask for one",6,0,0,0},
  {"a_hold","Press the Pencil in the middle and hold still",5,.5,.5,1}, {"a_lift1","Lift",2,0,0,0},
  {"a_pump","Press in the middle again. Without lifting, press harder once a second",8,.5,.5,1}, {"a_lift2","Lift",2,0,0,0},
  {"a_dabs","Seven short dabs: left, right, left, right. Pause a different time after each",14,0,0,0}, {"a_lift3","Lift",3,0,0,0},
  {"a_quick","Five quick lines, left to right",10,0,0,2}, {"a_lift4","Lift",2,0,0,0},
  {"a_letters","Write c, l, o, s, z, big, one stroke each",14,0,0,0}, {"a_lift5","Lift",2,0,0,0},
  {"f_down","Now rest a finger firmly in a bottom corner, and leave it there",4,0,0,0},
  {"f_letters","Finger stays. The same again: c, l, o, s, z",14,0,0,0} };
static Step alone2[] = { // here `secs` is the longest a step waits, together 88. x = seconds of silence before the beep
  {"ready","Nothing on the trackpad. When you hear a beep, draw one line at once",6,0,0,0},
  {"b_1","Wait for the beep, then draw one line",5,1,0,2}, {"b_2","Wait for the beep, then draw one line",7,3,0,2}, {"b_3","Wait for the beep, then draw one line",11,7,0,2},
  {"d_dots","Tap three dots, left to right",6,0,0,0},
  {"w_city","No finger. Write: city",12,0,0,0}, {"w_hello","No finger. Write: hello",12,0,0,0},
  {"f_down","Now rest a finger firmly in a bottom corner, and leave it there",5,0,0,0},
  {"f_city","Finger stays. Write: city",12,0,0,0}, {"f_hello","Finger stays. Write: hello",12,0,0,0} };
static const int nAlone2 = sizeof alone2/sizeof *alone2;
#define SPOKEN (steps==alone || steps==alone2)   // the recordings that talk, start and quit by themselves
static double fakeNow; static double nowIs(void) { return fakeNow ? fakeNow : CFAbsoluteTimeGetCurrent(); }   // headless tests bring their own clock
static Step *steps = usual; static int nSteps = sizeof usual/sizeof *usual;
static BOOL quiet; static void speak(const char *s) { if (!SPOKEN || quiet) return; static NSSpeechSynthesizer *v; if (!v) v = [NSSpeechSynthesizer new]; [v startSpeakingString:@(s)]; }

#define CORNER(x,y) ((y)<.35 && ((x)<.22 || (x)>.75)) // where the resting finger is allowed
#define FIRM 130 // a resting finger above this stays steady (and past the trackpad's click point), so the ink does not drift
#define GAP MAX(0.07,3.2*dt) // a stroke only ends after this long without a usable reading (longer when the trackpad is in slow mode)
@interface Pad : NSView { @public NSMutableData *pts, *raw; FILE *log; int step; double stepEnd, lastT, ax, ay, b0, bx, by; NSMutableData *full; BOOL anchor, down, hex, based, dots, hasEnd; int touches; double ink, px, py, pt, clk, dt, prevF, f1, f2, x1, y1, blank; int clicks; BOOL noFilter, hand, page; int tr; NSMutableArray *words; CGFloat cx; int row; double liftT, stillT, qx, qy, inkT; CGFloat PG; CGFloat ex, ey; CGFloat sx, sy; long total, off; BOOL waiting; int waitN, low; double waitT, waitX, waitY, waitS, heard; NSMutableData *late, *drawn; } @end // drawn: finished strokes as ink. pts and full: the same strokes as the letter reader wants them
static int cmpD(const void*, const void*);
#include "Trace.h"
#define TRACING (tr>=0 && tr<nTasks)
static volatile double arrived; // when the newest reading came in, on the trackpad's own thread. It may still be waiting for a busy main thread
static BOOL touchLine(const char *l, double *t, double *n, double *x, double *y, double *s);
@interface Pad () - (void)felt:(int)n x:(double)x y:(double)y size:(double)s t:(double)t; - (BOOL)quiet:(double)t; - (void)settle:(double)t; - (void)forget; - (void)touched:(int)n x:(double)x y:(double)y size:(double)s t:(double)t; - (void)reading:(double)x y:(double)y f:(double)f t:(double)t; - (void)touchN:(int)n x:(double)x y:(double)y size:(double)s t:(double)t; - (void)forceX:(double)x y:(double)y f:(double)f t:(double)t; @end
#include "NoFinger.h"
static void a2Tick(Pad *p, double now);
#include "Learn.h"
#include "Reader.h"
@implementation Pad
- (BOOL)acceptsFirstResponder { return YES; }
- (void)mouseDown:(NSEvent*)e {}
- (void)clear { pts = [NSMutableData data]; raw = [NSMutableData data]; full = [NSMutableData data]; drawn = [NSMutableData data]; total = off = 0; down = NO; lastT = pt = -1; hasEnd = NO; if (!ink) ink = 40; self.needsDisplay = YES; }
- (void)mark:(const char*)s { if (log) { fprintf(log,"%.4f,P,%s,,,\n",nowIs(),s); fflush(log); } }
- (void)keyDown:(NSEvent*)e {
  unichar c = e.charactersIgnoringModifiers.length ? [e.charactersIgnoringModifiers characterAtIndex:0] : 0;
  if (ls>=0) { [self learnKey:c]; return; }
  if (tr>=0 && c!='q' && c!='k') { if (c==127) { [self clear]; [self mark:"trace_redo"]; } else if (c==13 && TRACING) { [self mark:"trace_skip"]; [self traceTo:tr+1]; } return; }
  if (c=='c') { if (!pts.length) { words = [NSMutableArray array]; cx = 20; row = 0; } [self clear]; [self mark:"clear"]; }
  else if (c=='p' && PG) { page = !page; [self mark:page?"page_on":"page_off"]; } else if (c==13 && PG) { [self commit]; cx = 20; row++; }
  else if (c==127 && PG) { if (pts.length) [self clear]; else if (words.count) { NSArray *q = words.lastObject; cx = [q[5] doubleValue]; row = [q[2] intValue]; [words removeLastObject]; } }
  else if (c=='h') hex = !hex; else if (c=='d') dots = !dots; else if (c=='[') ink = MAX(20,ink-5); else if (c==']') ink = MIN(120,ink+5); else if (c=='q') [NSApp terminate:nil];
  else if (c=='k' && setClick && getClick) { setClick(trackpad,!getClick(trackpad)); printf("trackpad click is %s\n",getClick(trackpad)?"ON":"OFF"); fflush(stdout); [self mark:getClick(trackpad)?"click_on":"click_off"]; }
  else if (c=='r'||c=='v'||c=='f') filmKey(c);
  else if (c==' ') [self begin]; }
- (void)begin { [self clear]; step = 0; stepEnd = nowIs()+steps[0].secs; [self mark:steps[0].name]; speak(steps[0].text); }
- (void)tick { double now = clk = nowIs(); if (steps==alone2) a2Tick(self,now);
  if (step>=0 && now>stepEnd) { step++; if (step>=nSteps) { step=-2; [self mark:"done"]; if (SPOKEN) { puts("TEST COMPLETE: every step was recorded"); fflush(stdout); } speak("All done. Thank you"); if (SPOKEN && !quiet) dispatch_after(dispatch_time(DISPATCH_TIME_NOW,3*NSEC_PER_SEC),dispatch_get_main_queue(),^{ [NSApp terminate:nil]; }); } else { [self clear]; stepEnd = now+steps[step].secs; [self mark:steps[step].name]; speak(steps[step].text); } }
  [self settle:now]; if ([self quiet:now]) [self finish];
  if (down) filmInk(); [self pageAt:now]; [self traceAt:now]; if (ls>=0) [self learnAt:now];
  static double next; if (trackpad && getClick && now>next) { next = now+1; if (getClick(trackpad)) { [self mark:"click_is_on"]; } else [self mark:"click_is_off"]; }
  self.needsDisplay = YES; }
// The touch count flickers: the resting finger vanishes for a few frames, or the writing hand brushes the pad. Wait before believing it.
// Finger gone: its readings are kept, and used if it comes back. Something else touching: its push is mixed in, so those readings are dropped.
#define DROPOUT .15
#define BRUSH .08
- (void)touchN:(int)n x:(double)x y:(double)y size:(double)s t:(double)t { if (log) fprintf(log,"%.4f,T,%d,%.4f,%.4f,%.3f\n",t,n,x,y,s); [self felt:n x:x y:y size:s t:t]; }
- (void)felt:(int)n x:(double)x y:(double)y size:(double)s t:(double)t { [self settle:t]; if (anchor && touches==1 && !(n==1 && CORNER(x,y))) { if (!waiting) { waiting = YES; waitT = t; low = 0; late = [NSMutableData data]; } if (n) late = nil; waitN = n; waitX = x; waitY = y; waitS = s; return; }
  if (waiting) { NSData *q = late; const Pt *p = q.bytes; long k = q.length/sizeof(Pt); waiting = NO; late = nil; if (down && !k) lastT = MIN(t,lastT+t-waitT); for (long i=0;i<k;i++) [self reading:p[i].x y:p[i].y f:p[i].f t:p[i].t]; }
  [self touched:n x:x y:y size:s t:t]; }
- (BOOL)quiet:(double)t { return down && !waiting && t-lastT>GAP && (arrived<=heard || t-arrived>1); } // nothing came for a while. With readings still in the queue, their own times decide
- (void)settle:(double)t { if (!waiting || (low<3 && t-waitT<=(waitN>1?BRUSH:DROPOUT))) return; waiting = NO; late = nil; [self touched:waitN x:waitX y:waitY size:waitS t:waitT]; } // it lasted. A finger that really lifts takes its push along: three weak readings settle it early
- (void)forget { waiting = anchor = based = hand = NO; late = nil; touches = 0; } // no touch is known any more
- (void)touched:(int)n x:(double)x y:(double)y size:(double)s t:(double)t {
  if (n==0 && touches) liftT = t; touches = n;
  if (n!=1 || hypot((x-qx)*143,(y-qy)*85)>.15) { stillT = t; qx = x; qy = y; }
  // A touch outside the bottom corners is the writing hand. Its weight swamps the Pencil, so never use it as the resting finger.
  hand = n>1 || (n==1 && !CORNER(x,y));
  if (n==1 && hand) { [self finish]; anchor = NO; based = NO; return; }
  if (n==1) { if (!anchor || hypot((x-ax)*1.68,y-ay)>.08) { based = NO; [self finish]; } anchor = YES; ax = x; ay = y; }
  else if (n==0) { if (anchor) [self finish]; anchor = NO; based = NO; }
  else [self finish]; }                        // two or more touches: hand on the pad, so pause the ink
// The Pencil's push = this reading minus the reading from when only the finger was down. Subtracting the whole
// reading (not just the finger's weight) also cancels any wrong zero the trackpad has picked up.
- (void)forceX:(double)x y:(double)y f:(double)f t:(double)t {
  if (log) fprintf(log,"%.4f,F,%.4f,%.4f,%.1f,\n",t,x,y,f);
  heard = t; [self settle:t]; if (!waiting) { [self reading:x y:y f:f t:t]; return; }
  clk = t; if (!late) return; if (f<.5*b0) { low++; return; } low = 0; Pt r = {x,y,f}; r.t = t; [late appendBytes:&r length:sizeof r]; }
- (void)reading:(double)x y:(double)y f:(double)f t:(double)t {
  if (t-prevF<.06) dt = dt ? dt*.8+(t-prevF)*.2 : t-prevF; prevF = t;   // the pad drops from ~120 to ~30 readings/s once the finger is still for ~4 s
  clk = t; if (down && t-lastT>GAP) [self finish];
  // The trackpad's own click: force freezes for ~3 readings while the motor fires and the position jumps. Skip ~55 ms and let the curve bridge it.
  BOOL click = f>=30 && f==f1 && (fabs(f1-f2)>=8 || hypot((x-x1)*143,(y-y1)*85)>3); f2 = f1; f1 = f; x1 = x; y1 = y;
  if (click && !noFilter && t>=blank) { blank = t+.055; clicks++; }
  if (t<blank) { if (down) lastT = t; return; }
  if (nfInk(self,x,y,f,t)) return;             // writing with no finger down (NoFinger.h), off by default
  if (hand) return;
  double mx = x*f, my = y*f, p = f;
  if (anchor) { if (!based) { b0 = f; bx = mx; by = my; based = YES; } p = f-b0; x = (mx-bx)/p; y = (my-by)/p; }
  BOOL strong = p>=18, ok = strong && !(anchor && hypot((x-ax)*1.68,y-ay)<.16);
  if (ok) { total++; double m = TRACING?.3:.05; if (x<-m||x>1+m||y<-m||y>1+m) { off++; ok = NO; } }
  if (!ok) { if (anchor && !down) { double away = hypot(((mx-bx)-ax*p)*1.68,(my-by)-ay*p); // push that did not come from where the finger is
    double k = p>0 && away>MAX(2.5,.12*p) ? .005 : strong?.3:.1;       // so a slow Pencil press is not learned as finger weight
    b0 += k*(f-b0); bx += k*(mx-bx); by += k*(my-by); } return; }
  double n120 = MAX(1,MIN(6,(t-pt)*120)), pa = t-pt<.15?1-pow(.75,n120):1; px += pa*(x-px); py += pa*(y-py); pt = t;   // live pointer follows any press
  if (!down && p<ink) return;                  // light press: move the pointer, leave no ink
  Pt r = {x,y,p,NO}; [raw appendBytes:&r length:sizeof r];
  double a = 1-pow(1-(.15+.5*MIN(1,p/100)),MAX(1,MIN(6,(t-lastT)*120))); BOOL st = !down;
  if (st) { sx = x; sy = y; } else { sx += a*(x-sx); sy += a*(y-sy); }
  down = YES; lastT = inkT = t; Pt q = {sx,sy,p,st,x,y,t}; [pts appendBytes:&q length:sizeof q]; }
// While the Pencil lands or lifts, a small change in finger weight drags the position straight along the line to the finger.
- (BOOL)tail:(Pt)u to:(Pt)v { double dx=(v.rx-u.rx)*1.68, dy=v.ry-u.ry, gx=(ax-u.rx)*1.68, gy=ay-u.ry, L=hypot(dx,dy), G=hypot(gx,gy);
  return L>.012 && (dx*gx+dy*gy)/(L*G)>.8; }
static int cmpD(const void *a, const void *b) { double d = *(double*)a-*(double*)b; return d<0?-1:d>0; }
static BOOL far(Pt a, Pt b) { return b.t-a.t<.02 && hypot((b.rx-a.rx)*143,(b.ry-a.ry)*85)>6; }
static double LEAD = 20; // mm: a longer lead-in is a real line, such as the first leg of a v
static double TURN = 45, HT = .7; // degrees; push below this share of the usual counts as a lead-in. Tuned on the traced run of 2026-12-13
static double HC = .5, TC = .4; // how much of the usual push a stroke needs before its start / end counts as writing
// Trims the weak, unreliable readings where the Pencil lands and lifts. Returns what is left of points s..n-1.
- (NSRange)trim:(const Pt*)p from:(long)s to:(long)n hc:(double)hc tc:(double)tc turn:(double)turn {
  long m = n-s; double *v = malloc(m*sizeof *v); for (long i=0;i<m;i++) v[i] = p[s+i].f; qsort(v,m,sizeof *v,cmpD); double peak = v[(long)(.7*m)], cut = hc*peak, cutE = tc*peak; free(v);
  long i = s, j = n; while (i<j && p[i].f<cut) i++; while (j>i && p[j-1].f<cutE) j--;
  BOOL slow = m>1 && (p[n-1].t-p[s].t)/(m-1)>.02; long k = slow?1:4;
  if (anchor) { while (j-i>k && p[j-1].f<.95*peak && [self tail:p[j-1-k] to:p[j-1]]) j--; while (j-i>k && p[i].f<.95*peak && [self tail:p[i+k] to:p[i]]) i++; }
  if (turn>0) { // aiming slide: a light lead-in that then turns a corner into the real stroke
    long a = i; while (a<j-1 && p[a].f<HT*peak) a++; long b = a; while (b<j-1 && hypot((p[b].x-p[a].x)*143,(p[b].y-p[a].y)*85)<6) b++;
    double ux=(p[a].x-p[i].x)*143, uy=(p[a].y-p[i].y)*85, vx=(p[b].x-p[a].x)*143, vy=(p[b].y-p[a].y)*85, U=hypot(ux,uy), V=hypot(vx,vy);
    if (a>i && U>3 && U<LEAD && V>3 && (ux*vx+uy*vy)/(U*V)<cos(turn*M_PI/180)) i = a; }
  for (long q=MIN(i+6,j-1);q>i;q--) if (far(p[q-1],p[q])) { i = q; break; }      // a jump just after landing or just before lifting is not writing
  for (long q=MAX(j-6,i+1);q<j;q++) if (far(p[q-1],p[q])) { j = q; break; }
  return j-i<(slow?2:5) ? NSMakeRange(0,0) : NSMakeRange(i,j-i); }
// The resting finger gets a few units lighter or heavier while the Pencil lands, presses and lifts. That moves the reading by
// change/push along the line to the finger: far at a light press, hardly at a firm one. So find the slowly changing weight that
// leaves the smoothest pen path (least squares, five-diagonal system) and take it out. Places in mm, weights in push units.
static double FA = .3, FV = 1, FD = 3, FS = 12, FR = .3, FT = .08, FC = .6, FW = .1; // usual change of speed (mm per step, per step), speed (mm per step), weight drift per step, weight change at landing and lifting, the same mid-stroke, how many seconds landing lasts, how much shorter a corrected end must be, and the seconds that count as an end
static void steady(Pt *p, long n, double ax, double ay, int end) { // end: 0 landing and lifting are both in here, 1 only the landing, 2 only the lifting
  if (n<4 || FS<=0) return; double *v = calloc(n*9,sizeof *v), *w = v+n, *g = v+2*n, *h = v+3*n, *A = v+4*n, *B = v+5*n, *C = v+6*n, *R = v+7*n; double fx = ax*MMX, fy = ay*MMY;
  for (int it=0;it<4;it++) { memset(A,0,4*n*sizeof *A); for (long i=0;i<n;i++) { double P = MAX(12,p[i].f-v[i]); g[i] = (p[i].rx*MMX-fx)/P; h[i] = (p[i].ry*MMY-fy)/P; double e = FR+FS*((end==2?0:exp(-(p[i].t-p[0].t)/FT))+(end==1?0:exp(-(p[n-1].t-p[i].t)/FT))); A[i] = 1/(e*e); }
    for (long i=0;i+1<n;i++) { double u = MAX(.25,(p[i+1].t-p[i].t)*120), k = 1/(FV*FV*u*u), m = 1/(FD*FD*u), dx = (p[i+1].rx-p[i].rx)*MMX, dy = (p[i+1].ry-p[i].ry)*MMY;
      A[i] += k*(g[i]*g[i]+h[i]*h[i])+m; A[i+1] += k*(g[i+1]*g[i+1]+h[i+1]*h[i+1])+m; B[i] -= k*(g[i]*g[i+1]+h[i]*h[i+1])+m; R[i] += k*(dx*g[i]+dy*h[i]); R[i+1] -= k*(dx*g[i+1]+dy*h[i+1]); }
    for (long i=0;i+2<n;i++) { double u = MAX(.25,(p[i+1].t-p[i].t)*120), z = MAX(.25,(p[i+2].t-p[i+1].t)*120), e = (u+z)/2, k = 1/(FA*FA*e*e), a = 1/u, c = 1/z, b = -(a+c);   // change of speed across three points
      double dx = (a*p[i].rx+b*p[i+1].rx+c*p[i+2].rx)*MMX, dy = (a*p[i].ry+b*p[i+1].ry+c*p[i+2].ry)*MMY; double G[3] = {a*g[i],b*g[i+1],c*g[i+2]}, H[3] = {a*h[i],b*h[i+1],c*h[i+2]};
      for (int q=0;q<3;q++) { A[i+q] += k*(G[q]*G[q]+H[q]*H[q]); R[i+q] -= k*(dx*G[q]+dy*H[q]); } B[i] += k*(G[0]*G[1]+H[0]*H[1]); B[i+1] += k*(G[1]*G[2]+H[1]*H[2]); C[i] += k*(G[0]*G[2]+H[0]*H[2]); }
    // solve: A diagonal, B one off, C two off
    for (long i=0;i<n;i++) { if (i+1<n) { double q = B[i]/A[i]; A[i+1] -= q*B[i]; if (i+2<n) B[i+1] -= q*C[i]; R[i+1] -= q*R[i]; } if (i+2<n) { double q = C[i]/A[i]; A[i+2] -= q*C[i]; R[i+2] -= q*R[i]; } }
    for (long i=n-1;i>=0;i--) w[i] = (R[i]-(i+1<n?B[i]*w[i+1]:0)-(i+2<n?C[i]*w[i+2]:0))/A[i]; for (long i=0;i<n;i++) v[i] = w[i]; }
  // a real false line gets much shorter once corrected. If an end does not, the Pencil really moved there: leave that end alone
  for (int e=end==2;e<(end==1?1:2);e++) { double L[2] = {0}, qx[2], qy[2]; long c = 0; for (long j=0;j<n;j++) { long i = e?n-1-j:j; if (fabs(p[i].t-p[e?n-1:0].t)>FW) break; c++; double P = MAX(12,p[i].f-v[i]), x[2] = {p[i].rx*MMX,(p[i].rx+v[i]*(p[i].rx-ax)/P)*MMX}, y[2] = {p[i].ry*MMY,(p[i].ry+v[i]*(p[i].ry-ay)/P)*MMY};
      for (int k=0;k<2;k++) { if (j) L[k] += hypot(x[k]-qx[k],y[k]-qy[k]); qx[k] = x[k]; qy[k] = y[k]; } }
    if (L[1]>FC*L[0]) for (long j=0;j<n;j++) { long i = e?n-1-j:j; double z = fabs(p[i].t-p[e?n-1:0].t)/FW; if (z>2) break; v[i] *= z<1?0:z-1; } }
  double X = 0, Y = 0; for (long i=0;i<n;i++) { double P = MAX(12,p[i].f-v[i]); p[i].rx += v[i]*(p[i].rx-ax)/P; p[i].ry += v[i]*(p[i].ry-ay)/P;
    double a = i?1-pow(1-(.15+.5*MIN(1,p[i].f/100)),MAX(1,MIN(6,(p[i].t-p[i-1].t)*120))):1; X += a*(p[i].rx-X); Y += a*(p[i].ry-Y); p[i].x = X; p[i].y = Y; }
  free(v); }
#include "Smooth.h"
- (void)finish { if (!down) return; down = NO; long n = pts.length/sizeof(Pt), s = n-1; Pt *p = pts.mutableBytes; while (s>0 && !p[s].start) s--;
  [drawn appendData:inkStroke(p+s,n-s,anchor,ax,ay)];
  static int set; if (!set) { set = 1; const char *e = getenv("STEADY"); if (e) sscanf(e,"%lf,%lf,%lf,%lf,%lf,%lf,%lf,%lf",&FA,&FV,&FD,&FS,&FR,&FT,&FC,&FW); }
  if (anchor) steady(p+s,n-s,ax,ay,0);
  NSRange r = [self trim:p from:s to:n hc:HC tc:TC turn:TURN], w = [self trim:p from:s to:n hc:0 tc:0 turn:0];
  if (!r.length) { pts.length = s*sizeof(Pt); return; }
  long at = full.length; [full appendBytes:p+w.location length:w.length*sizeof(Pt)]; ((Pt*)((char*)full.mutableBytes+at))->start = YES;   // the untrimmed stroke, for the reader
  memmove(p+s,p+r.location,r.length*sizeof(Pt)); p[s].start = YES; pts.length = (s+r.length)*sizeof(Pt);
  hasEnd = YES; ex = p[s+r.length-1].x; ey = p[s+r.length-1].y; }
- (void)hexes:(CGFloat)W h:(CGFloat)H {        // fill every hexagon the smoothed stroke passed through
  const CGFloat R = 22, w = R*sqrt(3), v = R*1.5; NSMutableSet *hit = [NSMutableSet set]; const Pt *p = pts.bytes;
  for (NSUInteger i=0;i<pts.length/sizeof(Pt);i++) { int k = (!i||p[i].start)?1:1+hypot((p[i].x-p[i-1].x)*W,(p[i].y-p[i-1].y)*H)/6;
    for (int q=1;q<=k;q++) { CGFloat u = k==1?1:(CGFloat)q/k, X = (i?p[i-1].x+(p[i].x-p[i-1].x)*u:p[i].x)*W, Y = (i?p[i-1].y+(p[i].y-p[i-1].y)*u:p[i].y)*H;
      if (k==1) { X = p[i].x*W; Y = p[i].y*H; }
      int br=0,bc=0; CGFloat bd=1e9; for (int r=(int)floor(Y/v)-1;r<=(int)floor(Y/v)+2;r++) { CGFloat o=(r&1)?w/2:0; int c=(int)round((X-o)/w); CGFloat d=hypot(c*w+o-X,r*v-Y); if (d<bd) {bd=d;br=r;bc=c;} }
      [hit addObject:@(br*1000+bc+500)]; } }
  for (int r=0;r*v<=H+R;r++) for (int c=0;c*w<=W+w;c++) { NSBezierPath *b = [NSBezierPath bezierPath]; CGFloat X=c*w+((r&1)?w/2:0), Y=r*v;
    for (int k=0;k<6;k++) { NSPoint q = NSMakePoint(X+R*sin(k*M_PI/3),Y+R*cos(k*M_PI/3)); k?[b lineToPoint:q]:[b moveToPoint:q]; } [b closePath];
    if ([hit containsObject:@(r*1000+c+500)]) { [[NSColor colorWithRed:.1 green:.45 blue:1 alpha:.35] setFill]; [b fill]; }
    [[NSColor colorWithWhite:.88 alpha:1] setStroke]; [b stroke]; } }
static void drawPlain(NSData *g, CGFloat W, CGFloat H) { const Pt *p = g.bytes; NSBezierPath *b = [NSBezierPath bezierPath]; b.lineWidth = 12; b.lineCapStyle = NSLineCapStyleRound; b.lineJoinStyle = NSLineJoinStyleRound;
  for (long i=0;i<(long)(g.length/sizeof(Pt));i++) { NSPoint a = NSMakePoint(p[i].x*W,p[i].y*H); p[i].start||!i?[b moveToPoint:a]:[b lineToPoint:a]; } [[NSColor colorWithRed:.1 green:.45 blue:1 alpha:1] setStroke]; [b stroke]; }
static void drawInk(NSData *pts, CGFloat ox, CGFloat oy, CGFloat W, CGFloat H, CGFloat thick) {
  [NSColor.blackColor setStroke]; const Pt *p = pts.bytes; NSUInteger N = pts.length/sizeof(Pt);
  #define AT(i) NSMakePoint(ox+p[i].x*W,oy+p[i].y*H)
  for (NSUInteger i=1;i<N;i++) if (!p[i].start) { NSBezierPath *b = [NSBezierPath bezierPath]; b.lineCapStyle = NSLineCapStyleRound; b.lineWidth = (1.5+MIN(p[i].f,200)/25)*thick;
    NSPoint A = AT(i-1), B = AT(i), Z = p[i-1].start?A:AT(i-2), C = (i+1<N&&!p[i+1].start)?AT(i+1):B; // Catmull-Rom through the points
    [b moveToPoint:A]; [b curveToPoint:B controlPoint1:NSMakePoint(A.x+(B.x-Z.x)/6,A.y+(B.y-Z.y)/6) controlPoint2:NSMakePoint(B.x-(C.x-A.x)/6,B.y-(C.y-A.y)/6)]; [b stroke]; } }
// Write big, show small: lifting the resting finger finishes the word and sets it on the page at about a third of its size.
#define ROW 76
- (void)commit { long N = pts.length/sizeof(Pt); if (!N) return; const Pt *p = pts.bytes; CGFloat W = self.bounds.size.width, H = self.bounds.size.height-70-PG, x0=1e9,x1=-1e9,y0=1e9,y1=-1e9;
  for (long i=0;i<N;i++) { x0=MIN(x0,p[i].x*W); x1=MAX(x1,p[i].x*W); y0=MIN(y0,p[i].y*H); y1=MAX(y1,p[i].y*H); }
  CGFloat k = MIN(.3,(ROW-12)/MAX(1,y1-y0)), w = (x1-x0)*k; if (cx>20 && cx+w>W-20) { cx = 20; row++; }
  [words addObject:@[[pts copy],@(cx-x0*k),@(row),@(-(y0+y1)/2*k),@(k),@(cx)]]; cx += w+18; [self clear]; [self mark:"word"]; }
- (void)traceTo:(int)i { tr = i; [self clear]; [self mark:i<nTasks?[NSString stringWithFormat:@"trace_%d",i].UTF8String:"trace_end"]; }
- (void)traceAt:(double)t { if (!TRACING || down || !pts.length) return; const Pt *p = pts.bytes; long n = pts.length/sizeof(Pt);
  if (isPress(tr)) { if (t-inkT<.25) return; if (p[n-1].t-p[0].t<.3) { [self clear]; [self mark:"trace_redo"]; return; } }
  else if (touches || t-liftT<.35 || t-inkT<(liftT>inkT?.35:2)) return;
  [self mark:"trace_ok"]; [self traceTo:tr+1]; }
- (void)pageAt:(double)t { if (page && step<0 && !down && pts.length && ((touches==0 && t-liftT>.35 && t-inkT>.35 && (liftT>inkT || t-inkT>2)))) [self commit]; }
- (void)drawPage:(CGFloat)y0 { CGFloat W = self.bounds.size.width; int rows = PG/ROW, top = MAX(0,row-rows+1);
  [[NSColor colorWithWhite:.97 alpha:1] setFill]; NSRectFill(NSMakeRect(0,y0,W,PG));
  for (int i=0;i<rows;i++) { [[NSColor colorWithRed:.6 green:.75 blue:1 alpha:.6] setFill]; NSRectFill(NSMakeRect(20,y0+PG-(i+1)*ROW,W-40,1)); }
  for (NSArray *q in words) { int n = [q[2] intValue]-top; if (n<0) continue; CGFloat k = [q[4] doubleValue]; drawInk(q[0],[q[1] doubleValue],y0+PG-(n+.5)*ROW+[q[3] doubleValue],W*k,(self.bounds.size.height-70-PG)*k,MAX(.4,k)); }
  [[NSColor colorWithRed:.1 green:.45 blue:1 alpha:1] setFill]; NSRectFill(NSMakeRect(cx,y0+PG-(row-top+1)*ROW+12,2,ROW-24)); }
- (void)text:(NSString*)s at:(CGFloat)y size:(CGFloat)z { NSDictionary *a = @{NSFontAttributeName:[NSFont systemFontOfSize:z weight:NSFontWeightMedium],NSForegroundColorAttributeName:NSColor.blackColor};
  NSSize w = [s sizeWithAttributes:a]; [s drawAtPoint:NSMakePoint((self.bounds.size.width-w.width)/2,y) withAttributes:a]; }
- (void)drawRect:(NSRect)d { if (ls>=0) { [self drawLearn]; return; }
  [NSColor.whiteColor setFill]; NSRectFill(self.bounds); CGFloat W = self.bounds.size.width, H = self.bounds.size.height-70-PG;
  if (PG) [self drawPage:H+70];
  if (hex) { [NSGraphicsContext saveGraphicsState]; NSRectClip(NSMakeRect(0,0,W,H)); [self hexes:W h:H]; [NSGraphicsContext restoreGraphicsState]; }
  [[NSColor colorWithWhite:.8 alpha:1] setStroke]; [NSBezierPath strokeRect:NSMakeRect(1,1,W-2,H)];
  if (step>=0) { Step s = steps[step]; [[NSColor colorWithRed:.1 green:.45 blue:1 alpha:.45] set]; NSBezierPath *g = [NSBezierPath bezierPath]; g.lineWidth = 5;
    if (s.shape==1) [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(s.x*W-18,s.y*H-18,36,36)] fill];
    if (s.shape==2) { [g moveToPoint:NSMakePoint(.1*W,.5*H)]; [g lineToPoint:NSMakePoint(.9*W,.5*H)]; [g stroke]; }
    if (s.shape==3) { [g appendBezierPathWithOvalInRect:NSMakeRect(.5*W-.35*H,.15*H,.7*H,.7*H)]; [g stroke]; } }
  [[NSColor colorWithRed:1 green:.4 blue:.2 alpha:.35] setFill]; const Pt *r = raw.bytes;
  if (dots) for (NSUInteger i=0;i<raw.length/sizeof(Pt);i++) [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(r[i].x*W-2,r[i].y*H-2,4,4)] fill];
  if (TRACING && !isPress(tr)) { [NSGraphicsContext saveGraphicsState]; CGContextSetAlpha(NSGraphicsContext.currentContext.CGContext,.22); CGContextBeginTransparencyLayer(NSGraphicsContext.currentContext.CGContext,NULL);
    drawPlain(guide(tr),W,H); CGContextEndTransparencyLayer(NSGraphicsContext.currentContext.CGContext); [NSGraphicsContext restoreGraphicsState]; }
  BOOL blind = TRACING && isPress(tr); if (!blind) drawInk(pts,0,0,W,H,1);   // no ink or pointer during the eyes-on-trackpad presses
  if (hasEnd && !down && !blind) { NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(ex*W-9,ey*H-9,18,18)]; o.lineWidth = 3; [[NSColor colorWithRed:.95 green:.25 blue:.15 alpha:1] setStroke]; [o stroke]; }
  if (clk-pt<.12 && !blind) { CGFloat X = px*W, Y = py*H; [NSGraphicsContext saveGraphicsState]; NSRectClip(NSMakeRect(0,0,W,H));
    [[NSColor colorWithRed:.1 green:.45 blue:1 alpha:.35] setFill]; NSRectFillUsingOperation(NSMakeRect(X-.5,0,1,H),NSCompositingOperationSourceOver); NSRectFillUsingOperation(NSMakeRect(0,Y-.5,W,1),NSCompositingOperationSourceOver);
    [[NSColor colorWithRed:.1 green:.45 blue:1 alpha:1] set]; NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(X-8,Y-8,16,16)]; o.lineWidth = 3; down?[o fill]:[o stroke]; [NSGraphicsContext restoreGraphicsState]; }
  if (!anchor) { [[NSColor colorWithRed:.1 green:.45 blue:1 alpha:.08] setFill]; NSRectFillUsingOperation(NSMakeRect(0,0,.22*W,.35*H),NSCompositingOperationSourceOver); NSRectFillUsingOperation(NSMakeRect(.75*W,0,.25*W,.35*H),NSCompositingOperationSourceOver); }
  if (anchor) { CGFloat X = ax<.5?14:W-34, h = .3*H, v = MIN(1,b0/220)*h; [[NSColor colorWithWhite:.9 alpha:1] setFill]; NSRectFill(NSMakeRect(X,12,20,h));
    [(b0<FIRM?[NSColor colorWithRed:.95 green:.55 blue:.1 alpha:1]:[NSColor colorWithRed:.15 green:.65 blue:.3 alpha:1]) setFill]; NSRectFill(NSMakeRect(X,12,20,v)); [NSColor.blackColor setFill]; NSRectFill(NSMakeRect(X-4,12+FIRM/220.*h,28,2)); }
  NSString *fs = filmStatus(); BOOL roll = anchor && clk-stillT>2.5; if (TRACING && roll) [self text:@"Roll your resting finger a tiny bit" at:14 size:18];
  NSString *m = tr>=nTasks ? @"ALL DONE, saved. Press Q to quit" : hand ? @"INK PAUSED: your writing hand is touching the trackpad" : TRACING ? [NSString stringWithFormat:@"%d of %d: %s",tr+1-FIRST,nTasks-FIRST,tasks[tr].text] : step<0 && roll ? @"Roll your resting finger a tiny bit: keeps the trackpad fast" : step==-1 && page ? (pts.length ? @"Lift your resting finger to finish the word" : @"Press a finger FIRMLY in a bottom corner until the bar is green, then write ONE BIG word") : step==-1 ? @"Press a finger FIRMLY in a bottom corner until the bar is green. Pencil: light to aim, harder to draw" : step==-2 ? @"Test saved. Rest a finger in a corner and draw freely, or press Q to quit"
    : [NSString stringWithFormat:@"%s  (%.0f)",steps[step].text,ceil(stepEnd-CFAbsoluteTimeGetCurrent())];
  [self text:m at:H+32 size:20];
  if (fs) [self text:fs at:H-34 size:20];
  if (tr>=0) { [self text:[NSString stringWithFormat:@"%@    Delete do this one again    Return skip    Q quit",anchor?(b0<FIRM?@"PRESS YOUR RESTING FINGER FIRMER":@"FINGER ON"):@"REST A FINGER IN A BOTTOM CORNER"] at:H+10 size:12]; return; }
  [self text:[NSString stringWithFormat:@"%@    C clear   [ ] ink firmness: %.0f   H hexagons   D raw dots   Space guided test%@   Q quit",anchor?(b0<FIRM?@"PRESS YOUR RESTING FINGER FIRMER":dt>.02?@"SLOW MODE: wiggle your resting finger":@"FINGER ON"):@"no finger",ink,PG?@"   Delete undo word   Return new line   P page on/off":@""] at:H+10 size:12]; }
@end

static Pad *pad; static NSPanel *strip; static BOOL writing;
static void readItem(Pad *pad, NSMutableString *o, int i, const char *w) { static double G[MAXS][MAXG+1][26]; NSArray *r = readWord(pad->pts,pad->full,NO,G); [o appendFormat:@"%d,%s,%@,",i,w,[r componentsJoinedByString:@" "]];
  for (int k=0;k<26;k++) [o appendFormat:@"%.4f ",G[0][1][k]]; [o appendString:@"\n"]; }
static void fingerAt(int n, double x, double y, double t); static void pressAt(double f, double t);
// What the app is told about the contacts: how many, and where the resting finger is. If none is in a corner, the finger is gone: say "one, elsewhere", however many there are.
// Apple's states: 1 starting, 2 hovering, 3 making contact, 4 touching, 5 breaking contact, 6 lingering, 7 leaving. Only 3 to 5 touch. If no state makes sense, count them all.
// This list is not proven on hardware yet, so a finger already resting stays counted, whatever its state, for as long as the trackpad lists it.
static int contacts(const Touch *t, int n, double *x, double *y, double *s) { static double lx, ly; static BOOL had; int k = 0, keep = -1; double near = .08; for (int i=0;i<n && had;i++) { double d = hypot(t[i].x-lx,t[i].y-ly); if (CORNER(t[i].x,t[i].y) && d<near) { near = d; keep = i; } } int at = -1, first = -1; BOOL known = NO; double best = 1e9; for (int i=0;i<n;i++) known |= t[i].state>=1 && t[i].state<=7;
  for (int i=0;i<n;i++) { if (known && i!=keep && (t[i].state<3 || t[i].state>5)) continue; k++; if (first<0) first = i; double d = hypot(t[i].x-lx,t[i].y-ly); if (CORNER(t[i].x,t[i].y) && d<best) { best = d; at = i; } }
  had = at>=0; if (!k) { *x = *y = *s = 0; return 0; } if (at<0) { at = first; k = 1; } else { lx = t[at].x; ly = t[at].y; } *x = t[at].x; *y = t[at].y; *s = t[at].size; return k; }
// A recording keeps what the trackpad said, before any choice of ours:  time,T,how many,x,y,size,state  and then  x,y,size,state  for each further contact, up to 8. Old recordings stop after the size, and old
// readers stop there too: for them it is the same line as ever. touchLine() reads both, and makes the live choice again where all contacts are known.
static void logTouch(FILE *f, double now, const Touch *t, int n) { fprintf(f,"%.4f,T,%d",now,n); if (!n) fputs(",0.0000,0.0000,0.000",f); for (int i=0;i<n && i<8;i++) fprintf(f,",%.4f,%.4f,%.3f,%d",t[i].x,t[i].y,t[i].size,t[i].state); fputc('\n',f); }
static BOOL touchLine(const char *l, double *t, double *n, double *x, double *y, double *s) { int u = 0, m = 0; Touch q[8] = {0}; if (sscanf(l,"%lf,T,%lf,%lf,%lf,%lf%n",t,n,x,y,s,&u)!=5) return NO; const char *p = l+u; if (*n<1) { contacts(q,0,x,y,s); return YES; }
  q[0].x = *x; q[0].y = *y; q[0].size = *s; if (sscanf(p,",%d%n",&q[0].state,&u)==1) for (m=1,p+=u;m<8 && sscanf(p,",%f,%f,%f,%d%n",&q[m].x,&q[m].y,&q[m].size,&q[m].state,&u)==4;m++) p += u;
  if (m && m==MIN(8,(int)*n)) { *n = contacts(q,m,x,y,s); *x = round(*x*1e4)/1e4; *y = round(*y*1e4)/1e4; *s = round(*s*1e3)/1e3; } return YES; } // as printed, not as a float
static int onTouch(void *d, Touch *t, int n, double ts, int f) { double x, y, s, now = CFAbsoluteTimeGetCurrent(); NSData *all = pad->log ? [NSData dataWithBytes:t length:MIN(n,8)*sizeof(Touch)] : nil; int many = n; n = contacts(t,n,&x,&y,&s);
  dispatch_async(dispatch_get_main_queue(),^{ if (strip) { if (!writing) return; fingerAt(n,x,y,now); } if (pad->log && all) logTouch(pad->log,now,all.bytes,many); [pad felt:n x:x y:y size:s t:now]; }); return 0; }
static void onForce(void *d, Centroid *c, void *r) { Centroid k = *c; double now = arrived = CFAbsoluteTimeGetCurrent();
  dispatch_async(dispatch_get_main_queue(),^{ if (strip) { if (!writing) return; pressAt(k.force,now); } [pad forceX:k.nx y:k.ny f:k.force t:now]; }); }

// One at a time, app or recording tool: the one holding this lock. It ends with the process, however that ends.
static NSString *lockFile(void) { const char *t = getenv("GUARDFILE"); NSString *d = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/PencilPad"]; if (t) return [@(t) stringByAppendingString:@".lock"]; [NSFileManager.defaultManager createDirectoryAtPath:d withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:nil]; return [d stringByAppendingPathComponent:@"lock"]; }
static BOOL onlyOne(double wait) { int f = open(lockFile().fileSystemRepresentation,O_RDWR|O_CREAT|O_CLOEXEC,0600); if (f<0) return YES; while (flock(f,LOCK_EX|LOCK_NB)) { if (wait<=0) { close(f); return NO; } usleep(50000); wait -= .05; } return YES; }

// Killed by force, the app cannot give the click back. So a small shell waits for the app to end, by any means: its input closes. Then it runs --guard, unless told "q" for a normal quit.
// It ends right after, and does nothing if another copy is already open. Being a shell, it is not hit by "killall PencilPad".
static int guardPipe = -1; static void guardBye(void) { if (guardPipe>=0) { write(guardPipe,"q\n",2); close(guardPipe); guardPipe = -1; } }
static pid_t startGuard(void) { int p[2]; if (pipe(p)) return 0; fcntl(p[1],F_SETFD,FD_CLOEXEC); fcntl(p[1],F_SETNOSIGPIPE,1); extern char **environ; pid_t id = 0; posix_spawn_file_actions_t a; posix_spawn_file_actions_init(&a); posix_spawn_file_actions_adddup2(&a,p[0],0); for (int i=1;i<3;i++) posix_spawn_file_actions_addopen(&a,i,"/dev/null",O_WRONLY,0);
  posix_spawnattr_t t; posix_spawnattr_init(&t); posix_spawnattr_setflags(&t,POSIX_SPAWN_CLOEXEC_DEFAULT|POSIX_SPAWN_SETSID); char *v[] = {"sh","-c","read q || exec \"$0\" --guard",(char*)NSBundle.mainBundle.executablePath.fileSystemRepresentation,NULL};
  int bad = posix_spawn(&id,"/bin/sh",&a,&t,v,environ); posix_spawn_file_actions_destroy(&a); posix_spawnattr_destroy(&t); close(p[0]); if (bad) { close(p[1]); return 0; } guardPipe = p[1]; atexit(guardBye); return id; }
static int guardEnd(void) { if (!onlyOne(0)) return 0; const char *test = getenv("GUARDFILE"); if (test) { close(open(test,O_CREAT|O_WRONLY,0600)); return 0; } // tests leave a file instead of touching the click
  void *h = dlopen("/System/Library/PrivateFrameworks/MultitouchSupport.framework/MultitouchSupport",RTLD_NOW); void *(*mk)(void) = h?dlsym(h,"MTDeviceCreateDefault"):NULL; setClick = h?dlsym(h,"MTDeviceSetSystemForceResponseEnabled"):NULL; trackpad = mk?mk():NULL; clickOn(); return 0; }

static void openPage(void) { pad->PG = 3*ROW; pad->page = YES; pad->words = [NSMutableArray array]; pad->cx = 20; [pad setFrameSize:NSMakeSize(1000,666+pad->PG)]; }
void filmLog(const char *s) { [pad mark:s]; }

static void *(*mtMake)(void); static int (*mtStart)(void*,int), (*mtStop)(void*); static void (*mtTouch)(void*,void*); static int (*mtForce)(void*,void*);
static BOOL padStart(void) { if (!mtMake || getenv("PLAY")) return YES; if (trackpad && mtStop) mtStop(trackpad); void *d = mtMake(); if (!d) return NO; trackpad = d; mtTouch(d,onTouch); mtForce(d,onForce); return mtStart(d,0)==0; } // again after sleep: the old connection is stopped and left alone, in case a last reading is still under way
#include "Type.h"
#include "Alone2.h"
#include "AppTest.h"
// Scoring only (eval/run.sh): plays a log through the live ink path, 60 looks a second on the log's own clock, and writes what a person would have seen, in mm from the
// bottom left. Never touches the trackpad, the screen or the settings. Rows: K marker, G target shape, N reading the engine accepted, V live tip (then pointer),
// S finished stroke, D its ink, A its ink as last shown live, P its points (smoothed, raw, push). Timings go to stdout, so the rows are the same on every run.
static double usSince(uint64_t a) { return (clock_gettime_nsec_np(CLOCK_UPTIME_RAW)-a)/1000.; }
static void pct(const char *name, NSMutableData *d) { long n = d.length/sizeof(double); if (!n) return; double *v = d.mutableBytes; qsort(v,n,sizeof *v,cmpD); printf("time,%s,%ld,%.3f,%.3f,%.3f\n",name,n,v[n/2],v[(long)(.99*n)],v[n-1]); }
static int evalLog(const char *path, const char *to) { if (strstr(path,"locked")) { fputs("this session is the locked exam\n",stderr); return 1; }
  FILE *f = fopen(path,"r"), *o = f?fopen(to,"wx"):NULL; if (!o) { fputs("cannot read the log, or the output file exists\n",stderr); return 1; }
  dry = YES; front = @"eval"; tool = PEN; inks = [NSMutableDictionary dictionary]; undos = [NSMutableDictionary dictionary]; const NSRect mm = NSMakeRect(0,0,MMX,MMY); // a box of 143 x 85 makes screen points millimetres
  NSMutableDictionary *shown = [NSMutableDictionary dictionary]; NSMutableData *tr = [NSMutableData data], *tf = [NSMutableData data], *te = [NSMutableData data]; __block long id = 0; double next = 0, t = 0,a,b,c,d; char l[256], w[64]; BOOL guides = NO;
  void (^look)(double) = ^(double t) { // what typeTick, inkAt and LiveView do at every screen refresh
    pad->clk = t; uint64_t z = clock_gettime_nsec_np(CLOCK_UPTIME_RAW); if (pad->down && t-pad->lastT>/*gap*/MAX(0.07,3.2*pad->dt)/*gap*/) [pad finish];
    if ((cand || held) && t-frameT>1) { [pad touchN:0 x:0 y:0 size:0 t:t]; letGo(); lastN = 0; }
    NSData *P = pad->down?nil:[pad->pts copy]; long had = marks().count; inkAt(t); if (P.length) { double u = usSince(z); [te appendBytes:&u length:sizeof u]; }
    const Pt *p = P.bytes; long n = P.length/sizeof(Pt), s = 0; for (long k=had;k<(long)marks().count;k++) { long e = s+1; while (e<n && !p[e].start) e++; if (s>=n) { s = 0; e = n; } id++; // one mark for each finished stroke, oldest first
      NSData *D = ((Mark*)marks()[k])->d, *A = shown[@(p[s].t)]; if (!A) { double m = 0; for (NSNumber *q in shown) if (q.doubleValue<=p[s].t && q.doubleValue>m) { m = q.doubleValue; A = shown[q]; } } // trimming moves the start, so take the live stroke it came from
      fprintf(o,"S,%ld,%.4f,%.4f\n",id,p[s].t,p[e-1].t); const Dot *q = D.bytes; for (long i=0;i<D.length/sizeof(Dot);i++) fprintf(o,"D,%ld,%.4f,%.4f,%.3f\n",id,q[i].x,q[i].y,q[i].w); q = A.bytes; for (long i=0;i<A.length/sizeof(Dot);i++) fprintf(o,"A,%ld,%.4f,%.4f\n",id,q[i].x,q[i].y);
      for (long i=s;i<e;i++) fprintf(o,"P,%ld,%.4f,%.4f,%.4f,%.4f,%.4f,%.1f\n",id,p[i].t,p[i].x*MMX,p[i].y*MMY,p[i].rx*MMX,p[i].ry*MMY,p[i].f); s = e; }
    if (P.length) { [marks() removeAllObjects]; [undos removeAllObjects]; } if (!pad->down) [shown removeAllObjects]; if (!held && !pad->pts.length) wasHeld = NO;
    if (pad->down && held) { double t0 = ((const Pt*)lastStroke(pad->pts).bytes)->t; z = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
      /*live*/ NSMutableData *u = [lastStroke(pad->pts) mutableCopy]; if (pad->anchor && u.length<4000*sizeof(Pt)) steady(u.mutableBytes,u.length/sizeof(Pt),pad->ax,pad->ay,YES); NSData *d = clean(u,.4); /*live*/ // eval/run.py puts the lines LiveView draw has here, so the two cannot drift apart
      double us = usSince(z); [tf appendBytes:&us length:sizeof us]; if (d.length) { const Dot *q = (const Dot*)d.bytes+d.length/sizeof(Dot)-1; shown[@(t0)] = d; fprintf(o,"V,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n",t,t0,q->x,q->y,pad->px*MMX,pad->py*MMY); } } };
  while (fgets(l,sizeof l,f)) { BOOL T = NO, F = NO; if (sscanf(l,"%lf,P,%63[^,\n]",&a,w)==2) { if (strncmp(w,"click",5)) fprintf(o,"K,%.4f,%s\n",a,w); if (!guides && !strncmp(w,"trace_",6)) { guides = YES;
        for (int i=FIRST;i<nTasks;i++) { NSData *g = guide(i); const Pt *p = g.bytes; for (long k=0;k<g.length/sizeof(Pt);k++) fprintf(o,"G,%d,%d,%.4f,%.4f\n",i,p[k].start,p[k].x*MMX,p[k].y*MMY); } } continue; }
    T = sscanf(l,"%lf,T,%lf,%lf,%lf,%lf",&t,&a,&b,&c,&d)==5; if (!T) F = sscanf(l,"%lf,F,%lf,%lf,%lf",&t,&a,&b,&c)==4; if (!T && !F) continue;
    if (!next || t-next>60) next = t; while (next<t) { look(next); next += 1/60.; }
    uint64_t z = clock_gettime_nsec_np(CLOCK_UPTIME_RAW); if (T) { fingerAt(a,b,c,t); [pad touchN:a x:b y:c size:d t:t]; box = mm; } else { long had = pad->raw.length; pressAt(c,t); box = mm; [pad forceX:a y:b f:c t:t]; double u = usSince(z); [tr appendBytes:&u length:sizeof u];
      if (pad->raw.length>had) { const Pt *r = (const Pt*)((const char*)pad->raw.bytes+pad->raw.length)-1; fprintf(o,"N,%.4f,%.4f,%.4f,%.1f\n",t,r->x*MMX,r->y*MMY,r->f); } } }
  [pad finish]; look(next); fclose(f); if (fclose(o)) return 1; pct("reading",tr); pct("live",tf); pct("finish",te); return 0; }
static void onCrash(int s) { clickOn(); signal(s,SIG_DFL); raise(s); }

int main(int argc, char **argv) { @autoreleasepool {
  if (argc>1 && !strcmp(argv[1],"--guard")) return guardEnd();   // no window server, no Dock icon
  if (argc>2 && !strcmp(argv[1],"--apptest")) return victim(argv[2]);
  [NSApplication sharedApplication]; NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
  pad = [[Pad alloc] initWithFrame:NSMakeRect(0,0,1000,666)]; pad->step = pad->tr = -1; [pad clear]; if (getenv("HC")) HC = atof(getenv("HC")); if (getenv("TC")) TC = atof(getenv("TC")); if (getenv("TURN")) TURN = atof(getenv("TURN")); if (getenv("LEAD")) LEAD = atof(getenv("LEAD")); if (getenv("HT")) HT = atof(getenv("HT"));
  if (argc>2 && !strcmp(argv[1],"--alonetest")) { // runs the --alone steps at once, silently and without the trackpad, and checks that each one is saved
    FILE *f = pad->log = fopen(argv[2],"wx"); if (!f) { puts("that file exists"); return 1; } quiet = YES; steps = alone; nSteps = sizeof alone/sizeof *alone; double secs = 0; [pad begin]; for (int i=0;i<nSteps;i++) { secs += steps[i].secs; pad->stepEnd = 0; [pad tick]; } fclose(f); pad->log = NULL;
    NSString *got = [NSString stringWithContentsOfFile:@(argv[2]) encoding:NSUTF8StringEncoding error:nil]; int lost = 0; for (int i=0;i<nSteps;i++) lost += ![got containsString:[NSString stringWithFormat:@",P,%s,",steps[i].name]]; printf("alone steps %d, %.0f seconds, lost %d, finished %s\n",nSteps,secs,lost,[got containsString:@",P,done,"]?"yes":"NO"); return lost>0; }
  if (argc>2 && !strcmp(argv[1],"--alone2test")) { quiet = YES; steps = alone2; nSteps = nAlone2; return a2Test(pad,argv[2]); } // the self-paced recording with made-up writers and a made-up clock
  if (argc>2 && !strcmp(argv[1],"--selftest")) { // synthetic circle alone, then the same circle mixed with a finger at (.9,.12)
    for (int pass=0;pass<3;pass++) { double worst = 0, t = 0; [pad clear]; [pad touchN:0 x:0 y:0 size:0 t:0];
      if (pass) { [pad touchN:1 x:.9 y:.12 size:.5 t:0]; for (int i=0;i<90;i++) [pad forceX:.9 y:.12 f:MIN(30,i*4) t:t+=1/120.]; }
      [pad finish]; long early = pad->pts.length;
      for (int i=0;i<=400;i++) { double a=i*M_PI/200, x=.5+.2*cos(a), y=.5+.33*sin(a), P=MIN(60,10+i*8), G=pass?30:0; t += 1/120.;
        if (pass==2 && i%50>45) { [pad forceX:.498 y:.491 f:5 t:t]; continue; }   // four bad readings in a row
        [pad forceX:(x*P+.9*G)/(P+G) y:(y*P+.12*G)/(P+G) f:P+G t:t];
        if (pad->raw.length) { const Pt *r = (const Pt*)pad->raw.bytes+pad->raw.length/sizeof(Pt)-1; worst = MAX(worst,hypot(r->x-x,r->y-y)); } }
      [pad finish]; int strokes = 0; const Pt *p = pad->pts.bytes; for (NSUInteger i=0;i<pad->pts.length/sizeof(Pt);i++) strokes += p[i].start;
      printf("pass %d: strokes=%d kept=%lu dropped=%ld false_ink=%ld worst_error=%.3f\n",pass,strokes,pad->raw.length/sizeof(Pt),pad->off,early,worst); }
    pad->hex = YES;
    NSBitmapImageRep *b = [pad bitmapImageRepForCachingDisplayInRect:pad.bounds]; [pad cacheDisplayInRect:pad.bounds toBitmapImageRep:b];
    [[b representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[2]) atomically:YES]; return 0; }
  if (argc>3 && !strcmp(argv[1],"--tracetest")) { // pretend to trace everything, shifted 3 mm right and 2 mm up; writes a log for --score, and a picture
    pad->log = fopen(argv[2],"w"); double t = 1000; [pad traceTo:0];
    for (int i=0;i<nTasks;i++) { NSData *g = isPress(i)?nil:dense(guide(i)), *q = isPress(i)?nil:guide(i); if (pad->tr!=i) { printf("stuck: wanted %d, at %d\n",i,pad->tr); return 1; }
      [pad touchN:1 x:.92 y:.1 size:1 t:t]; for (int k=0;k<60;k++) [pad forceX:.92 y:.1 f:40 t:t+=1/120.];
      const Pt *p = q.bytes; long n = isPress(i)?1:q.length/sizeof(Pt);
      for (long a=0;a<n;) { long b = a+1; while (b<n && !p[b].start) b++; double X=0,Y=0; int rounds = isPress(i)?100:0;
        for (long k=a;k<b||rounds>0;k++) { double tx = isPress(i)?tasks[i].x:p[k].x, ty = isPress(i)?tasks[i].y:p[k].y; int m = isPress(i)||k==a?10:1+hypot((tx-X)*MMX,(ty-Y)*MMY)/.8; double x0=X,y0=Y;
          for (int u=1;u<=m;u++) { double x = (k==a||rounds?tx:x0+(tx-x0)*u/m)+3/MMX, y = (k==a||rounds?ty:y0+(ty-y0)*u/m)+2/MMY; [pad forceX:(x*60+.92*40)/100 y:(y*60+.1*40)/100 f:100 t:t+=1/120.]; } X=tx; Y=ty; if (rounds) { rounds-=10; if (rounds<=0) break; } }
        for (int k=0;k<40;k++) { [pad forceX:.92 y:.1 f:40 t:t+=1/120.]; [pad traceAt:t]; } a = b; }
      if (i==14) { NSBitmapImageRep *r = [pad bitmapImageRepForCachingDisplayInRect:pad.bounds]; [pad cacheDisplayInRect:pad.bounds toBitmapImageRep:r]; [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[3]) atomically:YES]; }
      if (!isPress(i)) { [pad touchN:0 x:0 y:0 size:0 t:t]; [pad traceAt:t+=.5]; } }
    printf("reached the end: %s\n",pad->tr==nTasks?"yes":"NO"); fclose(pad->log); return 0; }
  if (argc>3 && !strcmp(argv[1],"--score")) { // recording.csv out.png: expected (blue) against actual (black), with distances
    FILE *f = fopen(argv[2],"r"); if (!f) return 1; char l[256]; double t,a,b,c,d; int i = -1; NSImage *sheet = [[NSImage alloc] initWithSize:NSMakeSize(1800,4*298)]; NSMutableDictionary *got = [NSMutableDictionary dictionary];
    while (row(l,sizeof l,f)) { int k; if (sscanf(l,"%lf,P,trace_%d",&t,&k)==2) { i = k; pad->tr = i; [pad clear]; } else if (strstr(l,"trace_redo")) [pad clear]; else if (strstr(l,"trace_ok") && i>=0) { [pad finish]; score(i,pad->pts); got[@(i)] = [pad->pts copy]; i = -1; }
      else if (strstr(l,"trace_skip") && i>=0) { printf("%-14s skipped\n",tasks[i].name); i = -1; }
      else if (touchLine(l,&t,&a,&b,&c,&d)) [pad touchN:a x:b y:c size:d t:t]; else if (sscanf(l,"%lf,F,%lf,%lf,%lf",&t,&a,&b,&c)==4) [pad forceX:a y:b f:c t:t]; }
    [sheet lockFocus]; [NSColor.whiteColor setFill]; NSRectFill(NSMakeRect(0,0,1800,1192)); int cell = 0;
    for (int k=0;k<nTasks;k++) if (!isPress(k)||!k) { NSAffineTransform *m = [NSAffineTransform transform]; [m translateXBy:(cell%4)*450+10 yBy:1192-(cell/4+1)*298*1.3+20]; [NSGraphicsContext saveGraphicsState]; [m concat]; CGFloat w = 430, h = 256;
      [[NSColor colorWithWhite:.8 alpha:1] setStroke]; [NSBezierPath strokeRect:NSMakeRect(0,0,w,h)]; [@(k?tasks[k].name:"presses: blue ring = real spot, black = reading") drawAtPoint:NSMakePoint(4,h+4) withAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:18]}];
      if (k) { NSData *g = guide(k); [NSGraphicsContext saveGraphicsState]; CGContextSetAlpha(NSGraphicsContext.currentContext.CGContext,.35); drawPlain(g,w,h); [NSGraphicsContext restoreGraphicsState]; if (got[@(k)]) drawInk(got[@(k)],0,0,w,h,.5); }
      else for (int q=0;q<nTasks;q++) if (isPress(q)) { [[NSColor colorWithRed:.1 green:.45 blue:1 alpha:1] setStroke]; NSBezierPath *o = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(tasks[q].x*w-9,tasks[q].y*h-9,18,18)]; o.lineWidth = 3; [o stroke];
        const Pt *p = [got[@(q)] bytes]; long n = [got[@(q)] length]/sizeof(Pt); [NSColor.blackColor setFill]; for (long z=0;z<n;z++) [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(p[z].rx*w-2,p[z].ry*h-2,4,4)] fill]; }
      [NSGraphicsContext restoreGraphicsState]; cell++; }
    [sheet unlockFocus]; [[[NSBitmapImageRep imageRepWithData:sheet.TIFFRepresentation] representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[3]) atomically:YES]; return 0; }
  if (argc>5 && !strcmp(argv[1],"--replay")) { // recording.csv out.png from to (CFAbsoluteTime)
    if (getenv("PAGE")) openPage(); FILE *f = fopen(argv[2],"r"); if (!f) return 1; char l[256]; double t,a,b,c,d, t0 = atof(argv[4]), t1 = atof(argv[5]);
    pad->noFilter = getenv("NOFILTER")!=NULL; if (getenv("INK")) pad->ink = atof(getenv("INK"));
    while (row(l,sizeof l,f)) { if ((t=atof(l))<t0||t>t1) continue;
      if (touchLine(l,&t,&a,&b,&c,&d)) [pad touchN:a x:b y:c size:d t:t]; else if (sscanf(l,"%lf,F,%lf,%lf,%lf",&t,&a,&b,&c)==4) [pad forceX:a y:b f:c t:t]; [pad pageAt:t]; }
    [pad finish]; if (pad->page) { [pad commit]; printf("words %lu\n",pad->words.count); } const Pt *q = pad->pts.bytes; int jumps = 0, strokes = 0; for (long i=0;i<(long)(pad->pts.length/sizeof(Pt));i++) { if (q[i].start) strokes++;
      else if (q[i].t-q[i-1].t<.02 && hypot((q[i].rx-q[i-1].rx)*143,(q[i].ry-q[i-1].ry)*85)>6) jumps++; }
    printf("strokes %d, clicks filtered %d, jumps over 6 mm left in ink %d\n",strokes,pad->clicks,jumps); NSBitmapImageRep *r = [pad bitmapImageRepForCachingDisplayInRect:pad.bounds]; [pad cacheDisplayInRect:pad.bounds toBitmapImageRep:r];
    [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[3]) atomically:YES]; return 0; }
  if (argc>4 && !strcmp(argv[1],"--refix")) return refix(pad,argv[2],atof(argv[3]),atof(argv[4]));
  if (argc>2 && !strcmp(argv[1],"--strokes")) return strokes(pad,argv[2]);
  if (argc>2 && !strcmp(argv[1],"--read")) { if (!readerLoad([[NSBundle mainBundle].executablePath stringByDeletingLastPathComponent])) { puts("no model"); return 1; } reading = YES; return strokes(pad,argv[2]); }
  if (argc>2 && !strcmp(argv[1],"--typetest")) { if (!readerLoad([[NSBundle mainBundle].executablePath stringByDeletingLastPathComponent])) { puts("no model"); return 1; } loadHand([[NSBundle mainBundle].executablePath stringByDeletingLastPathComponent]); return typeTest(pad,argv[2],argc>3?argv[3]:NULL); }
  if (argc>3 && !strcmp(argv[1],"--eval")) return evalLog(argv[2],argv[3]); // recording.csv out.csv (a new file)
  if (argc>2 && !strcmp(argv[1],"--inktest")) return inkTest(argv[2],argc>3?argv[3]:NULL);
  if (argc>2 && !strcmp(argv[1],"--learntest")) { wordsOnly = !!getenv("WORDS"); int bad = learnTest(pad,argv[2]); if (argc>3) for (int k=0;k<2;k++) { li = k?NL+1:4; [pad clear]; double t = pad->clk; LAND LEG(.4,.8,.45,.4) RUN(40,0,0,0) LEG(.5,.8,.45,.4) RUN(40,0,0,0)
    NSBitmapImageRep *r = [pad bitmapImageRepForCachingDisplayInRect:pad.bounds]; [pad cacheDisplayInRect:pad.bounds toBitmapImageRep:r]; [[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[NSString stringWithFormat:@"%s-%d.png",argv[3],k] atomically:YES]; } return bad; }
  if (argc>1 && !strcmp(argv[1],"--apptest")) return appTest();
  // From here on the trackpad is live. A mistyped or missing option must never get this far
  if (argc>1 && !strncmp(argv[1],"--",2)) { const char *live[] = {"--app","--on","--film","--trace","--alone","--learn","--words","--clickon","--alone2"}; BOOL ok = NO; for (int i=0;i<9;i++) ok |= !strcmp(argv[1],live[i]); if (!ok) { fprintf(stderr,"unknown option, or something missing after it: %s\n",argv[1]); return 2; } }
  // The app and the recording tools share one lock: two of them would fight over the click, and the guard of one would leave it off for the other. The wait is for a guard that is just finishing
  if (argc<2 || strcmp(argv[1],"--clickon")) { BOOL test = !!getenv("GUARDFILE"); if (!onlyOne(test?0:2)) { puts("PencilPad is already open. Quit it first (pencil icon in the menu bar, Quit PencilPad), then try again"); return 1; } if (test) return 3; } // tests never go further
  void *h = dlopen("/System/Library/PrivateFrameworks/MultitouchSupport.framework/MultitouchSupport",RTLD_NOW);
  void *(*mk)(void) = dlsym(h,"MTDeviceCreateDefault"); int (*go)(void*,int) = dlsym(h,"MTDeviceStart");
  void (*rt)(void*,void*) = dlsym(h,"MTRegisterContactFrameCallback"); int (*rf)(void*,void*) = dlsym(h,"MTRegisterForceCentroidCallback");
  void *dev = mk&&go&&rt&&rf ? mk() : NULL; if (!dev) { puts("trackpad not available"); return 1; }
  trackpad = dev; setClick = dlsym(h,"MTDeviceSetSystemForceResponseEnabled"); getClick = dlsym(h,"MTDeviceGetSystemForceResponseEnabled");
  int (*size)(void*,int*,int*) = dlsym(h,"MTDeviceGetSensorSurfaceDimensions"); int wide = 0, high = 0; if (size && !size(dev,&wide,&high)) setSize(wide/100.,high/100.);
  if (argc>1 && !strcmp(argv[1],"--clickon")) { clickOn(); printf("trackpad click is %s\n",getClick&&getClick(dev)?"ON":"OFF"); return 0; }
  if ([NSBundle.mainBundle.bundlePath hasSuffix:@".app"]) { // the product: menu bar, floating strip, typing. Nothing written here is recorded, except words the user corrects

    NSString *res = NSBundle.mainBundle.resourcePath; NSApp.activationPolicy = NSApplicationActivationPolicyAccessory; if (!readerLoad(res)) { M.nets = 0; puts("no reader: Mark and Draw only"); } else loadHand(res);
    FILE *mine = fopen([NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/PencilPad/my-words.txt"].UTF8String,"r"); if (mine && M.nets) { char w[64]; while (fscanf(mine,"%63s",w)==1) { for (char *c=w;*c;c++) *c = tolower(*c); addWord(w,-9); } fclose(mine); }
    startGuard(); clickOn(); atexit(clickOn); int bad[] = {SIGSEGV,SIGBUS,SIGABRT,SIGILL,SIGTRAP}; for (int i=0;i<5;i++) signal(bad[i],onCrash);
    static dispatch_source_t q[3]; int sg[] = {SIGINT,SIGTERM,SIGHUP}; for (int i=0;i<3;i++) { signal(sg[i],SIG_IGN); q[i] = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL,sg[i],0,dispatch_get_main_queue()); dispatch_source_set_event_handler(q[i],^{ [NSApp terminate:nil]; }); dispatch_resume(q[i]); }
    buildUI(); const char *play = getenv("PLAY"); if (play) feed(play); else { rt(dev,onTouch); rf(dev,onForce); } if (!play && go(dev,0)) { puts("trackpad start failed"); return 1; }
    mtMake = mk; mtStart = go; mtStop = dlsym(h,"MTDeviceStop"); mtTouch = rt; mtForce = rf;
    [NSTimer scheduledTimerWithTimeInterval:1/60. repeats:YES block:^(NSTimer *t){ typeTick(); }]; if (argc>1 && !strcmp(argv[1],"--on")) setWriting(YES); [NSApp run]; return 0; }
  NSString *dir = [[[NSBundle mainBundle].executablePath stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"logs"];
  NSString *path = [dir stringByAppendingFormat:argc>1 && !strncmp(argv[1],"--alone",7)?@"/alone-%.0f.csv":@"/run-%.0f.csv",[NSDate date].timeIntervalSince1970]; wordsOnly = argc>1 && !strcmp(argv[1],"--words"); BOOL learn = wordsOnly || argc>1 && !strcmp(argv[1],"--learn"); int from = 0;
  if (learn) { NSString *pd = [[dir stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"practice"]; [NSFileManager.defaultManager createDirectoryAtPath:[pd stringByAppendingPathComponent:@"locked"] withIntermediateDirectories:YES attributes:nil error:nil];
    if (wordsOnly) { ls = 0; path = [pd stringByAppendingPathComponent:@"words-1.csv"]; from = doneIn(path); if (from>=ITEMS) { puts("the word practice is finished"); return 0; } printf("word practice, starting at %d of %d\n",from+1,ITEMS); }
    else for (ls=0;ls<SESSIONS;ls++) { path = sessionPath(pd,ls); if ((from=doneIn(path))<ITEMS) break; } if (ls==SESSIONS) { puts("all three practice sessions are finished"); return 0; } if (!wordsOnly) printf("practice session %d of %d, starting at %d of %d\n",ls+1,SESSIONS,from+1,ITEMS); }
  pad->log = fopen(path.UTF8String,learn?"a":"w"); if (learn && !pad->log) { puts("could not save the practice session"); return 1; } printf("recording to %s\n",pad->log?path.UTF8String:"NOWHERE (could not open log)"); fflush(stdout);
  if (MMX!=143 || MMY!=85) [pad mark:[NSString stringWithFormat:@"pad_%.2f_%.2f",MMX,MMY].UTF8String];
  rt(dev,onTouch); rf(dev,onForce); int s = go(dev,0); if (s) { printf("trackpad start failed: %d\n",s); return 1; }
  BOOL trace = argc>1 && !strcmp(argv[1],"--trace"); if (learn) [pad learnTo:from]; else if (trace) [pad traceTo:FIRST]; else if (argc>1 && !strcmp(argv[1],"--alone")) { steps = alone; nSteps = sizeof alone/sizeof *alone; } else if (argc>1 && !strcmp(argv[1],"--alone2")) { steps = alone2; nSteps = nAlone2; setenv("NOFINGER","1",1); } else openPage(); NSWindow *w = [[NSWindow alloc] initWithContentRect:pad.frame styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
  w.title = @"PencilPad"; w.contentView = pad; w.releasedWhenClosed = NO; [w center]; [w makeKeyAndOrderFront:nil]; [w makeFirstResponder:pad];
  [NSNotificationCenter.defaultCenter addObserverForName:NSWindowWillCloseNotification object:w queue:nil usingBlock:^(NSNotification *n){ [NSApp terminate:nil]; }];
  startGuard(); atexit(clickOn); static dispatch_source_t src[3]; int sig[] = {SIGINT,SIGTERM,SIGHUP};
  for (int i=0;i<3;i++) { signal(sig[i],SIG_IGN); src[i] = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL,sig[i],0,dispatch_get_main_queue()); dispatch_source_set_event_handler(src[i],^{ [NSApp terminate:nil]; }); dispatch_resume(src[i]); }
  if (setClick) setClick(dev,false); BOOL off = getClick && !getClick(dev); printf("trackpad click is %s\n",off?"OFF until you quit":"still ON"); fflush(stdout); [pad mark:off?"click_off":"click_on"];
  if (argc>1 && !strcmp(argv[1],"--film") && filmOpen(pad,dir)) [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationWillTerminateNotification object:nil queue:nil usingBlock:^(NSNotification *n){ filmClose(); }];
  [NSTimer scheduledTimerWithTimeInterval:1/60. repeats:YES block:^(NSTimer *t){ [pad tick]; }]; if (SPOKEN) [pad begin];   // starts by itself: waiting for a key is how the first test was lost
    [NSApp activateIgnoringOtherApps:YES]; [NSApp run]; } return 0; }

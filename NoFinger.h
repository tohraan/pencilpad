// Writing with the Pencil and no finger on the trackpad. Off unless NOFINGER=1 or: defaults write (app) noFinger -bool YES
//
// Without a touch the trackpad slowly takes any push for its new zero: zero += 0.067 x reading, every third reading. So a push
// fades to nothing in about half a second. Adding the lost part back gives the true push and place: true = reading + zero.
// Two things remain unknown. (1) Below about 10 units the trackpad gives no place at all, so the end of a long stroke is gone.
// (2) Some zero is left over from the stroke before. One number, `a`, describes it. It bends the path most where the push is light,
// so every value is tried and the ones that leave a smooth path on the trackpad are likely. The spread of those is the error bar:
// ink whose error bar is too wide is not drawn.
#include <math.h>
#include <string.h>
#define NFN 1200               // readings kept, about 10 s
#define NFG 91                 // values of the leftover tried, -40 to 230 in steps of 3
static double NFK = .067/.02445, NFR = .1, NFS = 12, NFP = 2, NFM = 2.5, NFE = 8; // fade per second, share of the old zero still there at the next stroke, its spread (units), usual change of speed (mm per step), widest error bar drawn (mm), and the least error the leftover is believed to have (units)
static int NFX = 5; static double NFT = .4; // an end below the reading floor is carried on in a straight line: at most this many readings, and not once the push is under this share of the peak
typedef struct { double t, f, mx, my, g, gx, gy; } NfR;    // time, reading and moments (mm), zero grown since landing
typedef struct { double x, y, f, sd, t; } NfP;             // place in mm, true push, error bar in mm
static struct { NfR r[NFN]; int n; double g[3], c[2], old, oldT, last, lx, ly; double a, sd, rough; int more, dead, quiet; } nf;
static void nfForget(void) { memset(&nf,0,sizeof nf); nf.c[0] = 71.5; nf.c[1] = 42.5; nf.oldT = -1e18; nf.last = -1e18; }
static double nfPlace(const NfR *r, double a, double *x, double *y) { double F = r->f+r->g+a, G = F<3?3:F; *x = (r->mx+r->gx+a*nf.c[0])/G; *y = (r->my+r->gy+a*nf.c[1])/G; return F; }
// Works out the leftover from the whole stroke so far. O(readings x 91): about 0.1 ms.
static void nfSolve(double gap) {
  double mu = NFR*nf.old, S = NFS+.03*nf.old+.4*nf.old*exp(-gap/.1), C[NFG], best = 1e18, rough = 0; int step = 1+nf.n/250;
  for (int k=0;k<NFG;k++) { double a = -40+3*k, c = (a-mu)*(a-mu)/(S*S), x[3] = {0}, y[3] = {0}, tx[3] = {0}, q = 0; int m = 0;
    for (int i=0;i<nf.n;i+=1) { double X, Y, F = nfPlace(nf.r+i,a,&X,&Y); if (F<8) c += (8-F)*(8-F)/9;
      double ox = X<0?-X:X>143?X-143:0, oy = Y<0?-Y:Y>85?Y-85:0; c += (ox*ox+oy*oy)/4;
      x[0]=x[1]; x[1]=x[2]; x[2]=X; y[0]=y[1]; y[1]=y[2]; y[2]=Y; tx[0]=tx[1]; tx[1]=tx[2]; tx[2]=nf.r[i].t;
      if (i<2 || i%step || tx[2]-tx[0]>.021) continue;
      const NfR *p = nf.r+i-1; double f = p->f+p->g, G = (p->f+p->g+a)/f, H = fmax(3,p->f+p->g+a), s2 = NFP*NFP+150/(H*H), dx = (x[2]-2*x[1]+x[0])*G, dy = (y[2]-2*y[1]+y[0])*G; // G: squeezing the whole path together must not count as smoother
      double z = (dx*dx+dy*dy)/s2; c += 6*step*log1p(z/4); q += z>8; m++; }
    C[k] = c; if (c<best) { best = c; rough = m?q/m:1; } }
  double w = 0, w1 = 0, w2 = 0; for (int k=0;k<NFG;k++) { double a = -40+3*k, p = exp(-(C[k]-best)/2); w += p; w1 += p*a; w2 += p*a*a; }
  nf.a = w1/w; nf.sd = sqrt(fmax(0,w2/w-nf.a*nf.a)+NFE*NFE); nf.rough = rough; }
static void nfEnd(void) { if (nf.n) { double z = nf.g[0]+nf.a; if (z>5) { nf.c[0] = (nf.g[1]+nf.a*nf.c[0])/z; nf.c[1] = (nf.g[2]+nf.a*nf.c[1])/z; } nf.old = fmax(0,z); nf.oldT = nf.last; } nf.n = nf.more = nf.dead = 0; nf.g[0] = nf.g[1] = nf.g[2] = 0; }
// One reading, place 0-1. `touched`: a finger is on the trackpad. Returns YES if the stroke in out[] (at most NFN+NFX points) is fit to draw.
static int nfRead(double x, double y, double f, double t, int touched, double gapMax, NfP *out, int *count) {
  *count = 0;
  if (touched) { nfForget(); nf.quiet = 1; nf.last = t; return 0; }          // any touch: this push is a finger, not the Pencil. Drop everything
  if (nf.quiet) { double wait = t-nf.last; nf.last = t; if (wait<.15) return 0; nf.quiet = 0; }  // the push of a lifting finger lingers: wait until it has been silent
  double dtr = t-nf.last; if (nf.n && dtr>gapMax) nfEnd();
  if (nf.n && nf.more>8) nfEnd();   // readings still come, but the push is gone
  int ok = f>10; if (!nf.n && !ok) { nf.last = t; return 0; }
  if (nf.n) { double h = fmin(dtr,.08)*NFK*fmax(0,nf.r[nf.n-1].f); if (nf.more) h *= .5; nf.g[0] += h; nf.g[1] += h*nf.lx; nf.g[2] += h*nf.ly; }
  nf.last = t; if (nf.n>=NFN) { nf.dead = 1; }
  if (ok && !nf.dead) { nf.lx = x*143; nf.ly = y*85; nf.r[nf.n++] = (NfR){t,f,f*nf.lx,f*nf.ly,nf.g[0],nf.g[1],nf.g[2]}; nf.more = 0; } else nf.more++;
  if (nf.n<8 || nf.dead) return 0;
  nfSolve(nf.r[0].t-nf.oldT); int lo = 0, hi, m = 0;
  for (int i=0;i<nf.n;i++) { NfP p; p.f = nfPlace(nf.r+i,nf.a,&p.x,&p.y); double z = nf.r[i].g+nf.a, F = fmax(3,p.f); p.t = nf.r[i].t;
    p.sd = hypot(hypot(hypot(p.x-nf.c[0],p.y-nf.c[1])*nf.sd,60),hypot(.02*z*30,5))/F; if (p.x<-3||p.x>146||p.y<-3||p.y>88) p.sd = 99; out[m++] = p; }
  hi = m; while (lo<hi && out[lo].sd>NFM) lo++; while (hi>lo && out[hi-1].sd>NFM) hi--;
  int bad = 0; for (int i=lo;i<hi;i++) bad += out[i].sd>NFM;
  if (hi-lo<8 || bad*10>hi-lo || nf.rough>.25) return 0;
  double top = 0; for (int i=lo;i<hi;i++) top = fmax(top,out[i].f);
  if (hi==m && nf.more && m>=6) { NfP a = out[m-6], b = out[m-1]; double T = b.t-a.t, d = fmin(0,(b.f-a.f)/T); int e = nf.more<NFX?nf.more:NFX; // on in a straight line, while the push would still have been firm
    if (T>0 && T<.07) for (int i=1;i<=e && b.f+d*.00815*i>NFT*top;i++) { NfP p = b; p.x += (b.x-a.x)/T*.00815*i; p.y += (b.y-a.y)/T*.00815*i; p.t += .00815*i; p.f += d*.00815*i; out[m++] = p; } hi = m; }
  memmove(out,out+lo,(hi-lo)*sizeof *out); *count = hi-lo; return 1; }

#ifdef __OBJC__
@interface Pad () - (void)finish; @end
// The one hook, called for every reading. Returns YES if the reading was dealt with here. Not in the menu bar app yet: there the resting finger also places the box.
static BOOL nfInk(Pad *p, double x, double y, double f, double t) {
  static int on = -1; if (on<0) { on = (getenv("NOFINGER") ? atoi(getenv("NOFINGER")) : [NSUserDefaults.standardUserDefaults boolForKey:@"noFinger"]) && ![NSBundle.mainBundle.bundlePath hasSuffix:@".app"]; nfForget(); }
  if (!on) return NO;
  static NfP out[NFN+16]; static BOOL mine; int n, ok = nfRead(x,y,f,t,p->touches>0,MAX(.07,3.2*p->dt),out,&n);
  if (p->touches) { mine = NO; return NO; }
  if (!nf.n) { if (p->down && mine) [p finish]; mine = NO; return YES; }
  if (p->down && mine) { long s = p->pts.length/sizeof(Pt); Pt *q = p->pts.mutableBytes; while (s>0 && !q[s-1].start) s--; p->pts.length = MAX(0,s-1)*sizeof(Pt); p->down = NO; } // the whole stroke is worked out again with every reading
  mine = ok; if (!ok) return YES;
  double X = 0, Y = 0; for (int i=0;i<n;i++) { double u = out[i].x/143, v = out[i].y/85, P = out[i].f, a = i?1-pow(1-(.15+.5*MIN(1,P/100)),MAX(1,MIN(6,(out[i].t-out[i-1].t)*120))):1;
    X += a*(u-X); Y += a*(v-Y); Pt q = {X,Y,P,i==0,u,v,out[i].t}; [p->pts appendBytes:&q length:sizeof q]; }
  p->px = X; p->py = Y; p->pt = p->inkT = t; p->down = YES; if (!nf.more) p->lastT = t; return YES; }
#endif

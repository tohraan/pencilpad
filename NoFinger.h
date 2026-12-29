// Writing with the Pencil and no finger on the trackpad. Off unless NOFINGER=1 or: defaults write (app) noFinger -bool YES
//
// Without a touch the trackpad slowly takes any push for its new zero: zero += 0.067 x reading, every third reading. So a push
// fades to nothing in about half a second. Adding the lost part back gives the true push and place: true = reading + zero.
// Two things remain unknown. (1) Below about 10 units the trackpad gives no place at all, so the end of a long stroke is gone.
// (2) Some zero is left over from the stroke before. One number, `a`, describes it. It bends the path most where the push is light,
// so every value is tried and the ones that leave a smooth path on the trackpad are likely. The spread of those is the error bar:
// ink whose error bar is too wide is not drawn.
// Without a touch the trackpad also looks away: about once in half a second of pushing the readings stop for 68 ms, sometimes 133, and
// after a second of rest it may notice a push up to 68 ms late. With a touch that never happens. The holes are bridged with a curve.
#include <math.h>
#include <string.h>
#define NFN 1200               // readings kept, about 10 s
#define NFO 2000               // most points in a finished stroke, bridges included
#define NFG 91                 // values of the leftover tried, -40 to 230 in steps of 3
static double NFK = .067/.02445, NFR = .1, NFS = 12, NFP = 2, NFM = 2.5, NFE = 8; // fade per second, share of the old zero still there at the next stroke, its spread (units), usual change of speed (mm per step), widest error bar drawn (mm), and the least error the leftover is believed to have (units)
static double NFJ = .15; // a push that vanishes while firm is waited for this long (s)
static int NFX = 5; static double NFT = .4; // an end below the reading floor is carried on in a straight line: at most this many readings, and not once the push is under this share of the peak
typedef struct { double t, f, mx, my, g, gx, gy; } NfR;    // time, reading and moments (mm), zero grown since landing
typedef struct { double x, y, f, sd, t; } NfP;             // place in mm, true push, error bar in mm
static struct { NfR r[NFN]; int n; double g[3], c[2], old, oldT, last, lx, ly; double a, sd, rough, top; int more, dead, quiet; } nf;
static void nfForget(void) { memset(&nf,0,sizeof nf); nf.c[0] = 71.5; nf.c[1] = 42.5; nf.oldT = -1e18; nf.last = -1e18; }
static double nfPlace(const NfR *r, double a, double *x, double *y) { double F = r->f+r->g+a, G = F<3?3:F; *x = (r->mx+r->gx+a*nf.c[0])/G; *y = (r->my+r->gy+a*nf.c[1])/G; return F; }
// Works out the leftover from the whole stroke so far. O(readings x 91): about 0.1 ms.
static void nfSolve(double gap) {
  double rise = 5; for (int i=1;i<4 && i<nf.n;i++) rise = fmax(rise,nf.r[i].f-nf.r[i-1].f);
  double late = fmin(8,nf.r[0].f/rise-1), miss = late>1 ? late*.00815*NFK*nf.r[0].f*.5 : 0;   // noticed late: some fading was missed too
  double mu = NFR*nf.old+miss, S = NFS+.03*nf.old+.4*nf.old*exp(-gap/.1)+miss*.5, C[NFG], best = 1e18, rough = 0; int step = 1+nf.n/250;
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
static void nfEnd(void) { if (nf.n) { double z = nf.g[0]+nf.a; if (z>5) { nf.c[0] = (nf.g[1]+nf.a*nf.c[0])/z; nf.c[1] = (nf.g[2]+nf.a*nf.c[1])/z; } nf.old = fmax(0,z); nf.oldT = nf.last; } nf.n = nf.more = nf.dead = 0; nf.g[0] = nf.g[1] = nf.g[2] = nf.top = 0; }
static int nfFirm(void) { return nf.n && !nf.more && nf.r[nf.n-1].f>fmax(25,.2*nf.top); }  // the last reading was no lift

// A dot or tap: the Pencil hardly moves, so place and leftover follow from a straight line fit: moment + leftover x c = place x (push + leftover).
// Only short presses, and only if standing still explains every reading. Otherwise it is a small stroke like any other.
// Only the firm part has to stand still: light starts and ends roll or slide up to 10 mm.
static double NFD = 1.5, NFW = 2, NFO1 = 5, NFL = .16; static int NFQ = 4;   // widest scatter of a dot (times the usual noise), how far a tap rolls (mm), its widest error bar (mm), its longest time (s), fewest readings
static int nfTap(NfP *out, int *count) {
  if (nf.n<NFQ || nf.r[nf.n-1].t-nf.r[0].t>NFL || nf.top<35) return 0;
  int n = 0; double best = 1e18, w = 0, w1 = 0, w2 = 0, X = 0, Y = 0, XX = 0, S = NFS+.03*nf.old; static double C[NFG], bx[NFG], by[NFG], q[NFG];
  for (int k=0;k<NFG;k++) { double a = -40+3*k, F2 = 0, sx = 0, sy = 0, c, r2 = 0; int bad = 0; for (int i=0;i<nf.n;i++) { if (!k) n += nf.r[i].f>=.45*nf.top; double x, y, F = nfPlace(nf.r+i,a,&x,&y); if (F<8) bad = 1; F = fmax(F,3); F2 += F*F; sx += x*F*F; sy += y*F*F; }
    bx[k] = sx/F2; by[k] = sy/F2; c = 0; for (int i=0;i<nf.n;i++) { double x, y, F = nfPlace(nf.r+i,a,&x,&y), z = ((x-bx[k])*(x-bx[k])+(y-by[k])*(y-by[k]))/(NFW*NFW+64/(F*F)); c += 6*log1p(z/4); if (nf.r[i].f>=.45*nf.top) r2 += z; }
    q[k] = sqrt(r2/n); C[k] = c+pow((a-NFR*nf.old)/S,2)+(bad||bx[k]<0||bx[k]>143||by[k]<0||by[k]>85?1e6:0); best = fmin(best,C[k]); }
  double qb = 0; for (int k=0;k<NFG;k++) { double p = exp(-(C[k]-best)/2); w += p; w1 += p*(-40+3*k); w2 += p*(-40+3*k)*(-40+3*k); X += p*bx[k]; Y += p*by[k]; XX += p*(bx[k]*bx[k]+by[k]*by[k]); qb += p*q[k]; }
  X /= w; Y /= w; double sd = sqrt(fmax(0,XX/w-X*X-Y*Y)); if (best>=1e6 || qb/w>NFD || sd>NFO1) return 0;
  nf.a = w1/w; nf.sd = sqrt(fmax(0,w2/w-nf.a*nf.a)+NFE*NFE); int m = nf.n<8?8:nf.n; for (int i=0;i<m;i++) { int j = i<nf.n?i:nf.n-1; out[i] = (NfP){X,Y,nf.top,sd,nf.r[j].t+.001*(i-j)}; } *count = m; return 1; }
static int nfBridge(NfP *o, int m) { static NfP b[NFO]; int k = 0;   // a curve through the holes, leaving and arriving at the speed on either side
  for (int i=0;i<m;i++) { if (i>2 && i+3<m && o[i].t-o[i-1].t>.03) { NfP *p = o+i-1, *q = o+i; double T = q->t-p->t, ta = p->t-p[-2].t, tb = q[2].t-q->t, ax = (p->x-p[-2].x)/ta*T, ay = (p->y-p[-2].y)/ta*T, bx = (q[2].x-q->x)/tb*T, by = (q[2].y-q->y)/tb*T; int e = T/.00815;
      for (int j=1;j<e && k<NFO-1;j++) { double u = (double)j/e, h1 = u*u*(3-2*u), h2 = u*(1-u)*(1-u), h3 = u*u*(u-1); NfP n = *p; n.x += h1*(q->x-p->x)+h2*ax+h3*bx; n.y += h1*(q->y-p->y)+h2*ay+h3*by; n.f += u*(q->f-p->f); n.sd += u*(q->sd-p->sd); n.t += u*T; b[k++] = n; } }
    if (k<NFO-1) b[k++] = o[i]; }
  memcpy(o,b,k*sizeof *b); return k; }
// One reading, place 0-1. `touched`: a finger is on the trackpad. Returns YES if the stroke in out[] (at most NFO points) is fit to draw.
static int nfRead(double x, double y, double f, double t, int touched, double gapMax, NfP *out, int *count) {
  *count = 0;
  if (touched) { nfForget(); nf.quiet = 1; nf.last = t; return 0; }          // any touch: this push is a finger, not the Pencil. Drop everything
  if (nf.quiet) { double wait = t-nf.last; nf.last = t; if (wait<.15) return 0; nf.quiet = 0; }  // the push of a lifting finger lingers: wait until it has been silent
  double dtr = t-nf.last; if (nf.n && dtr>(nfFirm()?fmax(NFJ,gapMax):gapMax)) nfEnd();
  if (nf.n && nf.more>8) nfEnd();   // readings still come, but the push is gone
  int ok = f>10; if (!nf.n && !ok) { nf.last = t; return 0; }
  if (nf.n) { double h = (1-exp(-dtr*NFK))*fmax(0,nf.r[nf.n-1].f); if (nf.more) h *= .5; nf.g[0] += h; nf.g[1] += h*nf.lx; nf.g[2] += h*nf.ly; }
  nf.last = t; if (nf.n>=NFN) { nf.dead = 1; }
  if (ok && !nf.dead) { nf.lx = x*143; nf.ly = y*85; nf.r[nf.n++] = (NfR){t,f,f*nf.lx,f*nf.ly,nf.g[0],nf.g[1],nf.g[2]}; nf.top = fmax(nf.top,f); nf.more = 0; } else nf.more++;
  if (nf.dead) return 0;
  if (nfTap(out,count)) return 1;
  if (nf.n<8) return 0;
  nfSolve(nf.r[0].t-nf.oldT); int lo = 0, hi, m = 0;
  for (int i=0;i<nf.n;i++) { NfP p; p.f = nfPlace(nf.r+i,nf.a,&p.x,&p.y); double z = nf.r[i].g+nf.a, F = fmax(3,p.f); p.t = nf.r[i].t;
    p.sd = hypot(hypot(hypot(p.x-nf.c[0],p.y-nf.c[1])*nf.sd,60),hypot(.02*z*30,5))/F; if (p.x<-3||p.x>146||p.y<-3||p.y>88) p.sd = 99; out[m++] = p; }
  hi = m; while (lo<hi && out[lo].sd>NFM) lo++; while (hi>lo && out[hi-1].sd>NFM) hi--;
  int bad = 0; for (int i=lo;i<hi;i++) bad += out[i].sd>NFM;
  if (hi-lo<8 || bad*10>hi-lo || nf.rough>.25) return 0;
  double top = 0; for (int i=lo;i<hi;i++) top = fmax(top,out[i].f);
  if (hi==m && nf.more && m>=6) { NfP a = out[m-6], b = out[m-1]; double T = b.t-a.t, d = fmin(0,(b.f-a.f)/T); int e = nf.more<NFX?nf.more:NFX; // on in a straight line, while the push would still have been firm
    if (T>0 && T<.07) for (int i=1;i<=e && b.f+d*.00815*i>NFT*top;i++) { NfP p = b; p.x += (b.x-a.x)/T*.00815*i; p.y += (b.y-a.y)/T*.00815*i; p.t += .00815*i; p.f += d*.00815*i; out[m++] = p; } hi = m; }
  memmove(out,out+lo,(hi-lo)*sizeof *out); *count = nfBridge(out,hi-lo); return 1; }

#ifdef __OBJC__
@interface Pad () - (void)finish; @end
// The one hook, called for every reading. Returns YES if the reading was dealt with here. Not in the menu bar app yet: there the resting finger also places the box.
static double nfPush;           // when the Pencil was last felt with no finger down, for the self-paced recording
static BOOL nfInk(Pad *p, double x, double y, double f, double t) {
  if (!p->touches && f>10) nfPush = t;
  static int on = -1; if (on<0) { on = (getenv("NOFINGER") ? atoi(getenv("NOFINGER")) : [NSUserDefaults.standardUserDefaults boolForKey:@"noFinger"]) && ![NSBundle.mainBundle.bundlePath hasSuffix:@".app"]; nfForget(); }
  if (!on) return NO;
  static NfP out[NFO]; static BOOL mine; int n, ok = nfRead(x,y,f,t,p->touches>0,MAX(.07,3.2*p->dt),out,&n);
  if (p->touches) { mine = NO; return NO; }
  if (!nf.n) { if (p->down && mine) [p finish]; mine = NO; return YES; }
  if (p->down && mine) { long s = p->pts.length/sizeof(Pt); Pt *q = p->pts.mutableBytes; while (s>0 && !q[s-1].start) s--; p->pts.length = MAX(0,s-1)*sizeof(Pt); p->down = NO; } // the whole stroke is worked out again with every reading
  mine = ok; if (!ok) return YES;
  double X = 0, Y = 0; for (int i=0;i<n;i++) { double u = out[i].x/143, v = out[i].y/85, P = out[i].f, a = i?1-pow(1-(.15+.5*MIN(1,P/100)),MAX(1,MIN(6,(out[i].t-out[i-1].t)*120))):1;
    X += a*(u-X); Y += a*(v-Y); Pt q = {X,Y,P,i==0,u,v,out[i].t}; [p->pts appendBytes:&q length:sizeof q]; }
  p->px = X; p->py = Y; p->pt = p->inkT = t; p->down = YES; if (!nf.more) p->lastT = nfFirm() ? t+NFJ-MAX(.07,3.2*p->dt) : t; return YES; }
#endif

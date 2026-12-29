// The ink's own smoothing. It looks for the most likely pen path through all readings of a stroke at once, so the line neither lags nor stays jagged:
// a Kalman filter forwards, then a smoother backwards (Bryson-Frazier form, no matrix is inverted). Unknown per reading: place, speed and acceleration
// both ways, and the resting finger's change of weight. That change moves a reading by change/push along the line to the finger, so it is told apart from the pen by direction.
// A lighter push makes a noisier reading, and a reading far off the path counts less (Student t). Only the ink uses this: the letter reader keeps the points it was trained on.
static double SK = 11, S0 = .02;        // noise of a reading: mm x push units, and never below this many mm
static double SN = 4;                   // tail: smaller trusts odd readings less
static double WQ = 200, W0 = 2, WT = .1; // finger tremor: how fast its weight changes (units^2/s), usual size at the start (units), seconds after which a change is forgotten
static double FREE[] = {1e5,3e6,1e8}; enum { NF = 3, NEAR = 12 }; // how freely the pen may change its acceleration (mm^2/s^5). Slow lines need little and small quick loops a lot, so the readings pick: the value that made them least surprising, over NEAR readings either way
enum { PASSES = 4, BLOCK = 120, EDGE = 40, ENDS = 240 }; // times over the readings; a long stroke is solved in blocks of this many, looking this far past each side; readings at each end that landing and lifting can touch
typedef struct { double s[7], P[7][7], T, G, h[2], K[2][7], e[2], S[2]; } Kal; // as expected before this reading: state, its covariance. Then the step, what is left of the finger change, and how x and y corrected it
static const int at[2] = {0,3};
// Z readings, X path so far (mm), A finger, R noise, lam trust, loose: one value per reading, or the same for all. cost: how surprising each reading was
static void forwards(const Pt *p, long n, const double *Z, const double *X, const double *A, const double *R, const double *lam, const double *loose, double same, Kal *k, double *cost) {
  double s[7] = {Z[0],0,0,Z[1]}, P[7][7] = {{0}}; for (int o=0;o<6;o+=3) { P[o][o] = 1e4; P[o+1][o+1] = 4e4; P[o+2][o+2] = 1.6e7; } P[6][6] = A?W0*W0:0;
  for (long i=0;i<n;i++) { Kal *z = k+i; double T = z->T = i?MAX(1e-3,MIN(.2,p[i].t-p[i-1].t)):0; z->G = 1;
    if (i) { double h = T*T/2, q = (loose?loose[i]:same)*T, Q[3][3] = {{q*T*T*T*T/20,q*T*T*T/8,q*T*T/6},{q*T*T*T/8,q*T*T/3,q*T/2},{q*T*T/6,q*T/2,q}}; z->G = exp(-T/WT);
      for (int o=0;o<6;o+=3) { for (int j=0;j<7;j++) { P[o][j] += T*P[o+1][j]+h*P[o+2][j]; P[o+1][j] += T*P[o+2][j]; } } for (int j=0;j<7;j++) P[6][j] *= z->G;
      for (int j=0;j<7;j++) { for (int o=0;o<6;o+=3) { P[j][o] += T*P[j][o+1]+h*P[j][o+2]; P[j][o+1] += T*P[j][o+2]; } P[j][6] *= z->G; }
      for (int o=0;o<6;o+=3) { for (int a=0;a<3;a++) for (int b=0;b<3;b++) P[o+a][o+b] += Q[a][b]; s[o] += T*s[o+1]+h*s[o+2]; s[o+1] += T*s[o+2]; } s[6] *= z->G; if (A) P[6][6] += WQ*T; }
    memcpy(z->s,s,sizeof s); memcpy(z->P,P,sizeof P); if (cost) cost[i] = 0;
    for (int c=0;c<2;c++) { int o = at[c]; double g = z->h[c] = A?(A[c]-X[2*i+c])/MAX(15,p[i].f):0, u[7]; for (int j=0;j<7;j++) u[j] = P[j][o]+g*P[j][6]; double S = z->S[c] = u[o]+g*u[6]+R[i]/lam[i], e = z->e[c] = Z[2*i+c]-s[o]-g*s[6]; if (cost) cost[i] += (log(S)+e*e/S)/2;
      for (int j=0;j<7;j++) { z->K[c][j] = u[j]/S; s[j] += z->K[c][j]*e; } for (int a=0;a<7;a++) for (int b=0;b<7;b++) P[a][b] -= z->K[c][a]*u[b]; } } }
static void smooth(Pt *p, long n, BOOL anchor, double ax, double ay) { double F[2] = {ax*MMX,ay*MMY}, *A = anchor?F:NULL;
  if (n<3) { for (long i=0;i<n;i++) { p[i].x = p[i].rx; p[i].y = p[i].ry; } return; }
  Kal *k = malloc(n*sizeof *k); double *Z = malloc((7+NF)*n*sizeof *Z), *X = Z+2*n, *lam = Z+4*n, *R = Z+5*n, *loose = Z+6*n, *C = Z+7*n;
  for (long i=0;i<n;i++) { double s = MAX(S0,SK/MAX(12,p[i].f)); R[i] = s*s; lam[i] = 1; X[2*i] = Z[2*i] = p[i].rx*MMX; X[2*i+1] = Z[2*i+1] = p[i].ry*MMY; loose[i] = 1e8; }
  for (int pass=0;pass<PASSES;pass++) {
    if (pass==1) { for (int f=0;f<NF;f++) { forwards(p,n,Z,X,A,R,lam,NULL,FREE[f],k,C+f*n); C[f*n] = C[f*n+1] = C[f*n+2] = 0; } // the first readings only find the start
      for (long i=0;i<n;i++) { double t[8], low = 1e9, w = 0, v = 0; for (int f=0;f<NF;f++) { t[f] = 0; for (long j=MAX(0,i-NEAR);j<=MIN(n-1,i+NEAR);j++) t[f] += C[f*n+j]; low = MIN(low,t[f]); } for (int f=0;f<NF;f++) { double g = exp(low-t[f]); w += g; v += g*log(FREE[f]); } loose[i] = exp(v/w); } }
    forwards(p,n,Z,X,A,R,lam,loose,0,k,NULL);
    double r[7] = {0}; // what the later readings say about this one
    for (long i=n-1;i>=0;i--) { Kal *z = k+i; if (i<n-1) { double T = k[i+1].T, h = T*T/2; for (int o=0;o<6;o+=3) { r[o+2] += T*r[o+1]+h*r[o]; r[o+1] += T*r[o]; } r[6] *= k[i+1].G; }
      for (int c=1;c>=0;c--) { double d = z->e[c]/z->S[c]; for (int j=0;j<7;j++) d += z->K[c][j]*r[j]; r[at[c]] -= d; r[6] -= z->h[c]*d; }
      double x[3], q = 0; for (int c=0;c<3;c++) { int o = c<2?at[c]:6; x[c] = z->s[o]; for (int j=0;j<7;j++) x[c] -= z->P[o][j]*r[j]; }
      for (int c=0;c<2;c++) { q += pow(Z[2*i+c]-x[c]-z->h[c]*x[2],2); X[2*i+c] = x[c]; } lam[i] = (SN+2)/(SN+q/R[i]); } }
  for (long i=0;i<n;i++) { p[i].x = X[2*i]/MMX; p[i].y = X[2*i+1]/MMY; } free(k); free(Z); }

// Which readings of a smoothed stroke are ink. Landing and lifting are weak, so the finger's change of weight can drag a false line there. So weak ends are cut off,
// and so is a line towards the finger or a slide that turns into the real stroke. A quick small tap is kept whole.
static double E0 = .5, E1 = .4, ENEAR = .15, TAP = 100; // share of the usual push where the start and the end count for sure; seconds from an end where a line towards the finger is suspect; push of a real tap
static double BEND = 1.4; // a lead-in is nearly straight: longer than this times its own span, it was real writing
static double way(Pt a, Pt b, double *x, double *y) { *x = (b.x-a.x)*MMX; *y = (b.y-a.y)*MMY; return hypot(*x,*y); }
static long giveBack(const Pt *p, long i, long other, double least, double angle, double faster) { double x,y,u,w; // from i back towards the start, for as long as it carries on the line: the same direction and no faster. A click may lie in between
  while (i>0) { long in = MIN(i+6,other); if (in==i || p[i-1].f<least) break; double L = way(p[i-1],p[i],&x,&y), V = way(p[i],p[in],&u,&w), dt = p[i].t-p[i-1].t, t = p[in].t-p[i].t; if (far(p[i-1],p[i]) || dt>.09 || L>faster*V*dt/MAX(1e-3,t)+.05 || (L>.05 && x*u+y*w<L*V*cos(angle*M_PI/180))) break; i--; } return i; }
static NSRange inkRange(const Pt *p, long n, BOOL anchor, double ax, double ay) { if (n<2) return NSMakeRange(0,0); double *v = malloc(n*sizeof *v); for (long i=0;i<n;i++) v[i] = p[i].f; qsort(v,n,sizeof *v,cmpD); double peak = v[(long)(.7*n)]; free(v);
  double a=9,b=-9,c=9,d=-9,m=0; for (long i=0;i<n;i++) { a = MIN(a,p[i].rx); b = MAX(b,p[i].rx); c = MIN(c,p[i].ry); d = MAX(d,p[i].ry); m = MAX(m,p[i].f); } if (p[n-1].t-p[0].t<.06 && m>=TAP && hypot((b-a)*MMX,(d-c)*MMY)<3) return NSMakeRange(0,n);
  long i = 0, j = n-1, k = (p[n-1].t-p[0].t)/(n-1)>.02?1:4; while (i<j && p[i].f<E0*peak) i++; while (j>i && p[j].f<E1*peak) j--;
  #define TOFINGER(f,t) (anchor && ({ double x = (p[t].rx-p[f].rx)*MMX, y = (p[t].ry-p[f].ry)*MMY, u = ax*MMX-p[f].rx*MMX, w = ay*MMY-p[f].ry*MMY, l = hypot(x,y); l>1 && x*u+y*w>.8*l*hypot(u,w); }))
  while (j-i>k && p[n-1].t-p[j].t<ENEAR && p[j].f<.95*peak && TOFINGER(j-k,j)) j--; while (j-i>k && p[i].t-p[0].t<ENEAR && p[i].f<.95*peak && TOFINGER(i+k,i)) i++;
  long e = i; while (e<j && p[e].f<.7*peak) e++; long g = e; double x,y,u,w,V; while (g<j && way(p[e],p[g],&x,&y)<6) g++; double U = way(p[i],p[e],&x,&y); V = way(p[e],p[g],&u,&w); if (U>3 && U<20 && V>3 && x*u+y*w<U*V*cos(M_PI/4)) i = e; // a light slide to the place, then a turn into the real stroke
  for (long q=MIN(i+6,j);q>i;q--) if (far(p[q-1],p[q])) { i = q; break; } for (long q=MAX(j-5,i+1);q<=j;q++) if (far(p[q-1],p[q])) { j = q-1; break; } // a jump just after landing or just before lifting is not writing
  double L = 0; for (long q=1;q<=i;q++) L += way(p[q-1],p[q],&x,&y); if (L>8.5 && L>BEND*way(p[0],p[i],&x,&y)) i = giveBack(p,i,j,.15*peak,60,1.5); // long and bent: that was writing
  return j-i<k ? NSMakeRange(0,0) : NSMakeRange(i,j-i+1); }

// A long stroke in blocks. Blocks that can no longer change are remembered, so a reading costs the same after ten seconds as after three.
static void smoothAll(Pt *p, long n, BOOL anchor, double ax, double ay) { static NSMutableData *old; static double from; static long kept; if (n<=2*ENDS) { smooth(p,n,anchor,ax,ay); return; }
  if (!old || from!=p[0].t || kept>n) { old = [NSMutableData data]; from = p[0].t; kept = 0; } const CGPoint *o = old.bytes; for (long i=0;i<kept;i++) { p[i].x = o[i].x; p[i].y = o[i].y; }
  for (long a=kept,b;a<n;a=b) { b = n-a<2*BLOCK?n:a+BLOCK; long s = MAX(0,a-EDGE), e = MIN(n,b+EDGE); NSMutableData *d = [NSMutableData dataWithBytes:p+s length:(e-s)*sizeof(Pt)]; Pt *q = d.mutableBytes; smooth(q,e-s,anchor,ax,ay);
    for (long i=a;i<b;i++) { p[i].x = q[i-s].x; p[i].y = q[i-s].y; if (e<=n-ENDS) { CGPoint c = {p[i].x,p[i].y}; [old appendBytes:&c length:sizeof c]; kept++; } } } }

// One stroke as ink, from the readings as they came. The live and the finished stroke both go through this, so lifting the Pencil changes nothing.
static NSData *inkStroke(const Pt *p, long n, BOOL anchor, double ax, double ay) { if (n<1) return [NSData data];
  NSMutableData *d = [NSMutableData dataWithBytes:p length:n*sizeof(Pt)]; Pt *q = d.mutableBytes; if (anchor && n<=2*ENDS) steady(q,n,ax,ay,0); else if (anchor) { steady(q,ENDS,ax,ay,1); steady(q+n-ENDS,ENDS,ax,ay,2); }
  smoothAll(q,n,anchor,ax,ay); if (q[n-1].t-q[0].t<.035) { double x = 0, y = 0, w = 0; for (long i=0;i<n;i++) { double f = q[i].f*q[i].f; x += f*q[i].x; y += f*q[i].y; w += f; } for (long i=0;i<n;i++) { q[i].x = x/w; q[i].y = y/w; } } // so short that it is a dot
  NSRange r = inkRange(q,n,anchor,ax,ay); if (r.length) q[r.location].start = YES; return [d subdataWithRange:NSMakeRange(r.location*sizeof(Pt),r.length*sizeof(Pt))]; }

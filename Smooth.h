// The ink's own smoothing. It looks for the most likely pen path through all readings of a stroke at once, so the line neither lags nor stays jagged:
// a Kalman filter forwards, then a smoother backwards (Bryson-Frazier form, no matrix is inverted). Unknown per reading: place, speed and acceleration
// both ways, and the resting finger's change of weight. That change moves a reading by change/push along the line to the finger, so it is told apart from the pen by direction.
// A lighter push makes a noisier reading, and a reading far off the path counts less (Student t). Only the ink uses this: the letter reader keeps the points it was trained on.
static double SK = 11, S0 = .02;        // noise of a reading: mm x push units, and never below this many mm
static double SQ = 1e7, SV = 3, SN = 4; // how freely the pen may change its acceleration at 100 mm/s (mm^2/s^5), the power of speed it falls with below that (slow lines are held steadier), tail: smaller trusts odd readings less
static double WQ = 200, W0 = 2, WT = .05; // finger tremor: how fast its weight changes (units^2/s), usual size at the start (units), seconds after which a change is forgotten
enum { PASSES = 4 };
typedef struct { double s[7], P[7][7], T, G, h[2], K[2][7], e[2], S[2]; } Kal; // as expected before this reading: state, its covariance. Then the step, what is left of the finger change, and how x and y corrected it
static void smooth(Pt *p, long n, BOOL anchor, double ax, double ay) { static const int at[2] = {0,3}; double A[2] = {ax*MMX,ay*MMY};
  if (n<3) { for (long i=0;i<n;i++) { p[i].x = p[i].rx; p[i].y = p[i].ry; } return; }
  Kal *k = malloc(n*sizeof *k); double *Z = malloc(7*n*sizeof *Z), *X = Z+2*n, *lam = Z+4*n, *R = Z+5*n, *v = Z+6*n;
  for (long i=0;i<n;i++) { double s = MAX(S0,SK/MAX(12,p[i].f)); R[i] = s*s; lam[i] = 1; X[2*i] = Z[2*i] = p[i].rx*MMX; X[2*i+1] = Z[2*i+1] = p[i].ry*MMY; }
  for (int pass=0;pass<PASSES;pass++) { double s[7] = {Z[0],0,0,Z[1]}, P[7][7] = {{0}}; for (int o=0;o<6;o+=3) { P[o][o] = 1e4; P[o+1][o+1] = 4e4; P[o+2][o+2] = 1.6e7; } P[6][6] = anchor?W0*W0:0;
    for (long i=0;i<n;i++) { long a = MAX(0,i-2), b = MIN(n-1,i+2); v[i] = hypot(X[2*b]-X[2*a],X[2*b+1]-X[2*a+1])/MAX(1e-3,p[b].t-p[a].t); }
    for (long i=0;i<n;i++) { Kal *z = k+i; double T = z->T = i?MAX(1e-3,MIN(.2,p[i].t-p[i-1].t)):0; z->G = 1;
      if (i) { double h = T*T/2, top = 0; for (long j=MAX(0,i-8);j<=MIN(n-1,i+8);j++) top = MAX(top,v[j]); // the fastest nearby: a corner is slow but not steady
        double q = SQ*MAX(1e-3,MIN(1,pow(top/100,SV)))*T, Q[3][3] = {{q*T*T*T*T/20,q*T*T*T/8,q*T*T/6},{q*T*T*T/8,q*T*T/3,q*T/2},{q*T*T/6,q*T/2,q}}; z->G = exp(-T/WT);
        for (int o=0;o<6;o+=3) { for (int j=0;j<7;j++) { P[o][j] += T*P[o+1][j]+h*P[o+2][j]; P[o+1][j] += T*P[o+2][j]; } } for (int j=0;j<7;j++) P[6][j] *= z->G;
        for (int j=0;j<7;j++) { for (int o=0;o<6;o+=3) { P[j][o] += T*P[j][o+1]+h*P[j][o+2]; P[j][o+1] += T*P[j][o+2]; } P[j][6] *= z->G; }
        for (int o=0;o<6;o+=3) { for (int a=0;a<3;a++) for (int b=0;b<3;b++) P[o+a][o+b] += Q[a][b]; s[o] += T*s[o+1]+h*s[o+2]; s[o+1] += T*s[o+2]; } s[6] *= z->G; if (anchor) P[6][6] += WQ*T; }
      memcpy(z->s,s,sizeof s); memcpy(z->P,P,sizeof P);
      for (int c=0;c<2;c++) { int o = at[c]; double g = z->h[c] = anchor?(A[c]-X[2*i+c])/MAX(15,p[i].f):0, u[7]; for (int j=0;j<7;j++) u[j] = P[j][o]+g*P[j][6]; double S = z->S[c] = u[o]+g*u[6]+R[i]/lam[i], e = z->e[c] = Z[2*i+c]-s[o]-g*s[6];
        for (int j=0;j<7;j++) { z->K[c][j] = u[j]/S; s[j] += z->K[c][j]*e; } for (int a=0;a<7;a++) for (int b=0;b<7;b++) P[a][b] -= z->K[c][a]*u[b]; } }
    double r[7] = {0}; // what the later readings say about this one
    for (long i=n-1;i>=0;i--) { Kal *z = k+i; if (i<n-1) { double T = k[i+1].T, h = T*T/2; for (int o=0;o<6;o+=3) { r[o+2] += T*r[o+1]+h*r[o]; r[o+1] += T*r[o]; } r[6] *= k[i+1].G; }
      for (int c=1;c>=0;c--) { double d = z->e[c]/z->S[c]; for (int j=0;j<7;j++) d += z->K[c][j]*r[j]; r[at[c]] -= d; r[6] -= z->h[c]*d; }
      double x[3], q = 0; for (int c=0;c<3;c++) { int o = c<2?at[c]:6; x[c] = z->s[o]; for (int j=0;j<7;j++) x[c] -= z->P[o][j]*r[j]; }
      for (int c=0;c<2;c++) { q += pow(Z[2*i+c]-x[c]-z->h[c]*x[2],2); X[2*i+c] = x[c]; } lam[i] = (SN+2)/(SN+q/R[i]); } }
  for (long i=0;i<n;i++) { p[i].x = X[2*i]/MMX; p[i].y = X[2*i+1]/MMY; } free(k); free(Z); }

// One stroke as ink, from the readings as they came.
static NSMutableData *inkStroke(const Pt *p, long n, BOOL anchor, double ax, double ay, BOOL live) {
  NSMutableData *d = [NSMutableData dataWithBytes:p length:n*sizeof(Pt)]; Pt *q = d.mutableBytes; if (anchor) steady(q,n,ax,ay,live);
  smooth(q,n,anchor,ax,ay); q[0].start = YES; return d; }
static double BEND = 1.4; // a lead-in is nearly straight. If the piece trimmed off the start is longer than this times its own span, it was real writing
static BOOL wasWriting(const Pt *p, long k) { double L = 0; for (long i=1;i<=k;i++) L += hypot((p[i].x-p[i-1].x)*MMX,(p[i].y-p[i-1].y)*MMY); return L>8.5 && L>BEND*hypot((p[k].x-p->x)*MMX,(p[k].y-p->y)*MMY); }

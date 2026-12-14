// Letter reader and word decoder. The same maths as train/sim.py feat() and train/model.py decode(); --read checks that they agree.
#define RN 14
#define RP 32                 // points along the pen's route
#define RD (5*RN*RN+3+5*RP)
typedef struct { NSPoint *p; int n; } Str;
static struct { int nets, d, h, k; float lm, junk, bonus, oov, oovc, gp; const float *prior, *w; NSData *keep; } M;
typedef struct { int kid[26]; float end, best; } Node; // end: log chance of the word that stops here (0 = none); best: of the likeliest word from here on
static Node *N; static int nN, capN;
static int node(void) { if (nN==capN) { capN = capN?capN*2:1<<17; N = realloc(N,capN*sizeof *N); } memset(N+nN,0,sizeof *N); N[nN].best = -99; return nN++; }
static void addWord(const char *w, float p) { int n = 0; for (const char *c=w;*c;c++) if (*c<'a'||*c>'z') return; if (!*w) return; for (;;w++) { N[n].best = MAX(N[n].best,p); if (!*w) break; int k = N[n].kid[*w-'a']; if (!k) { k = node(); N[n].kid[*w-'a'] = k; } n = k; } N[n].end = N[n].end?MAX(N[n].end,p):p; }
static BOOL readerLoad(NSString *dir) { M.keep = [NSData dataWithContentsOfFile:[dir stringByAppendingPathComponent:@"model.bin"]]; const char *b = M.keep.bytes; if (M.keep.length<44+26*16 || memcmp(b,"PPR1",4)) return NO;
  memcpy(&M.nets,b+4,16); memcpy(&M.lm,b+20,24); M.prior = (const float*)(b+44); M.w = M.prior+104; if (M.d!=RD || M.keep.length!=44+416+4l*M.nets*(M.d*M.h+M.h+M.h*M.k+M.k)) return NO;
  nN = 0; node(); FILE *f = fopen([dir stringByAppendingPathComponent:@"words.txt"].UTF8String,"r"); if (!f) return NO; char w[64]; float p; while (fscanf(f,"%63s %f",w,&p)==2) addWord(w,p); fclose(f);
  f = fopen([dir stringByAppendingPathComponent:@"my-words.txt"].UTF8String,"r"); if (f) { while (fscanf(f,"%63s",w)==1) addWord(w,-11); fclose(f); } return YES; }
static void features(const Str *s, int n, float *out) { double lo[2]={1e9,1e9}, hi[2]={-1e9,-1e9}; for (int a=0;a<n;a++) for (int i=0;i<s[a].n;i++) { lo[0]=MIN(lo[0],s[a].p[i].x); hi[0]=MAX(hi[0],s[a].p[i].x); lo[1]=MIN(lo[1],s[a].p[i].y); hi[1]=MAX(hi[1],s[a].p[i].y); }
  double z = MAX(MAX(hi[0]-lo[0],hi[1]-lo[1]),1e-3), m[5][RN][RN]; memset(m,0,sizeof m);
  for (int a=0;a<n;a++) { int c = s[a].n; const NSPoint *p = s[a].p; double *d = malloc(c*sizeof *d); d[0] = 0; for (int i=1;i<c;i++) d[i] = d[i-1]+hypot(p[i].x-p[i-1].x,p[i].y-p[i-1].y);
    double T = d[c-1]; int k = MAX(3,(int)(T/z*40)), j = 0; NSPoint *q = malloc(k*sizeof *q);
    for (int i=0;i<k;i++) { double u = i==k-1?T:T*i/(k-1); while (j<c-1 && d[j+1]<=u) j++; NSPoint e = p[j]; if (T<1e-9) e = p[0]; else if (j<c-1) { double v = (u-d[j])/(d[j+1]-d[j]); e.x += (p[j+1].x-p[j].x)*v; e.y += (p[j+1].y-p[j].y)*v; }
      q[i].x = (e.x-(lo[0]+hi[0])/2)/z*(RN-3)+(RN-1)/2.; q[i].y = (e.y-(lo[1]+hi[1])/2)/z*(RN-3)+(RN-1)/2.; }
    for (int i=0;i<k;i++) { int l = MAX(i-1,0), r = MIN(i+1,k-1); double t = atan2((q[r].y-q[l].y)/(r-l),(q[r].x-q[l].x)/(r-l)); int X = floor(q[i].x), Y = floor(q[i].y); double fx = q[i].x-X, fy = q[i].y-Y;
      for (int h=0;h<5;h++) { double co = cos(t-h*M_PI/4), g = h==4?.5:MAX(0,co*co-.5)*2; for (int u=0;u<2;u++) for (int v=0;v<2;v++) m[h][MAX(0,MIN(RN-1,Y+v))][MAX(0,MIN(RN-1,X+u))] += g*(u?fx:1-fx)*(v?fy:1-fy); } }
    free(d); free(q); }
  for (int i=0;i<5*RN*RN;i++) out[i] = sqrt(((double*)m)[i]); out += 5*RN*RN; *out++ = (hi[0]-lo[0])/z*2; *out++ = (hi[1]-lo[1])/z*2; *out++ = n*.3;
  // the route: points evenly spaced along everything the pen did, lifts included. Place, heading, and whether the pen was in the air
  int N = 0; for (int a=0;a<n;a++) N += s[a].n; double *d = malloc(N*sizeof *d); NSPoint *q = malloc(N*sizeof *q); char *air = calloc(N,1); int k = 0;
  for (int a=0;a<n;a++) for (int i=0;i<s[a].n;i++,k++) { q[k] = NSMakePoint((s[a].p[i].x-(lo[0]+hi[0])/2)/z*2,(s[a].p[i].y-(lo[1]+hi[1])/2)/z*2); d[k] = k?d[k-1]+hypot(q[k].x-q[k-1].x,q[k].y-q[k-1].y):0; air[k] = a && !i; }
  for (int i=0;i<N;i++) d[i] += i*1e-9; double X[RP], Y[RP];
  for (int i=0,j=0;i<RP;i++) { double u = i==RP-1?d[N-1]:d[N-1]*i/(RP-1); while (j<N-1 && d[j]<u) j++; int b = MAX(1,j); double v = N>1?(u-d[b-1])/(d[b]-d[b-1]):0; if (N<2) b = 0; NSPoint e = q[MAX(0,b-1)]; X[i] = e.x+(q[b].x-e.x)*v; Y[i] = e.y+(q[b].y-e.y)*v; out[4*RP+i] = air[b]*.5; }
  for (int i=0;i<RP;i++) { int l = MAX(i-1,0), r = MIN(i+1,RP-1); double dx = (X[r]-X[l])/(r-l), dy = (Y[r]-Y[l])/(r-l), h = hypot(dx,dy)+1e-6; out[i] = X[i]*.5; out[RP+i] = Y[i]*.5; out[2*RP+i] = dx/h*.5; out[3*RP+i] = dy/h*.5; }
  free(d); free(q); free(air); }
static void letterScores(const Str *s, int n, double *out) { float x[RD]; features(s,n,x); const float *w = M.w; int H = M.h, K = M.k; float h[H];  // adds each network's log chances to out
  for (int a=0;a<M.nets;a++) { const float *b = w+RD*H, *v = b+H, *c = v+H*K; memcpy(h,b,H*sizeof *h); for (int i=0;i<RD;i++) if (x[i]) for (int j=0;j<H;j++) h[j] += x[i]*w[i*H+j];
    double o[K], top = -1e9, sum = 0; for (int k=0;k<K;k++) o[k] = c[k]; for (int j=0;j<H;j++) if (h[j]>0) for (int k=0;k<K;k++) o[k] += h[j]*v[j*K+k];
    for (int k=0;k<K;k++) top = MAX(top,o[k]); for (int k=0;k<K;k++) sum += exp(o[k]-top); for (int k=0;k<K;k++) out[k] += o[k]-top-log(sum); w = c+K; } }
typedef struct { double s; int node, n, g; char w[24]; } Hyp; // g: strokes in the last letter, with stray marks after it
static int lastG;
static int cmpH(const void *a, const void *b) { double d = ((const Hyp*)b)->s-((const Hyp*)a)->s; return d<0?-1:d>0; }
#define MAXS 60
#define MAXG 3
#define BEAM 300
// Best readings of the strokes, best first. partial: the word is still being written, so unfinished words count too.
static NSArray *decode(const Str *t, const Str *r, int n, BOOL partial, double (*scores)[MAXG+1][26]) { if (n<1 || n>MAXS || !M.nets) return @[];
  static double G[MAXS][MAXG+1][26]; for (int i=0;i<n;i++) for (int g=1;g<=MAXG && i+g<=n;g++) { double o[64] = {0}; letterScores(t+i,g,o); letterScores(r+i,g,o); for (int k=0;k<26;k++) G[i][g][k] = o[k]/(2*M.nets)+M.gp*M.prior[k*4+g]; }
  if (scores) memcpy(scores,G,sizeof(double)*n*(MAXG+1)*26);
  NSMutableData *B[MAXS+1]; for (int i=0;i<=n;i++) B[i] = [NSMutableData data]; Hyp z = {0}; [B[0] appendBytes:&z length:sizeof z];
  for (int i=0;i<n;i++) { Hyp *h = B[i].mutableBytes; int c = B[i].length/sizeof *h; qsort(h,c,sizeof *h,cmpH); c = MIN(c,BEAM);
    for (int a=0;a<c;a++) { Hyp q = h[a]; q.s += M.junk; q.g++; [B[i+1] appendBytes:&q length:sizeof q]; if (h[a].n>=22) continue;
      for (int g=1;g<=MAXG && i+g<=n;g++) for (int k=0;k<26;k++) { int kid = N[h[a].node].kid[k]; if (!kid) continue; q = h[a]; q.s += MAX(G[i][g][k],-14)+M.bonus; q.node = kid; q.g = g; q.w[q.n++] = 'a'+k; [B[i+g] appendBytes:&q length:sizeof q]; } } }
  NSMutableDictionary *R = [NSMutableDictionary dictionary]; void (^put)(const Hyp*,double) = ^(const Hyp *h, double s) { NSString *w = @(h->w); if (w.length && (!R[w] || [R[w] doubleValue]<s)) R[w] = @(s); };
  Hyp *h = B[n].mutableBytes; int c = B[n].length/sizeof *h; for (int a=0;a<c;a++) { float p = partial?N[h[a].node].best:N[h[a].node].end; if (h[a].n && p) put(h+a,h[a].s+M.lm*p); }
  static Hyp F[MAXS+1]; F[0] = z; for (int i=1;i<=n;i++) { F[i] = F[i-1]; F[i].s += M.junk; F[i].g++; for (int g=1;g<=MAXG && g<=i;g++) { int k = 0; for (int q=1;q<26;q++) if (G[i-g][g][q]>G[i-g][g][k]) k = q; Hyp q = F[i-g]; if (q.n>=22) continue; q.s += MAX(G[i-g][g][k],-14)+M.bonus+M.lm*M.oovc; q.g = g; q.w[q.n++] = 'a'+k; if (q.s>F[i].s) F[i] = q; } }
  double top = -1e9; lastG = 1; for (int a=0;a<c;a++) { float p = partial?N[h[a].node].best:N[h[a].node].end; if (h[a].n && p && h[a].s+M.lm*p>top) { top = h[a].s+M.lm*p; lastG = h[a].g; } } if (F[n].n && F[n].s+M.lm*M.oov>top) lastG = F[n].g;
  if (F[n].n) put(F+n,F[n].s+M.lm*M.oov);
  NSArray *w = [R keysSortedByValueUsingComparator:^NSComparisonResult(NSNumber *a, NSNumber *b) { return [b compare:a]; }]; return w.count>5?[w subarrayWithRange:NSMakeRange(0,5)]:w; }
static int split(NSData *d, Str *out) { // points -> strokes in millimetres; release out[0].p when done
  const Pt *p = d.bytes; int n = d.length/sizeof(Pt), c = 0; NSPoint *q = malloc(MAX(1,n)*sizeof *q); out[0] = (Str){q,0}; for (int i=0;i<n;i++) { if (p[i].start || !i) { if (c==MAXS) break; out[c++] = (Str){q+i,0}; } q[i] = NSMakePoint(p[i].x*MMX,p[i].y*MMY); out[c-1].n++; } return c; }
static NSArray *readWord(NSData *trimmed, NSData *full, BOOL partial, double (*scores)[MAXG+1][26]) { static Str a[MAXS], b[MAXS]; int n = split(trimmed,a), m = split(full,b), k = 0; NSPoint *fa = a[0].p, *fb = b[0].p;
  for (int i=0;i<n && n==m;i++) if (a[i].n>2) { a[k] = a[i]; b[k++] = b[i]; } NSArray *r = decode(a,b,k,partial,scores); free(fa); free(fb); return r; }

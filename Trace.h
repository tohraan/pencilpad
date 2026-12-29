// Trace test: what to write, and how far the ink landed from it. Included by PencilPad.m.
typedef struct { const char *name, *text; double x, y; const char *path, *word; } Task; // a press at x,y (no path or word), a path in pad units, or a word
static Task tasks[] = {
  {"centre","Eyes on the TRACKPAD, not the screen. Press its exact CENTRE, hold 1 second, lift",.5,.5},
  {"top left","Eyes on the trackpad. Press the TOP LEFT corner, hold 1 second, lift",.02,.97},
  {"top middle","Eyes on the trackpad. Press the MIDDLE of the TOP edge, hold 1 second, lift",.5,.97},
  {"top right","Eyes on the trackpad. Press the TOP RIGHT corner, hold 1 second, lift",.98,.97},
  {"left middle","Eyes on the trackpad. Press the MIDDLE of the LEFT edge, hold 1 second, lift",.02,.5},
  {"right middle","Eyes on the trackpad. Press the MIDDLE of the RIGHT edge, hold 1 second, lift",.98,.5},
  {"bottom middle","Eyes on the trackpad. Press the MIDDLE of the BOTTOM edge, hold 1 second, lift",.5,.03},
  {"line across","Trace the line left to right, then lift your resting finger",0,0,"M .15 .6 L .85 .6"},
  {"line down","Trace the line top to bottom, then lift your resting finger",0,0,"M .5 .9 L .5 .2"},
  {"circle","Trace the circle in one go, then lift your resting finger",0,0,"A .5 .57 .18 .303 90 450"},
  {"square","Trace the square in one go, then lift your resting finger",0,0,"M .33 .86 L .67 .86 L .67 .29 L .33 .29 L .33 .86"},
  {"zigzag","Trace the zigzag in one go, then lift your resting finger",0,0,"M .15 .8 L .29 .45 L .43 .8 L .57 .45 L .71 .8 L .85 .45"},
  {"live","Trace \"live\" letter by letter, then lift your resting finger",0,0,0,"live"},
  {"in","Trace \"in\" letter by letter, then lift your resting finger",0,0,0,"in"},
  {"Dubai","Trace \"Dubai\" letter by letter, then lift your resting finger",0,0,0,"Dubai"},
  {"Tohraan","Trace \"Tohraan\" letter by letter, then lift your resting finger",0,0,0,"Tohraan"} };
static const int nTasks = sizeof tasks/sizeof *tasks;
#define FIRST 7 // the live test skips the seven presses: they were miscounted and the pointer makes them unnecessary
static BOOL isPress(int i) { return !tasks[i].path && !tasks[i].word; }
// Trackpad size in mm. The app asks the trackpad (in hundredths of a mm); a size that makes no sense is ignored, and within 1 mm of the usual one the usual one stays, so
// old recordings and a trained reader fit exactly. A recording made on another size says so in a line of its own, which row() picks up on reading.
static double MMX = 143, MMY = 85;
static BOOL setSize(double w, double h) { if (!(w>=80 && w<=220 && h>=50 && h<=150 && w/h>1.2 && w/h<2.2)) return NO; if (fabs(w-143)<1 && fabs(h-85)<1) { w = 143; h = 85; } MMX = w; MMY = h; return YES; }
static char *row(char *l, int n, FILE *f) { char *r = fgets(l,n,f); double t,w,h; if (r && sscanf(r,"%lf,P,pad_%lf_%lf",&t,&w,&h)==3) setSize(w,h); return r; }

typedef struct { char c; double w; const char *path; } Glyph; // baseline 0, small letters 1 high
static Glyph glyphs[] = { {'l',.3,"M .15 1.8 L .15 0"}, {'i',.3,"M .15 1 L .15 0 M .15 1.4 L .16 1.43"}, {'v',.8,"M 0 1 L .4 0 L .8 1"}, {'e',1,"M .05 .5 L .95 .5 a .5 .5 .45 .5 0 320"},
  {'n',.8,"M .05 1 L .05 0 M .05 .6 a .4 .6 .35 .4 180 0 L .75 0"}, {'D',1.2,"M .05 1.7 L .05 0 M .05 1.7 a .05 .85 1.05 .85 90 -90"}, {'u',.8,"M .05 1 L .05 .4 a .4 .4 .35 .4 180 360 L .75 1 L .75 0"},
  {'b',.9,"M .05 1.8 L .05 0 M .05 .5 a .45 .5 .4 .5 180 -180"}, {'a',.9,"A .45 .5 .4 .5 0 360 M .85 1 L .85 0"}, {'T',1.2,"M 0 1.7 L 1.2 1.7 M .6 1.7 L .6 0"}, {'o',1,"A .5 .5 .45 .5 90 450"},
  {'h',.8,"M .05 1.8 L .05 0 M .05 .6 a .4 .6 .35 .4 180 0 L .75 0"}, {'r',.6,"M .05 1 L .05 0 M .05 .6 a .35 .6 .3 .4 180 60"} };
// M move, L line, A arc as a new stroke, a arc joined on: centre, radii, from and to in degrees
static void addPath(NSMutableData *d, const char *s, double ox, double oy, double kx, double ky) { char c; int n; double v[6];
  #define PUT(X,Y,S) { Pt q = {ox+(X)*kx,oy+(Y)*ky,60,S,ox+(X)*kx,oy+(Y)*ky,0}; [d appendBytes:&q length:sizeof q]; }
  while (sscanf(s," %c%n",&c,&n)==1) { s += n; int k = (c=='A'||c=='a')?6:2; for (int i=0;i<k;i++) { sscanf(s,"%lf%n",v+i,&n); s += n; }
    if (k==2) PUT(v[0],v[1],c=='M') else for (int i=0;i<=32;i++) { double a = (v[4]+(v[5]-v[4])*i/32)*M_PI/180; PUT(v[0]+v[2]*cos(a),v[1]+v[3]*sin(a),c=='A'&&!i) } } }
static NSData *guide(int i) { NSMutableData *d = [NSMutableData data]; Task *t = tasks+i; if (t->path) { addPath(d,t->path,0,0,1,1); return d; } if (!t->word) return d;
  double w = -.25; for (const char *c=t->word;*c;c++) for (int g=0;g<sizeof glyphs/sizeof *glyphs;g++) if (glyphs[g].c==*c) w += glyphs[g].w+.25;
  double u = MIN(115/w,24), x = (MMX-w*u)/2; // mm
  for (const char *c=t->word;*c;c++) for (int g=0;g<sizeof glyphs/sizeof *glyphs;g++) if (glyphs[g].c==*c) { addPath(d,glyphs[g].path,x/MMX,.4,u/MMX,u/MMY); x += (glyphs[g].w+.25)*u; }
  return d; }

static NSData *dense(NSData *in) { // a point every half millimetre, in mm
  NSMutableData *o = [NSMutableData data]; const Pt *p = in.bytes; long n = in.length/sizeof(Pt);
  for (long i=0;i<n;i++) { int k = (!i||p[i].start)?1:1+hypot((p[i].x-p[i-1].x)*MMX,(p[i].y-p[i-1].y)*MMY)/.5;
    for (int q=1;q<=k;q++) { double u = (double)q/k; NSPoint a = {(k==1?p[i].x:p[i-1].x+(p[i].x-p[i-1].x)*u)*MMX,(k==1?p[i].y:p[i-1].y+(p[i].y-p[i-1].y)*u)*MMY}; [o appendBytes:&a length:sizeof a]; } } return o; }
static double nearest(NSPoint a, const NSPoint *b, long n, NSPoint *hit) { double m = 1e9; for (long i=0;i<n;i++) { double d = hypot(a.x-b[i].x,a.y-b[i].y); if (d<m) { m = d; if (hit) *hit = b[i]; } } return m; }
static void score(int i, NSData *ink) { // prints one row of the report
  if (getenv("DUMP") && !isPress(i)) { NSData *e = dense(guide(i)); const Pt *p = ink.bytes; long n = ink.length/sizeof(Pt); int st = 0; const NSPoint *G = e.bytes; for (long k=0;k<e.length/sizeof(NSPoint);k++) fprintf(stderr,"G,%s,%.2f,%.2f\n",tasks[i].name,G[k].x,G[k].y);
    for (long k=0;k<n;k++) { st += p[k].start; NSPoint a = {p[k].x*MMX,p[k].y*MMY};
    fprintf(stderr,"%s,%d,%.4f,%.1f,%.4f,%.4f,%.2f\n",tasks[i].name,st,p[k].t,p[k].f,p[k].x,p[k].y,nearest(a,e.bytes,e.length/sizeof(NSPoint),0)); } }
  if (isPress(i)) { const Pt *p = ink.bytes; long n = ink.length/sizeof(Pt); if (!n) { printf("%-14s NO INK\n",tasks[i].name); return; }
    double X[n], Y[n]; for (long k=0;k<n;k++) { X[k] = p[k].rx; Y[k] = p[k].ry; } qsort(X,n,sizeof *X,cmpD); qsort(Y,n,sizeof *Y,cmpD);
    double dx = (X[n/2]-tasks[i].x)*MMX, dy = (Y[n/2]-tasks[i].y)*MMY; printf("%-14s off by %5.1f mm  (right %+.1f, up %+.1f)  spread %.1f x %.1f mm\n",tasks[i].name,hypot(dx,dy),dx,dy,(X[9*n/10]-X[n/10])*MMX,(Y[9*n/10]-Y[n/10])*MMY); return; }
  NSData *e = dense(guide(i)), *k = dense(ink); const NSPoint *E = e.bytes; long ne = e.length/sizeof(NSPoint), nk = k.length/sizeof(NSPoint); if (!nk) { printf("%-14s NO INK\n",tasks[i].name); return; }
  NSPoint *K = malloc(k.length), h; memcpy(K,k.bytes,k.length); double before = 0, after = 0, sx = 0, sy = 0; int miss = 0; for (long q=0;q<nk;q++) before += nearest(K[q],E,ne,0)/nk;
  for (long q=0;q<ne;q++) miss += nearest(E[q],K,nk,0)>4;
  for (int r=0;r<30;r++) { double dx=0,dy=0; for (long q=0;q<nk;q++) { nearest(K[q],E,ne,&h); dx += (h.x-K[q].x)/nk; dy += (h.y-K[q].y)/nk; } sx += dx; sy += dy; for (long q=0;q<nk;q++) { K[q].x += dx; K[q].y += dy; } }
  for (long q=0;q<nk;q++) after += nearest(K[q],E,ne,0)/nk; free(K);
  printf("%-14s ink off by %4.1f mm (%.1f after sliding right %+.1f, up %+.1f)   missing %d%%\n",tasks[i].name,before,after,sx,sy,(int)(100*miss/ne)); }

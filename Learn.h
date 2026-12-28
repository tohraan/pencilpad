// Practice sessions: shows one letter or word at a time and records what the trackpad saw. Included by PencilPad.m.
// Session 3 is the locked exam: nothing may train on it, tune on it or look at it before release.
#define SESSIONS 3
#define PER 3                                  // times each letter is asked for in a session
#define NW 10
static BOOL wordsOnly; // --words: a separate session of whole words, for training and scoring word reading
static const char *wordList[] = {"write","dubai","tohraan","about","would","there","their","which","people","into","year","your","know","take","could","them","other","than","then","look","only","come","over","think","also","after","use","two","how","our","work","first","well","way","even","new","want","because","any","these","give","day","most","project","zero","next","fix","queue","jazz","box","video","school","meeting","tomorrow","please","thanks","number","design","simple","working"};
#define NL (wordsOnly?0:26*PER)                // single letters in this session
#define ITEMS (wordsOnly?(int)(sizeof wordList/sizeof *wordList):26*PER+NW)
static const char *hints[26] = {"apple","ball","cat","dog","egg","fish","goat","hat","ink","jam","king","lamp","moon","nose","orange","pen","queen","rain","sun","tree","up","van","water","x-ray","yes","zoo"};
static const char *sets[SESSIONS][NW] = { {"hello","the","and","you","good","have","work","time","dubai","make"}, {"what","with","from","yes","just","back","quick","very","tohraan","jump"}, {"this","that","they","can","write","some","pencil","love","box","great"} };
static int ls = -1, li; // session (0-based, -1 = not practising) and item
static double landT;    // last moment the resting finger was off the trackpad
static NSString *item(int s, int i) { if (wordsOnly) return @(wordList[i]); if (i>=26*PER) return @(sets[s][i-26*PER]);
  static int order[SESSIONS][26*PER], made[SESSIONS]; if (!made[s]) { made[s] = 1; unsigned r = 7919u*(s+1);   // same shuffled order on every launch, each letter once per round
    for (int b=0;b<PER;b++) { int *o = order[s]+26*b; for (int k=0;k<26;k++) o[k] = k; for (int k=25;k>0;k--) { r = r*1103515245u+12345u; int j = (r>>16)%(k+1), t = o[k]; o[k] = o[j]; o[j] = t; } } }
  return [NSString stringWithFormat:@"%c",'a'+order[s][i]]; }
static NSString *sessionPath(NSString *dir, int s) { return [dir stringByAppendingFormat:s==SESSIONS-1?@"/locked/session-%d.csv":@"/session-%d.csv",s+1]; }
static int doneIn(NSString *path) { // first item still to do in a recording
  NSString *t = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nil]; int n = 0, i = 0;
  for (NSString *l in [t componentsSeparatedByString:@"\n"]) { double w; if (sscanf(l.UTF8String,"%lf,P,learn_%d",&w,&i)==2) n = i; else if ([l containsString:@"learn_ok"]) n = i+1; } return n; }
static double inkLength(NSData *d) { const Pt *p = d.bytes; double L = 0; for (long i=1;i<(long)(d.length/sizeof(Pt));i++) if (!p[i].start) L += hypot((p[i].x-p[i-1].x)*MMX,(p[i].y-p[i-1].y)*MMY); return L; }
static void drawInk(NSData*, CGFloat, CGFloat, CGFloat, CGFloat, CGFloat);

@interface Pad (Learn) - (void)learnTo:(int)i; - (void)learnAt:(double)t; - (void)learnKey:(unichar)c; - (void)drawLearn; - (void)finish; - (void)clear; - (void)mark:(const char*)s; - (void)text:(NSString*)s at:(CGFloat)y size:(CGFloat)z; @end
@implementation Pad (Learn)
- (double)wait { return li>=NL || !anchor ? 2.5 : 1; }
- (double)since { return MAX(MAX(inkT,pt),anchor?landT:0); }   // the pause restarts when the resting finger comes back, so lifting it mid-letter costs nothing
- (void)learnTo:(int)i { li = MAX(0,i); [self clear]; inkT = 0; [self mark:li<ITEMS?[NSString stringWithFormat:@"learn_%d_%@",li,item(ls,li)].UTF8String:"learn_end"]; }
// An item ends after a pause in writing. Lifting the resting finger never ends it.
- (void)learnAt:(double)t { [self settle:t]; if (!anchor) landT = t; if (li>=ITEMS || down || !pts.length || t-[self since]<[self wait]) return;
  if (inkLength(pts)<6) { [self clear]; [self mark:"learn_stray"]; return; }                                  // a touch by accident, not a letter
  [self mark:"learn_ok"]; [self learnTo:li+1]; }
- (void)learnKey:(unichar)c { if (c=='q') { [NSApp terminate:nil]; return; }
  if (c==127) { if (pts.length || li==0) { [self clear]; [self mark:"learn_redo"]; } else [self learnTo:li-1]; }   // nothing drawn yet: go back one
  else if (c==13 && pts.length) { [self finish]; if (pts.length) { [self mark:"learn_ok"]; [self learnTo:li+1]; } } }
- (void)drawLearn { CGFloat W = self.bounds.size.width, H = self.bounds.size.height; [NSColor.whiteColor setFill]; NSRectFill(self.bounds); NSColor *blue = [NSColor colorWithRed:.1 green:.45 blue:1 alpha:1];
  [[NSColor colorWithWhite:.92 alpha:1] setFill]; NSRectFill(NSMakeRect(0,H-6,W,6)); [blue setFill]; NSRectFill(NSMakeRect(0,H-6,W*li/ITEMS,6));
  if (li>=ITEMS) { [self text:[NSString stringWithFormat:@"%@ finished and saved",wordsOnly?@"Word practice":[NSString stringWithFormat:@"Session %d",ls+1]] at:H/2 size:34]; [self text:@"Press Q to quit" at:H/2-40 size:18]; return; }
  NSString *s = item(ls,li); BOOL word = s.length>1; [self text:word?@"Write this word, one letter at a time":@"Write this letter" at:H-70 size:24];
  void (^put)(NSString*,CGFloat,CGFloat,CGFloat,NSColor*) = ^(NSString *q, CGFloat x, CGFloat y, CGFloat z, NSColor *c) { NSDictionary *a = @{NSFontAttributeName:[NSFont systemFontOfSize:z weight:NSFontWeightMedium],NSForegroundColorAttributeName:c}; NSSize m = [q sizeWithAttributes:a]; [q drawAtPoint:NSMakePoint(x-m.width/2,y-m.height/2) withAttributes:a]; };
  put(s,W*.27,H*.56,word?90:230,NSColor.blackColor); if (!word) put([NSString stringWithFormat:@"small %@, as in %s",s,hints[[s characterAtIndex:0]-'a']],W*.27,H*.3,20,NSColor.grayColor);
  // what has been captured, always centred, so there is nothing to aim at
  NSRect b = NSMakeRect(W*.53,H*.27,W*.42,W*.42*MMY/MMX*1.35); [[NSColor colorWithWhite:.97 alpha:1] setFill]; [[NSBezierPath bezierPathWithRoundedRect:b xRadius:14 yRadius:14] fill];
  const Pt *p = pts.bytes; long n = pts.length/sizeof(Pt); if (n) { double x0=9,x1=-9,y0=9,y1=-9; for (long i=0;i<n;i++) { x0=MIN(x0,p[i].x); x1=MAX(x1,p[i].x); y0=MIN(y0,p[i].y); y1=MAX(y1,p[i].y); }
    double k = MIN(3.2,MIN((b.size.width-40)/MAX(1,(x1-x0)*MMX),(b.size.height-40)/MAX(1,(y1-y0)*MMY)));
    drawInk(pts,NSMidX(b)-(x0+x1)/2*MMX*k,NSMidY(b)-(y0+y1)/2*MMY*k,MMX*k,MMY*k,.6);
    if (!down) { double u = MIN(1,(clk-[self since])/[self wait]); [blue setFill]; NSRectFill(NSMakeRect(b.origin.x+14,b.origin.y+8,(b.size.width-28)*MAX(0,u),4)); } }
  NSString *m = hand ? @"PAUSED: your writing hand is touching the trackpad" : !anchor ? @"Rest one finger of your other hand in a bottom corner, and press it firmly" : b0<FIRM ? @"Press your resting finger firmer" : clk-stillT>2.5 ? @"Roll your resting finger a tiny bit" : @"Good. Write big, anywhere on the trackpad";
  BOOL ok = anchor && !hand && b0>=FIRM; put(m,W/2,H*.16,20,ok?[NSColor colorWithRed:.1 green:.5 blue:.25 alpha:1]:[NSColor colorWithRed:.8 green:.35 blue:0 alpha:1]);
  CGFloat v = anchor?MIN(1,b0/220):0; [[NSColor colorWithWhite:.9 alpha:1] setFill]; NSRectFill(NSMakeRect(W/2-150,H*.11,300,10)); [(ok?[NSColor colorWithRed:.15 green:.65 blue:.3 alpha:1]:[NSColor colorWithRed:.95 green:.55 blue:.1 alpha:1]) setFill]; NSRectFill(NSMakeRect(W/2-150,H*.11,300*v,10)); [NSColor.blackColor setFill]; NSRectFill(NSMakeRect(W/2-150+300*FIRM/220.,H*.11-4,2,18));
  put([NSString stringWithFormat:@"%@     %d of %d     Pause to go on     Delete: redo, or go back one     Q: quit and continue later",wordsOnly?@"Word practice":[NSString stringWithFormat:@"Session %d of %d",ls+1,SESSIONS],li+1,ITEMS],W/2,24,13,NSColor.grayColor); }
@end

static BOOL reading; static void readItem(Pad *pad, NSMutableString *o, int i, const char *w);
// recording.csv -> one line per cleaned point: item,text,stroke,t,x_mm,y_mm,push. Only the accepted try of each item.
static int strokes(Pad *pad, const char *path) { if (strstr(path,"locked") && !getenv("RELEASE_EXAM")) { fputs("this session is the locked exam\n",stderr); return 1; }
  FILE *f = fopen(path,"r"); if (!f) return 1; char l[256], w[32] = ""; double t,a,b,c,d; int i = -1; NSMutableDictionary *out = [NSMutableDictionary dictionary];
  while (fgets(l,sizeof l,f)) { int k; char q[32]; if (sscanf(l,"%lf,P,learn_%d_%31[a-z]",&t,&k,q)==3) { i = k; strcpy(w,q); [pad clear]; } else if (strstr(l,"learn_redo")||strstr(l,"learn_stray")) [pad clear];
    else if (strstr(l,"learn_ok") && i>=0) { [pad finish]; NSMutableString *o = [NSMutableString string]; const Pt *p = pad->pts.bytes; int st = 0; for (long z=0;z<(long)(pad->pts.length/sizeof(Pt));z++) { st += p[z].start; [o appendFormat:@"%d,%s,%d,%.4f,%.6f,%.6f,%.2f\n",i,w,st,p[z].t,p[z].x*MMX,p[z].y*MMY,p[z].f]; } if (reading) { [o setString:@""]; readItem(pad,o,i,w); } out[@(i)] = o; i = -1; }
    else if (sscanf(l,"%lf,T,%lf,%lf,%lf,%lf",&t,&a,&b,&c,&d)==5) [pad touchN:a x:b y:c size:d t:t]; else if (sscanf(l,"%lf,F,%lf,%lf,%lf",&t,&a,&b,&c)==4) [pad forceX:a y:b f:c t:t]; }
  fclose(f); for (NSNumber *k in [out.allKeys sortedArrayUsingSelector:@selector(compare:)]) fputs([out[k] UTF8String],stdout); return 0; }

// Session 1's raw readings are gone; only its untrimmed strokes are left. Undo their smoothing, then finish them again with today's
// correction and trimming. The resting finger's place was not saved: give it (in pad units). Prints strokes like --strokes, then how long the stroke starts are.
static int refix(Pad *pad, const char *path, double ax, double ay) { FILE *f = fopen(path,"r"); if (!f) return 1; char l[256], w[32], pw[32] = ""; int i, k, pi = -1, pk = -1, st = 0; double t,x,y,p, X = 0, Y = 0, pt = 0, start = 0; BOOL more = YES;
  while (more) { more = fgets(l,sizeof l,f) && sscanf(l,"%d,%31[a-z],%d,%lf,%lf,%lf,%lf",&i,w,&k,&t,&x,&y,&p)==7; BOOL new = !more || i!=pi || k!=pk;
    if (new && pk>=0) { pad->down = pad->anchor = YES; pad->ax = ax; pad->ay = ay; [pad finish]; const Pt *q = pad->pts.bytes; long n = pad->pts.length/sizeof(Pt); if (n) { st++; for (long z=0;z<n;z++) { if (z && q[z].t<q->t+.1) start += hypot((q[z].x-q[z-1].x)*MMX,(q[z].y-q[z-1].y)*MMY); if (!getenv("QUIET")) printf("%d,%s,%d,%.4f,%.6f,%.6f,%.2f\n",pi,pw,st,q[z].t,q[z].x*MMX,q[z].y*MMY,q[z].f); } } [pad clear]; }
    if (!more) break; if (i!=pi) st = 0; x /= MMX; y /= MMY; double a = new?1:1-pow(1-(.15+.5*MIN(1,p/100)),MAX(1,MIN(6,(t-pt)*120))); Pt q = {x,y,p,new,new?x:X+(x-X)/a,new?y:Y+(y-Y)/a,t}; [pad->pts appendBytes:&q length:sizeof q]; X = x; Y = y; pt = t; pi = i; pk = k; strcpy(pw,w); }
  fclose(f); if (getenv("QUIET")) printf("%.0f\n",start); return 0; }

static int learnTest(Pad *pad, const char *path) { // pretend to write every item, lifting the finger mid-item, quitting half way and going back once
  if (!access(path,F_OK)) { fputs("this check writes a made-up session: give it a file that does not exist yet\n",stderr); return 1; }
  double t = 1000; int bad = 0; ls = 0; pad->log = fopen(path,"a"); [pad learnTo:0];
  #define RUN(n,X,Y,P) for (int u=0;u<(n);u++) { double g=150, p=(P), x=(X), y=(Y); [pad forceX:(x*p+.92*g)/(p+g) y:(y*p+.1*g)/(p+g) f:p+g t:t+=1/120.]; pad->clk = t; [pad learnAt:t]; }
  #define LAND { [pad touchN:1 x:.92 y:.1 size:1 t:t]; RUN(60,0,0,0) }
  #define LEG(x0,y0,x1,y1) RUN(50,x0+(x1-x0)*u/49.,y0+(y1-y0)*u/49.,80)
  for (int i=0;i<ITEMS;i++) { if (li!=i) { printf("stuck: wanted %d, at %d\n",i,li); return 1; }
    LAND LEG(.4,.8,.45,.4) RUN(20,0,0,0) [pad touchN:0 x:0 y:0 size:0 t:t]; t += .5; [pad learnAt:t]; if (li!=i) bad++;         // finger lifted: must not move on
    LAND LEG(.5,.8,.45,.4) RUN(20,0,0,0) RUN((i>=NL?300:120)+20,0,0,0)
    if (i==5) { [pad learnKey:127]; if (li!=5) bad++; i--; [pad learnTo:5]; LAND LEG(.4,.8,.45,.4) RUN((i>=NL-1?350:170),0,0,0) i++; }
    if (i==40) { fclose(pad->log); int n = doneIn(@(path)); if (n!=41) { printf("resume says %d\n",n); bad++; } pad->log = fopen(path,"a"); [pad learnTo:n]; } }
  fclose(pad->log); pad->log = NULL; printf("items %d of %d, problems %d, next launch starts at %d\n",li,ITEMS,bad,doneIn(@(path))); return bad; }

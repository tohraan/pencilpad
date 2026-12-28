// Checks of everything around the strokes: flickering touches, holds, redraw, saving. Made-up input, no trackpad, no windows. ./PencilPad --apptest. Included by PencilPad.m.
static int checks, wrong; static void check(BOOL ok, NSString *s) { checks++; if (!ok) wrong++; printf("%s %s\n",ok?"ok  ":"FAIL",s.UTF8String); }
static int marksIn(NSData *d) { return countStrokes(d); }
// One finger at the corner pushing 150, one straight Pencil line of 80 readings (0.67 s), and something happening to the touches from reading `a` to `b`.
static double playT;
static int line(int a, int b, int n, double hx, double hy, double extra, BOOL silent) { [pad clear]; [pad forget]; letGo(); lastN = 0; wasHeld = NO; double t = playT += 10; int most = 0;
  for (int i=-60;i<110;i++) { t += 1/120.; BOOL odd = i>=a && i<b, pen = i>=0 && i<80; double g = odd && n==0 && extra<0 ? 0 : 150, p = pen?80:0, e = odd && extra>0 ? extra : 0, x = .3+.4*MAX(0,i)/80, y = .6, f = p+g+e;
    int k = odd?n:1; double tx = odd?hx:.92, ty = odd?hy:.1; fingerAt(k,tx,ty,t); [pad touchN:k x:tx y:ty size:1 t:t];
    if (!(odd && silent)) { pressAt(f,t); [pad forceX:f?(x*p+.92*g+.5*e)/f:0 y:f?(y*p+.1*g+.3*e)/f:0 f:f t:t]; } if (i%2) { look(t); if ([pad quiet:t]) [pad finish]; } if (i>=a && i<b+4 && !held) most++; }
  [pad finish]; playT = t; return most; }
static double offLine(void) { const Pt *p = pad->pts.bytes; double w = 0; for (long i=0;i<pad->pts.length/sizeof(Pt);i++) w = MAX(w,fabs(p[i].y-.6)*MMY); return w; }
static void testTouches(void) {
  line(200,200,0,0,0,0,NO); long full = pad->pts.length/sizeof(Pt); check(marksIn(pad->pts)==1 && full>70,[NSString stringWithFormat:@"undisturbed line: one stroke, %ld points",full]);
  for (int n=1;n<=17;n+=4) { int off = line(40,40+n,0,0,0,0,NO); long c = pad->pts.length/sizeof(Pt); check(marksIn(pad->pts)==1 && c>=full-1 && !off,[NSString stringWithFormat:@"finger missing for %d ms: one stroke, %ld points, hold kept",n*1000/120,c]); }
  int off = line(40,52,0,0,0,0,YES); check(marksIn(pad->pts)==1 && !off && offLine()<1,@"finger and readings both missing for 100 ms: still one stroke");
  line(40,70,0,0,0,0,NO); check(marksIn(pad->pts)==2,@"finger missing for 250 ms: the stroke ends");
  off = line(40,48,2,.5,.3,60,NO); check(marksIn(pad->pts)==1 && !off && offLine()<1,[NSString stringWithFormat:@"hand brushes for 67 ms with 60 units: one stroke, %.2f mm off",offLine()]);
  off = line(40,60,2,.5,.3,60,NO); check(marksIn(pad->pts)==2 && offLine()<1,[NSString stringWithFormat:@"hand rests for 170 ms: ink pauses, none of its weight in the ink (%.2f mm off)",offLine()]);
  off = line(40,170,1,.5,.5,0,NO); check(off>0 && !held,@"finger leaves while a hand stays: the pointer is freed");
  off = line(40,170,0,0,0,-1,NO); check(off>0 && !held,@"finger lifts: the pointer is freed");
  Touch q[3] = {0}; double x,y,s; q[0].x = .5; q[0].y = .5; q[0].state = 4; q[1].x = .9; q[1].y = .1; q[1].state = 4; q[2].x = .6; q[2].y = .5; q[2].state = 2;
  check(contacts(q,3,&x,&y,&s)==2 && x>.8,@"hovering is not a touch, and the finger in the corner is found behind the hand"); q[1].state = 7; check(contacts(q,3,&x,&y,&s)==1 && x<.6,@"finger leaving, hand staying: reported as gone");
  q[0].state = q[2].state = 6; check(contacts(q,3,&x,&y,&s)==0,@"only lingering contacts: none"); for (int i=0;i<3;i++) q[i].state = 99; check(contacts(q,3,&x,&y,&s)==3,@"unknown states: count them all"); }
// Redraw. Made-up strokes across the page; the kept picture must equal painting everything, whatever is done to the marks.
static Mark *madeUp(int tl) { static unsigned r = 7; 
  #define RND(n) ((r = r*1103515245u+12345u)>>8)%(n)
  Mark *m = [Mark new]; m->tool = tl; m->col = RND(5); NSMutableData *d = [NSMutableData dataWithLength:150*sizeof(Dot)]; Dot *p = d.mutableBytes; double x = 100+RND(1200), y = 100+RND(700), a = RND(6), b = (RND(100)-50)/400.; for (int i=0;i<150;i++) { p[i] = (Dot){x,y,tl==HIGH?15:2+sin(i*.1)}; x += 1.1*cos(a); y += 1.1*sin(a); a += b; } m->d = d; return m; }
static int unlike(void) { size_t n = CGBitmapContextGetBytesPerRow(inkPic)*CGBitmapContextGetHeight(inkPic); NSData *a = [NSData dataWithBytes:CGBitmapContextGetData(inkPic) length:n]; inkDrop(); inkMend(inkScale); const unsigned char *p = a.bytes, *q = CGBitmapContextGetData(inkPic); int worst = 0; for (size_t i=0;i<n;i++) worst = MAX(worst,abs(p[i]-q[i])); return worst; }
static double msOf(void (^f)(void)) { double z = CFAbsoluteTimeGetCurrent(); f(); return (CFAbsoluteTimeGetCurrent()-z)*1000; }
static void testRedraw(void) { NSString *was = front; desk = NSMakeRect(0,0,1470,956);
  for (int n=500;n<=1000;n+=500) { [marks() removeAllObjects]; while (marks().count<n) [marks() addObject:madeUp(PEN)]; inkDrop(); double all = msOf(^{ inkMend(2); }), one = 0, high; for (int i=0;i<20;i++) { [marks() addObject:madeUp(PEN)]; one = MAX(one,msOf(^{ inkMend(2); })); }
    [marks() addObject:madeUp(HIGH)]; high = msOf(^{ inkMend(2); }); [marks() removeObjectAtIndex:n/2]; double gone = msOf(^{ inkMend(2); }); CGContextRef g = CGBitmapContextCreate(NULL,2940,1912,8,0,CGColorGetColorSpace(NSColor.whiteColor.CGColor),kCGImageAlphaPremultipliedFirst|kCGBitmapByteOrder32Host);
    g ? 0 : (void)(g = CGBitmapContextCreate(NULL,2940,1912,8,0,CGBitmapContextGetColorSpace(inkPic),kCGImageAlphaPremultipliedFirst|kCGBitmapByteOrder32Host)); CGContextScaleCTM(g,2,2); InkView *v = [[InkView alloc] initWithFrame:desk]; [NSGraphicsContext saveGraphicsState]; NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:g flipped:NO]; double show = msOf(^{ [v drawRect:NSMakeRect(300,300,200,150)]; }); [NSGraphicsContext restoreGraphicsState]; CGContextRelease(g);
    check(one<all/5,[NSString stringWithFormat:@"%d strokes: all %.0f ms, one more pen stroke %.1f ms at most, highlighter %.1f ms, one taken away %.1f ms, showing it %.1f ms",n,all,one,high,gone,show]); }
  int worst = 0; [marks() removeAllObjects]; for (int i=0;i<60;i++) { int k = i%10; keep(); if (k==4 && marks().count>3) [marks() removeObjectAtIndex:marks().count/2]; else if (k==6) { undo(); undo(); } else if (i==33) [marks() removeAllObjects]; else if (k==8) front = [front isEqual:@"other"]?was:@"other"; else [marks() addObject:madeUp(k%3==1?HIGH:PEN)]; if (i==45) desk = NSMakeRect(-200,100,1200,800); inkMend(i>50?1:2); if (i%5==4 || k==6) worst = MAX(worst,unlike()); }
  check(worst<=1,[NSString stringWithFormat:@"adding, erasing, undoing, clearing, changing app, display and sharpness: the kept picture is right (largest difference %d of 255)",worst]); front = was; [inks removeAllObjects]; [undos removeAllObjects]; inkDrop(); desk = NSMakeRect(0,0,1470,956);
  line(200,200,0,0,0,0,NO); pad->down = YES; pad->lastT = 5; pad->heard = 5; arrived = 5; BOOL a = [pad quiet:5.2]; arrived = 5.19; BOOL b = [pad quiet:5.2]; check(a && !b,@"the timer ends a stroke when nothing comes, not when readings are queued"); pad->down = NO; arrived = 0; }
static void rest(CGPoint at) { hold = at; double t = playT += 5; fingerAt(1,.92,.1,t); [pad touchN:1 x:.92 y:.1 size:1 t:t]; for (int i=0;i<40;i++) { t += 1/120.; pressAt(150,t); [pad forceX:.92 y:.1 f:150 t:t]; look(t); } playT = t; }
static void lift(void) { fingerAt(0,0,0,playT); [pad touchN:0 x:0 y:0 size:0 t:playT]; look(playT += .2); fingerAt(0,0,0,playT); }
static void testOnce(void) { letGo(); [pad forget]; lastN = 0; boxSet = NO; rest(CGPointMake(500,400)); BOOL on = held; NSRect a = box; lift(); BOOL off = !held; rest(CGPointMake(900,600)); BOOL still = NSEqualRects(a,box); inkKey('b',NO); BOOL moved = !NSEqualRects(a,box) && fabs(NSMidX(box)-900)<1; check(on && off && still && moved,@"the box keeps its place on the next rest, and B moves it to the pointer");
  pad->inkT = 0; pad->clk = playT; pad->dt = 1/120.; pad->stillT = playT-9; pad->hand = pad->down = NO; pad->b0 = 90; firm = NO; BOOL ask = !!hint(); pad->inkT = playT-1; BOOL hush = !hint(); pad->inkT = 0; pad->b0 = 150; BOOL fine = !hint(); pad->b0 = 120; BOOL wobble = !hint(); pad->dt = .033; BOOL slow = !!hint(); pad->inkT = playT-1; slow &= !hint(); pad->dt = 1/120.;
  check(ask && hush && fine && wobble && slow,@"hints: firmer before writing only, roll only when readings are slow, neither while writing"); lift(); }
static int appTest(void) { dry = YES; front = @"test"; buildInk(); hold = boxPtr = CGPointMake(700,500); placeBox();
  testTouches(); testRedraw(); testOnce();
  printf("app checks %d, problems %d\n",checks,wrong); return wrong>0; }

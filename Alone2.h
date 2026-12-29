// --alone2: the second no-finger recording. Words instead of letters, and it goes on by itself once the Pencil has been up for a
// second and a half, so a slow start cannot spill into the next step. Included by PencilPad.m.
//
// The beeps answer one question: does the trackpad miss the Pencil after a rest? The time of the beep is known, a hand answers in
// about half a second, so a line that starts late, starts high or never shows is the trackpad's doing and not the writer's.
static double PENUP = 1.5, LIMIT2 = 90, OVER = 6;   // seconds. OVER: how much longer than planned a step may last while the Pencil still writes
static double a2From, a2Start, a2Beep; static int a2Step = -1, a2Late; static BOOL a2Mute;
// Called before every tick while --alone2 runs. Decides when the step ends by moving stepEnd.
static void a2Tick(Pad *p, double now) {
  int s = p->step; if (s<0) return; Step *q = alone2+s;
  if (s!=a2Step) { a2Step = s; a2From = now; a2Beep = 0; if (!s) { a2Start = now; a2Late = 0; } }
  if (now-a2Start>LIMIT2 && !strcmp(q->name,"f_down")) p->stepEnd = now-1;
  if (!strcmp(q->name,"ready") || !strcmp(q->name,"f_down")) return;                       // these two are plain waiting
  if (q->name[0]=='b' && !a2Beep && now>=a2From+q->x) { a2Beep = now; [p mark:"beep"]; if (!a2Mute && ![[NSSound soundNamed:@"Ping"] play]) NSBeep(); }
  double felt = MAX(nfPush,p->lastT), from = q->name[0]=='b' ? (a2Beep?a2Beep:1e18) : a2From; BOOL wrote = felt>=from, up = now-felt>PENUP;
  if (now-a2Start>LIMIT2 || now>a2From+q->secs+OVER) { if (!wrote || !up) { [p mark:"cut_short"]; a2Late++; } p->stepEnd = now-1; return; }
  if (wrote && up) { p->stepEnd = now-1; return; }
  double last = a2From+q->secs; if (now<last) { p->stepEnd = last+.01; return; }
  if (!wrote) { char b[40]; snprintf(b,40,"nothing_%s",q->name); [p mark:b]; a2Late++; p->stepEnd = now-1; }
  else p->stepEnd = now+.5; }                                                             // still writing: give it time

// Made-up writer and made-up clock. pen: 0 slow but fine, 1 never writes, 2 never stops. Returns the number of problems.
static double a2Run(Pad *p, int pen, double t) {
  double t0 = t; fakeNow = t; int s = -1; double due = 0; int left = 0; [p begin]; a2Step = -1;
  while (p->step>=0 && t-t0<200) { t += 1/120.; fakeNow = t; if (p->step!=s) { s = p->step; const char *n = alone2[s].name; BOOL rest = !strcmp(n,"ready") || !strcmp(n,"f_down");
      left = rest?0:n[0]=='b'?1:n[0]=='d'?3:4; due = n[0]=='b' ? 1e18 : t+3.5; if (n[0]=='f' && !p->touches) [p touchN:1 x:.92 y:.1 size:.5 t:t]; }
    if (a2Beep && a2Step==s && due>1e17) due = a2Beep+.5;
    BOOL press = pen==2 && alone2[s].name[0]!='r' && strcmp(alone2[s].name,"f_down") && (alone2[s].name[0]!='b' || a2Beep);
    if (!pen && left && t>=due) { press = YES; if (t>due+.4) { left--; due = t+.9; } }
    double g = p->touches?150:0, f = g+(press?200:0); if (f>0) [p forceX:(.92*g+(.4+.1*sin(t*9))*(f-g))/f y:(.1*g+(.5+.1*cos(t*7))*(f-g))/f f:f t:t];
    if (((int)((t-t0)*120))%2==0) [p tick]; }
  [p touchN:0 x:0 y:0 size:0 t:t]; return t-t0; }
static int a2Test(Pad *p, const char *path) {
  FILE *f = p->log = fopen(path,"wx"); if (!f) { puts("that file exists"); return 1; } a2Mute = YES; int bad = 0; double secs[3]; int late[3]; const char *who[] = {"slow writer","nobody writes","never lifts"};
  for (int k=0;k<3;k++) { long at = ftell(f); nfPush = 0; p->lastT = 0; secs[k] = a2Run(p,k,1e6*(k+1)); late[k] = a2Late; fflush(f);
    NSString *got = [[NSString stringWithContentsOfFile:@(path) encoding:NSUTF8StringEncoding error:nil] substringFromIndex:at]; int lost = 0, beeps = (int)[got componentsSeparatedByString:@",P,beep,"].count-1;
    for (int i=0;i<nAlone2;i++) lost += ![got containsString:[NSString stringWithFormat:@",P,%s,",alone2[i].name]]; lost += ![got containsString:@",P,done,"];
    BOOL ok = !lost && secs[k]<=LIMIT2+1 && (k==0 ? late[k]==0 && beeps==3 : k==1 ? late[k]==nAlone2-2 && beeps==3 : late[k]>0); bad += !ok;
    printf("alone2 %s: %.0f seconds, steps lost %d, beeps %d, steps without writing or cut short %d: %s\n",who[k],secs[k],lost,beeps,late[k],ok?"ok":"WRONG"); }
  fclose(f); p->log = NULL; printf("alone2 problems %d\n",bad); return bad>0; }

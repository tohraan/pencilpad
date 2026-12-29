#!/usr/bin/env python3
"""Judges a no-finger recording (./PencilPad --alone writes logs/alone-*.csv), using the app's own NoFinger.h.
  python3 train/alone.py logs/alone-NNN.csv      pass / unclear / fail for each question. Knows both kinds, --alone and --alone2
  python3 train/alone.py --selftest              made-up recordings: one that must pass, one that must fail, one with a step missing, one with late lines and a hand on the pad
What cannot be judged is named and left out; it never counts as passed.
The recording is only read. Exit code: 0 all passed, 1 something failed, 2 nothing in it can be judged, 3 nothing failed but something is unclear or missing."""
import ctypes, os, subprocess, sys, tempfile
import numpy as np
STEPS = 'ready a_hold a_lift1 a_pump a_lift2 a_dabs a_lift3 a_quick a_lift4 a_letters a_lift5 f_down f_letters'.split()
MM = np.array([143., 85.]); DT = .00815; K = .067; D = ctypes.c_double
SHIM = '''#include "NoFinger.h"
static NfP out[NFO];
void start(double spread, double usual, double cx, double cy, double old) { nfForget(); NFS = spread; NFP = usual; if (old>=0) { nf.old = old; nf.oldT = 0; nf.c[0] = cx; nf.c[1] = cy; } }
int stroke(const double *v, int n, double *o, double *s) { int k = 0; for (int i=0;i<n;i++) nfRead(v[4*i+1],v[4*i+2],v[4*i+3],v[4*i],0,.07,out,&k); for (int i=0;i<k;i++) { o[5*i] = out[i].t; o[5*i+1] = out[i].x; o[5*i+2] = out[i].y; o[5*i+3] = out[i].f; o[5*i+4] = out[i].sd; }
  s[0] = nf.a; s[1] = sqrt(fmax(0,nf.sd*nf.sd-NFE*NFE)); nfEnd(); s[2] = nf.old; s[3] = nf.c[0]; s[4] = nf.c[1]; return k; }
'''

def library():
    d = tempfile.mkdtemp(); root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
    open(d+'/s.c', 'w').write(SHIM); subprocess.check_call(['clang', '-O2', '-w', '-shared', '-fPIC', '-I', root, d+'/s.c', '-o', d+'/s.so'])
    L = ctypes.CDLL(d+'/s.so'); L.start.argtypes = [D]*5; os.remove(d+'/s.c'); os.remove(d+'/s.so'); os.rmdir(d); return L

def ptr(a): return a.ctypes.data_as(ctypes.POINTER(D))

def solve(L, press, before, spread=12., usual=2.):
    """before: (old zero, x, y, time it ended) or None. Returns path rows (t x y push errorbar), leftover, its error, zero at the end"""
    v = press.copy(); t0 = before[3] if before else v[0, 0]-9; v[:, 0] -= t0; v = np.ascontiguousarray(v); o = np.zeros((2000, 5)); s = np.zeros(5)
    L.start(spread, usual, *((before[1], before[2], before[0]) if before else (0., 0., -1.)))
    n = L.stroke(ptr(v), len(v), ptr(o), ptr(s)); o = o[:n].copy(); o[:, 0] += t0; return o, s[0], s[1], (s[2], s[3], s[4], press[-1, 0])

def load(path):
    F, T, P = [], [], []
    for l in open(path, errors='replace'):
        a = l.rstrip('\n').split(',')
        try:
            if a[1] == 'F': F.append([float(a[0]), float(a[2]), float(a[3]), float(a[4])])
            elif a[1] == 'T': T.append([float(a[0]), float(a[2]), float(a[3]), float(a[4])])
            elif a[1] == 'P': P.append((float(a[0]), a[2]))
        except (ValueError, IndexError): pass
    return np.array(F).reshape(-1, 4), np.array(T).reshape(-1, 4), P

def presses(F, gap=.15):
    """runs of readings with a place (push over 10). The trackpad looks away for up to 133 ms in the middle of a press"""
    V = F[F[:, 3] > 10]
    if not len(V): return []
    cut = np.where(np.diff(V[:, 0]) > gap)[0]+1; return [p for p in np.split(V, cut) if len(p) >= 8 and p[:, 3].max() >= 18]

def fade(runs):
    """Every third step holds the trackpad's own correction. Compare it with its two neighbours: steady changes of the hand cancel."""
    rows = []
    for r in runs:
        n = np.r_[0, np.cumsum(np.maximum(1, np.round(np.diff(r[:, 0])/DT)))].astype(int); f = r[:, 3]; best = None
        for ph in range(3):
            q = [((f[i+1]-f[i])-(f[i]-f[i-1]+f[i+2]-f[i+1])/2, f[i]) for i in range(6, len(f)-8) if n[i+2]-n[i-1] == 3 and (n[i+1]-ph) % 3 == 0]
            if len(q) < 5: continue
            q = np.array(q); k = -(q[:, 0]@q[:, 1])/(q[:, 1]@q[:, 1]); best = max(best, (k, ph), key=lambda z: z[0]) if best else (k, ph)
            if best[1] == ph: keep = q
        if best: rows.append(keep)
    if not rows: return None
    def k(R): q = np.concatenate(R); v = -q[:, 0]/q[:, 1]; i = v.argsort(); c = q[i, 1].cumsum(); return v[i][np.searchsorted(c, c[-1]/2)]     # the middle value, firm readings counting more
    rng = np.random.default_rng(0); b = [k([r[rng.integers(len(r), size=len(r))] for r in rows]) for _ in range(300)]
    return k(rows), np.percentile(b, 2.5), np.percentile(b, 97.5), sum(map(len, rows))

def recovered(r, k):
    h = np.diff(r[:, 0], prepend=r[0, 0]); g = np.cumsum(np.r_[0, (1-np.exp(-h[1:]*k/(3*DT)))*r[:-1, 3]]); return r[:, 3]+g

def held(F, T):
    """the Pencil with a resting finger: reading minus the finger's own reading"""
    b = None; cur = []; out = []; j = 0; last = 0; one = False; at = (0, 0)
    for t, x, y, f in F:
        while j < len(T) and T[j, 0] <= t: one = T[j, 1] == 1; at = T[j, 2:]; j += 1
        if cur and t-cur[-1][0] > .07: out.append(np.array(cur)); cur = []
        if not one: b = None; continue
        m = np.array([f, x*f, y*f])
        if b is None: b = m
        d = m-b
        if d[0] >= 18:
            p = d[1:]/d[0]
            if (p > -.05).all() and (p < 1.05).all() and np.hypot((p[0]-at[0])*1.68, p[1]-at[1]) >= .16: cur.append([t, *(p*MM), d[0]]); continue
        if not cur: b = b+(.3 if d[0] >= 18 else .1)*d
    if cur: out.append(np.array(cur))
    return [firm(c) for c in out if len(c) >= 8]

def firm(c):
    """the part the app would keep: without the light ends"""
    p = np.sort(c[:, 3])[int(.7*len(c))]; i, j = 0, len(c)
    while i < j-5 and c[i, 3] < .5*p: i += 1
    while j > i+5 and c[j-1, 3] < .4*p: j -= 1
    return c[i:j]

def length(p): return np.linalg.norm(np.diff(p, axis=0), axis=1).sum()

def walk(p, n=64):
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]; g = np.linspace(0, s[-1], n); return np.c_[np.interp(g, s, p[:, 0]), np.interp(g, s, p[:, 1])]

def apart(a, b):
    """mean distance in mm once b is moved and given a's width and height. Points are paired in order, but not evenly: speed differs.
    Tried on one writer's finger-held letters: two good copies come within 3 mm in 6 to 10 of 10 cases, a faded one rarely. A stricter pairing fails good copies."""
    a, b = walk(a), walk(b); a = a-a.mean(0); b = b-b.mean(0); b = b*a.std(0).clip(3)/b.std(0).clip(3); n = len(a)
    C = np.linalg.norm(a[:, None]-b[None], axis=2); A = np.full((n+1, n+1), 1e9); M = np.ones((n+1, n+1)); A[0, 0] = M[0, 0] = 0
    for i in range(n):
        for j in range(max(0, i-10), min(n, i+11)):
            p = min(((i, j), (i, j+1), (i+1, j)), key=lambda q: A[q]); A[i+1, j+1] = A[p]+C[i, j]; M[i+1, j+1] = M[p]+1
    return A[n, n]/M[n, n]

def five(items, size):
    """the first five that are no accidental tap: that is what the step asks for"""
    return [i for i in items if size(i) >= 8][:5]

def judge(name, ok, bad, text):
    v = 'PASS' if ok else 'FAIL' if bad else 'UNCLEAR'; print('%-8s %s: %s' % (v, name, text)); return v

def analyse(path, L):
    F, T, P = load(path); at = {}; print(os.path.basename(path))
    if any(n == 'b_1' for _, n in P): return second(F, T, P, L)
    for i, (t, n) in enumerate(P):
        if n in STEPS or n == 'done': at[n] = t      # if a step was started again, the last time counts
    need = ('a_hold', 'a_pump', 'a_dabs', 'a_quick', 'a_letters', 'f_letters'); lost = [s for s in STEPS if s not in at]
    print('missing steps: '+', '.join(lost) if lost else 'all %d steps present' % len(STEPS)); order = sorted((t, n) for n, t in at.items()); stop = {}
    for s in need:      # a step lasts until the next one that asks for writing, so a slow start that runs into "lift" still counts
        if s in at: stop[s] = min([t for t, n in order if t > at[s] and 'lift' not in n], default=1e18)
    part = lambda A, s: A[(A[:, 0] >= at[s]) & (A[:, 0] < stop[s])] if s in at else A[:0]
    touch = T[T[:, 1] > 0, 0]; R = {}
    for s in need[:5]:
        r = presses(part(F, s)); R[s] = [q for q in r if not ((touch > q[0, 0]-.1) & (touch < q[-1, 0]+.05)).any()]
        if s in at and not r: print('left out: %s, not one Pencil push in it' % s)
        if len(R[s]) < len(r): print('left out: %d of %d pushes in %s, a finger or hand was on the trackpad' % (len(r)-len(R[s]), len(r), s))
    if not any(R.values()): print('NOT USABLE: no Pencil push without a finger'); return 2
    out = []
    # 1. the fade
    f = fade([r for s in R for r in R[s]])
    if f is None or not R['a_hold']: out.append(judge('fade', False, False, 'too few readings, or no push in a_hold'))
    else:
        h = max(R['a_hold'], key=len); r = recovered(h, K); r = r[h[:, 0] > h[0, 0]+.15]; off = np.percentile(abs(r/np.median(r)-1), 90) if len(r) > 4 else 9
        out.append(judge('fade', .062 <= f[0] <= .072 and off <= .1, not .055 <= f[0] <= .080 or off > .2, '%.4f (95%% range %.4f to %.4f, %d steps; wanted 0.062 to 0.072); held push recovered within %.0f%% (wanted 10%%), visible for %.2f s' % (*f, 100*off, h[-1, 0]-h[0, 0])))
    # every push in order, each with the zero the one before left behind
    prev = None; paths = {s: [] for s in R}; left = []
    for s in R:
        for r in R[s]:
            o, a, e, z = solve(L, r, prev); paths[s].append((r, o))
            if s == 'a_dabs' and prev and prev[0] > 20 and r[0, 0]-prev[3] < 5:
                _, a, e, z2 = solve(L, r, prev, 120., .3)
                if e < 6: left.append((r[0, 0]-prev[3], prev[0], a)); z = z2
            prev = z
    # 2. what is left of the zero before each dab
    if len(left) < 5: out.append(judge('leftover', False, False, 'only %d dabs could be measured, 5 needed' % len(left)))
    else:
        A = np.array(left); taus = np.geomspace(.02, 5, 60); shares = np.linspace(0, 1, 51); laws = {'a tenth remains': np.array([.1*z for _, z, _ in left])}
        for nm, M in (('it decays with time', np.exp(-A[:, :1]/taus)*A[:, 1:2]), ('a fixed share remains', shares*A[:, 1:2])):
            laws[nm] = np.array([M[i, abs(np.delete(M-A[:, 2:], i, 0)).mean(0).argmin()] for i in range(len(A))])     # each dab predicted from the others
        hit = {k: (abs(v-A[:, 2]) <= 10).mean() for k, v in laws.items()}; b = max(hit, key=hit.get)
        out.append(judge('leftover', hit[b] >= .8, hit[b] < .6, '%.0f%% of %d dabs within 10 units, best rule "%s" (wanted 80%%, fails under 60%%)' % (100*hit[b], len(A), b)))
        print('         pause, old zero, leftover: '+'  '.join('%.2fs %.0f %.0f' % tuple(v) for v in left))
    # 3. lines and letters complete
    H = five(held(part(F, 'f_letters'), part(T, 'f_letters')), lambda c: length(c[:, 1:3]))
    items = {}
    for s in ('a_quick', 'a_letters'):
        g = []
        for r, o in paths[s]:
            if g and r[0, 0]-g[-1][-1][0][-1, 0] < .25: g[-1].append((r, o))     # a short silence is a hole in one stroke, not a new one
            else: g.append([(r, o)])
        items[s] = five(g, lambda q: max(sum(length(o[:, 1:3]) for _, o in q if len(o)), max(np.linalg.norm(np.ptp(r[:, 1:3]*MM, axis=0)) for r, _ in q)))     # by the raw reading too, so that a refused stroke still counts as one
    good = doubt = 0; notes = []; found = sum(map(len, items.values()))
    for s in items:
        for q in items[s]:
            holes = [b[0][0, 0]-a[0][-1, 0] for a, b in zip(q, q[1:])]; hole = max(holes+[np.diff(r[:, 0]).max() for r, _ in q]); o = [o for _, o in q if len(o)]
            if not o or len(o) < len(q): notes.append('refused'); continue
            # Nobody sees what a faded end leaves out. The signs of it: a long stroke, still moving, whose push was not falling when it vanished.
            # On simulated fading of real strokes: over 20 catches 8 of 10 lost ends and wrongly marks 2 of 10 good ones; over 40 catches 5 and marks 1.
            x = o[-1][-6:]; peak = max(np.percentile(y[:, 3], 70) for y in o); fall = max(x[-2, 3]-x[-1, 3], x[-3, 3]-x[-2, 3], .003*peak)/peak
            sign = length(x[[0, -1], 1:3])/max(1, (x[-1, 0]-x[0, 0])/DT)*(q[-1][0][-1, 0]-q[0][0][0, 0])/fall
            good += sign <= 40 and hole <= .07; doubt += 20 < sign <= 40 and hole <= .07; notes.append('%.0f%s' % (sign, '' if hole <= .07 else ' hole %.0f ms' % (1000*hole)))
    out.append(judge('complete', good >= 9 and doubt <= 3, found-good >= 4, '%d of the %d lines and letters found look complete to 5 mm with no hole over 70 ms, %d of them doubtful (wanted 9 of 10, fails when 4 are not)' % (good, found, doubt))); print('         lines %d, letters %d found. Sign of a lost end (fine under 20, lost over 40): %s' % (len(items['a_quick']), len(items['a_letters']), ', '.join(notes)))
    # 4. the same letters as with a finger
    A = [np.concatenate([o for _, o in q if len(o)]) if any(len(o) for _, o in q) else None for q in items['a_letters']]
    print('         '+', '.join('%s %.2f s in' % (c, q[0][0][0, 0]-at['a_letters']) for c, q in zip('closz', items['a_letters'])))
    if len(H) != 5: out.append(judge('letters', False, False, '%d finger-held letters found, 5 needed' % len(H)))
    elif len(A) != 5: out.append(judge('letters', False, False, '%d letters found without a finger, 5 needed' % len(A)))
    else:
        d = [apart(h[:, 1:3], firm(a[:, :4])[:, 1:3]) if a is not None else 99 for h, a in zip(H, A)]; n = sum(x <= 3 for x in d)
        out.append(judge('letters', n >= 4, n <= 2, '%d of 5 within 3 mm of the finger-held ones (wanted 4, fails at 2): ' % n+', '.join('%s %.1f' % (c, x) for c, x in zip('closz', d))))
    v = 'FAIL' if 'FAIL' in out else 'UNCLEAR' if 'UNCLEAR' in out else 'PASS'; print('VERDICT  '+v); return {'PASS': 0, 'FAIL': 1, 'UNCLEAR': 3}[v]

def second(F, T, P, L):
    """--alone2: answers to a beep after a rest, dots, and two words without and with a finger. The limits were set before any such recording existed"""
    S2 = 'ready b_1 b_2 b_3 d_dots w_city w_hello f_down f_city f_hello done'.split(); at = {n: t for t, n in P if n in S2}; out = []; lost = [n for n in S2 if n not in at]
    print('missing steps: '+', '.join(lost) if lost else 'all steps present'); said = [n for _, n in P if n.startswith('nothing_') or n == 'cut_short']
    if said: print('noted while recording: '+', '.join(said))
    order = sorted(at.values()); part = lambda A, s: A[(A[:, 0] >= at[s]) & (A[:, 0] < min([t for t in order if t > at[s]], default=1e18))] if s in at else A[:0]
    V = F[F[:, 3] > 10]; beeps = [t for t, n in P if n == 'beep']; slow = 0
    for b in beeps:
        i = np.searchsorted(V[:, 0], b); rest = b-V[i-1, 0] if i else b-P[0][0]; end = min([t for t in order if t > b], default=1e18); seen = i < len(V) and V[i, 0] < end; ok = seen and V[i, 0]-b <= 1; slow += not ok
        print('         beep after %.1f s of rest: %s' % (rest, 'line seen after %.2f s, first reading %.0f' % (V[i, 0]-b, V[i, 3]) if seen else 'NOTHING SEEN'))
    out.append(judge('wakes up', len(beeps) == 3 and not slow, slow > 1, '%d of %d lines seen within a second of the beep (wanted 3 of 3, fails at 1)' % (len(beeps)-slow, len(beeps))))
    touch = T[T[:, 1] > 0, 0]; prev = None; got = {}
    for s in ('d_dots', 'w_city', 'w_hello'):
        got[s] = []; drop = 0
        for p in presses(part(F, s)):
            if ((touch > p[0, 0]-.1) & (touch < p[-1, 0]+.05)).any(): drop += 1; prev = None; continue
            o, _, _, prev = solve(L, p, prev); got[s].append(o)
        if drop: print('left out: %d pushes in %s, a finger or hand was on the trackpad' % (drop, s))
    n = sum(len(o) > 0 for o in got['d_dots']); out.append(judge('dots', n >= 3, bool(got['d_dots']) and n <= 1, '%d of %d taps drawn (wanted 3, fails at 1)' % (n, len(got['d_dots']))))
    W = got['w_city']+got['w_hello']; n = sum(len(o) > 0 for o in W); k = n/len(W) if W else 0
    out.append(judge('words drawn', k >= .9, bool(W) and k < .7, '%d of %d strokes drawn (wanted 90%%, fails under 70%%)' % (n, len(W))))
    near = tot = 0
    for w in ('city', 'hello'):
        A = got['w_'+w]; H = held(part(F, 'f_'+w), part(T, 'f_'+w))
        if len(A) != len(H) or not A: print('         %s: %d strokes without a finger, %d with: written differently, or a stroke broke. Not compared' % (w, len(A), len(H))); continue
        d = [apart(h[:, 1:3], firm(a[:, :4])[:, 1:3]) if len(a) else 99 for h, a in zip(H, A)]; tot += len(d); near += sum(x <= 3 for x in d); print('         %s: ' % w+', '.join('%.1f' % x for x in d)+' mm from the finger-held strokes')
    out.append(judge('words alike', tot >= 4 and near >= .8*tot, tot >= 4 and near < .5*tot, '%d of %d strokes within 3 mm (wanted 80%%, fails under 50%%)' % (near, tot)))
    v = 'FAIL' if 'FAIL' in out else 'UNCLEAR' if 'UNCLEAR' in out else 'PASS'; print('VERDICT  '+v); return {'PASS': 0, 'FAIL': 1, 'UNCLEAR': 3}[v]

# ---- made-up recordings
def shape(c):
    t = np.linspace(0, 1, 60)
    if c == 'c': a = np.radians(50+260*t); return np.c_[np.cos(a), np.sin(a)]*14
    if c == 'o': a = np.radians(90+360*t); return np.c_[np.cos(a), np.sin(a)]*14
    if c == 'l': return np.c_[0*t, 20-40*t]
    if c == 's': a = np.radians(np.where(t < .5, 40+t*2*230, 90-(t-.5)*2*230)); return np.c_[np.cos(a)*9, np.sin(a)*9+np.where(t < .5, 9, -9)]
    if c == 'z': return np.c_[np.interp(t, [0, .3, .7, 1], [-12, 12, -12, 12]), np.interp(t, [0, .3, .7, 1], [12, 12, -12, -12])]
    if c == '-': return np.c_[-30+60*t, 0*t]
    return np.zeros((60, 2))                           # a dab

def made_up(path, good, seed=0, skip=None, late=False, two=False):
    r = np.random.default_rng(seed); t = 1000.; out = []; z = np.zeros(3); ph = 0; hand = 230 if good else 70
    def push(c, at, secs, finger=None, pump=0):
        nonlocal t, z, ph
        n = int(secs/DT); X = shape(c); X = np.c_[np.interp(np.linspace(0, 59, n), range(60), X[:, 0]), np.interp(np.linspace(0, 59, n), range(60), X[:, 1])]+at+r.normal(size=2)*(1 if good else 4)
        w = hand*(1+.03*np.sin(np.arange(n)/9)+pump*np.sin(np.arange(n)*DT*2*np.pi)); w = w*np.clip(np.minimum(np.arange(1, n+1), np.arange(n, 0, -1))/6, 0, 1); o = np.zeros(3)
        for i in range(n):
            t += DT; ph += 1; M = w[i]*np.r_[1, X[i]]+r.normal(size=3)*[.5, 5, 5]
            if finger is not None: M = M+finger; o = M
            else:
                if ph % 3 == 0: z = z+K*np.maximum(o[0], 0)*np.r_[1, o[1:]/o[0] if o[0] > 0 else [0, 0]]
                o = M-z
            f = round(o[0]); x, y = o[1:]/o[0]/MM if f > 10 else (.4979, .4913)
            if finger is not None: out.append('%.4f,T,1,0.9200,0.1000,0.500' % t)
            if f > 0: out.append('%.4f,F,%.4f,%.4f,%.1f,' % (t, x, y, f))
        if finger is None: z = z*.1+(r.normal()*3 if good else r.choice([0, 15, 45, 60]))*np.r_[1, X[-1]]     # what the next push finds
    def step(n):
        if n != skip: out.append('%.4f,P,%s,' % (t, n))
    mid = MM/2; fw = np.r_[1, .92*143, .1*85]*150
    for s in ('ready b_1 b_2 b_3 d_dots w_city w_hello f_down f_city f_hello'.split() if two else ()):
        step(s); t += 1.5
        if s[0] == 'b':
            t += 2; out.append('%.4f,P,beep,' % t); t += .5
            if good or s == 'b_1': push('-', mid, .4)
        if s == 'd_dots':
            for i in range(3): push('.', mid+[30*i-30, 0], .15); t += .7
        if s[:2] in ('w_', 'f_') and s != 'f_down':
            for c in 'clos' if s[2:] == 'city' else 'lozc':
                if s[0] == 'f':
                    for _ in range(60): t += DT; out.append('%.4f,T,1,0.9200,0.1000,0.500' % t); out.append('%.4f,F,0.9200,0.1000,150.0,' % t)
                push(c, mid, .45 if good else 1.3, fw if s[0] == 'f' else None); t += 0 if s[0] == 'f' else .7
            if s[0] == 'f':
                for _ in range(20): t += DT; out.append('%.4f,F,0.9200,0.1000,150.0,' % t)
    for s in () if two else STEPS:
        if s == 'a_lift4' and late: t -= .4
        step(s); t += .8
        if s == 'a_hold': push('.', mid, 3)
        if s == 'a_pump': push('.', mid, 4, pump=.3)
        if s == 'a_dabs':
            for i, g in enumerate((.3, .5, .9, .4, 1.3, .6, .8)): push('.', mid+[(-45, 45)[i % 2], 0], .3); t += g
        if s == 'a_quick':
            for i in range(1 if late else 5): push('-', mid+[0, 20-10*i], .4 if good else 1.); t += .7
        if s in ('a_letters', 'f_letters'):
            fw = np.r_[1, .92*143, .1*85]*150 if s[0] == 'f' else None
            for c in 'closz'+'l'*(late and fw is None):
                if fw is not None:
                    for _ in range(60): t += DT; out.append('%.4f,T,1,0.9200,0.1000,0.500' % t); out.append('%.4f,F,0.9200,0.1000,150.0,' % t)
                push(c, mid, .5 if good else 1.3, fw); t += 0 if fw is not None else .7
            if late and fw is None: out.append('%.4f,T,1,0.0200,0.5400,0.500' % (t-.8))
            if fw is not None:
                for _ in range(20): t += DT; out.append('%.4f,F,0.9200,0.1000,150.0,' % t)
        t += .8
    out.append('%.4f,P,done,' % t); open(path, 'w').write('\n'.join(out)+'\n')

if __name__ == '__main__':
    if len(sys.argv) != 2: print(__doc__); sys.exit(2)
    if sys.argv[1] != '--selftest': sys.exit(analyse(sys.argv[1], library()))
    L = library(); d = tempfile.mkdtemp(); wrong = 0
    for nm, good, skip, late, want in (('should-pass', 1, None, 0, 0), ('should-fail', 0, None, 0, 1), ('step-missing', 1, 'a_dabs', 0, 3), ('late-and-touched', 1, None, 1, 3)):
        p = '%s/%s.csv' % (d, nm); made_up(p, good, skip=skip, late=late); got = analyse(p, L); os.remove(p); wrong += got != want; print('--', 'as expected' if got == want else 'WRONG', '\n')
    for good, want in ((1, 0), (0, 1)):
        p = d+'/words-%s.csv' % ('pass' if good else 'fail'); made_up(p, good, two=True); got = analyse(p, L); os.remove(p); wrong += got != want; print('--', 'as expected' if got == want else 'WRONG', '\n')
    os.rmdir(d); print('self test', 'passed' if not wrong else 'FAILED'); sys.exit(wrong > 0)

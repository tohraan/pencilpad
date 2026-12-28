"""Reads what the app wrote (PencilPad --eval) and measures it. Nothing here smooths or repairs ink; it only measures."""
import subprocess
import numpy as np

def play(app, log, out):
    """Runs one log through the app. Returns strokes, live tips, accepted readings, markers, target shapes, timings."""
    r = subprocess.run([app, '--eval', log, out], capture_output=True, text=True, timeout=120)
    if r.returncode: raise RuntimeError(f'the app failed on {log}: {r.stderr[:300]}')
    S, V, N, K, G = {}, [], [], [], {}
    for l in open(out):
        p = l.rstrip('\n').split(','); k = p[0]
        if k == 'K': K.append((float(p[1]), p[2]))
        elif k == 'V': V.append([float(v) for v in p[1:]])
        elif k == 'N': N.append([float(v) for v in p[1:]])
        elif k == 'G': G.setdefault(int(p[1]), []).append([float(v) for v in p[2:]])
        elif k == 'S': S[int(p[1])] = dict(t0=float(p[2]), t1=float(p[3]), D=[], A=[], P=[])
        else: S[int(p[1])][k].append([float(v) for v in p[2:]])
    for s in S.values():
        for k, w in (('D', 3), ('A', 2), ('P', 6)): s[k] = np.array(s[k]).reshape(-1, w)
    return dict(S=list(S.values()), V=np.array(V).reshape(-1, 6), N=np.array(N).reshape(-1, 4), K=K, G={k: np.array(v) for k, v in G.items()}, time={l.split(',')[1]: [float(v) for v in l.split(',')[3:]] for l in r.stdout.splitlines() if l.startswith('time,')})

def arc(p): return np.r_[0, np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))]
def even(p, step=None, n=None):
    s = arc(p); n = n or max(2, int(round(s[-1]/step))+1)
    if s[-1] <= 0: return np.repeat(p[:1, :2], n, 0)
    u = np.linspace(0, s[-1], n); return np.c_[np.interp(u, s, p[:, 0]), np.interp(u, s, p[:, 1])]
def to_line(a, b, lo=None, hi=None):
    """Distance from each point of a to the joined-up line b, side (signed), and where along b. lo, hi: only these pieces of b, per point."""
    if len(b) < 2: d = np.hypot(*(a-b[0]).T); return d, d, np.zeros(len(a))
    p, v = b[:-1], np.diff(b, axis=0); L = np.maximum((v*v).sum(1), 1e-12); w = a[:, None]-p; u = np.clip((w*v).sum(2)/L, 0, 1); r = w-u[..., None]*v; d = np.hypot(r[..., 0], r[..., 1])
    if lo is not None: j = np.arange(len(p)); d = np.where((j >= lo[:, None]) & (j <= hi[:, None]), d, np.inf)
    k = d.argmin(1); i = np.arange(len(a)); m = d[i, k]; side = np.sign(v[k, 0]*r[i, k, 1]-v[k, 1]*r[i, k, 0])*m; return m, side, k+u[i, k]

def high(h): M = np.vander(np.arange(-h, h+1), 3); return (np.eye(2*h+1)-M@np.linalg.pinv(M))[h][::-1]   # what is left in the middle after the best bend over h steps of 0.4 mm either side
FINE, WIDE = high(5), high(10)   # 2 mm (true path unknown, so letter shapes must not count) and 4 mm (true path taken out)
def wobble(xy):
    """Unevenness finer than 2 mm, in mm, without knowing the true path."""
    p = even(xy, .4); return float(np.sqrt(np.mean(np.convolve(p[:, 0], FINE, 'valid')**2+np.convolve(p[:, 1], FINE, 'valid')**2))) if len(p) > 14 else np.nan
def turning(xy):
    """Total turning in degrees along 64 equal steps of the stroke, so the size of the writing does not matter."""
    d = np.diff(even(xy, n=65), axis=0); a = np.arctan2(d[:, 1], d[:, 0]); return float(np.degrees(np.abs((np.diff(a)+np.pi) % (2*np.pi)-np.pi).sum()))
def jumps(s): P = s['P']; return int(((np.diff(P[:, 0]) < .02) & (np.hypot(np.diff(P[:, 3]), np.diff(P[:, 4])) > 6)).sum()) if len(P) > 1 else 0
def settle(s):
    """How far the finished ink lies from what was shown live: mean and largest."""
    if not len(s['A']): return np.nan, np.nan
    d = to_line(s['A'], s['D'][:, :2])[0]; return float(d.mean()), float(d.max())

def against(truth, out):
    """One row of measures per true stroke."""
    S = out['S']; rows = []; hit = [[i for i, s in enumerate(S) if s['t1'] >= g['t'][0] and s['t0'] <= g['t'][-1]] for g in truth]; used = {i for h in hit for i in h}
    for g, h in zip(truth, hit):
        xy = g['xy']; t = g['t']; L = arc(xy)[-1]; r = dict(id=g['id'], hold=g['hold'], family=g['family'], lost=float(not h), split=float(len(h) > 1), joined=float(any(sum(i in q for q in hit) > 1 for i in h)))
        rows.append(r); r['missing'] = L; r['false'] = 0.0
        if not h: continue
        ink, D, side, along, win = [], [], [], [], []
        for i in h:
            s = S[i]; p = s['D'][:, :2]; P = s['P']; ink.append(p); a = arc(P[:, 1:3]); lo = hi = None
            if a[-1] > 0 and np.hypot(*(P[0, 1:3]-p[0])) < 3 and np.hypot(*(P[-1, 1:3]-p[-1])) < 3:   # when was each spot drawn? Then a loop is not measured against the wrong branch
                w = np.interp(arc(p)/max(arc(p)[-1], 1e-9)*a[-1], a, P[:, 0]); lo = np.clip(np.searchsorted(t, w-.3)-1, 0, len(t)-2); hi = np.clip(np.searchsorted(t, w+.15), 0, len(t)-2); lo = np.minimum(lo, hi)
            d, e, u = to_line(p, xy, lo, hi); D.append(d); side.append(e); along.append(u); win.append((lo, hi))
        d = np.concatenate(D); allink = np.vstack(ink); r['dist'] = float(d.mean()); r['dist95'] = float(np.percentile(d, 95))
        off = np.zeros(2)   # the same after sliding the whole letter to fit: the shape alone, not where it landed
        for _ in range(12):
            pull = []
            for p, (lo, hi) in zip(ink, win): u = to_line(p+off, xy, lo, hi)[2]; k = np.minimum(u.astype(int), len(xy)-2); pull.append(xy[k]+(xy[k+1]-xy[k])*(u-k)[:, None]-p-off)
            off = off+np.vstack(pull).mean(0)
        r['shape'] = float(np.concatenate([to_line(p+off, xy, *w)[0] for p, w in zip(ink, win)]).mean())
        r['false'] = float(sum((x > 2).mean()*arc(p)[-1] for x, p in zip(D, ink)))
        back = np.min([to_line(xy, p)[0] for p in ink], 0); r['back'] = float(np.interp(np.linspace(0, L, 200), arc(xy), back).mean()); r['missing'] = float((back > 2).mean()*L)
        r['start'] = float(np.hypot(*(ink[0][0]-xy[0]))); r['end'] = float(np.hypot(*(ink[-1][-1]-xy[-1])))
        z = []
        for p, e in zip(ink, side):
            s = arc(p); q = np.interp(np.linspace(0, s[-1], int(s[-1]/.4)+1), s, e); c = even(p, n=len(q))
            if len(q) < 25: continue
            w = np.convolve(q, WIDE, 'valid'); keep = np.ones(len(w), bool)
            for k in g['corners']: keep &= np.hypot(*(c[10:-10]-k).T) > 5
            z.append(w[keep])
        z = np.concatenate(z) if z else np.zeros(0)
        if len(z) > 4: r['wobble'] = float(np.sqrt(np.mean(z**2)))
        big = max(range(len(h)), key=lambda i: arc(ink[i])[-1]); a, b = sorted((int(along[big][0]), int(np.ceil(along[big][-1]))))
        if L > 8 and b-a > 20: r['turning'] = turning(ink[big])-turning(xy[a:b+1])
        inside = [k for k in g['corners'] if any(S[i]['t0'] < t[np.hypot(*(xy-k).T).argmin()] < S[i]['t1'] for i in h)]
        if inside: r['corner'] = float(np.mean([min(to_line(k[None], p)[0][0] for p in ink) for k in inside]))
        r['jumps'] = float(sum(jumps(S[i]) for i in h)); m = [settle(S[i]) for i in h]; r['settle'] = float(np.nanmean([v[0] for v in m])) if not np.isnan([v[0] for v in m]).all() else np.nan; r['settle_max'] = float(np.nanmax([v[1] for v in m])) if not np.isnan(r['settle']) else np.nan
        V = out['V']; V = V[(V[:, 0] > t[0]+.1) & (V[:, 0] < t[-1])]
        if len(V) >= 8 and L > 10: r['lag'], r['pointer'] = lag(V[:, 0], V[:, 2:4], t, xy), lag(V[:, 0], V[:, 4:6], t, xy)
    ghosts = [s for i, s in enumerate(S) if i not in used]; return rows, [float(arc(s['D'])[-1]) for s in ghosts]

def lag(tv, v, t, xy):
    """Milliseconds by which the shown tip trails the pen: the delay that fits best over the stroke."""
    T = np.arange(-20, 201, 2)/1000.; c = [np.hypot(np.interp(tv-u, t, xy[:, 0])-v[:, 0], np.interp(tv-u, t, xy[:, 1])-v[:, 1]).mean() for u in T]; return float(T[int(np.argmin(c))]*1000)

# ---- real recordings ----
def items(out, name):
    """Accepted tries: (number, text, first moment, last moment)."""
    r = []; cur = None
    for t, k in out['K']:
        q = k.split('_')
        if q[0] != name or len(q) < 2: continue
        if q[1].isdigit(): cur = [int(q[1]), q[2] if len(q) > 2 else '', t]
        elif q[1] in ('redo', 'stray') and cur: cur[2] = t
        elif q[1] == 'ok' and cur: r.append((*cur, t)); cur = None
        elif q[1] == 'skip': cur = None
    return r

def free(S, out):
    """Measures that need no true path, one row per stroke."""
    rows = []
    for s in S:
        D = s['D'][:, :2]; N = out['N']; n = N[(N[:, 0] >= s['t0']) & (N[:, 0] <= s['t1'])]; m, big = settle(s)
        rows.append(dict(wobble=wobble(D), turning=turning(D) if arc(D)[-1] > 8 else np.nan, readings=float(np.median(to_line(n[:, 1:3], D)[0])) if len(n) else np.nan, jumps=float(jumps(s)), settle=m, settle_max=big, length=float(arc(D)[-1])))
    return rows

def traced(out, run):
    """The traced shapes against their targets: as drawn, and after sliding the ink to fit (the hand is never exactly on the line)."""
    rows = []
    for i, _, a, b in items(out, 'trace'):
        if i not in out['G']: continue
        S = [s for s in out['S'] if s['t0'] >= a and s['t1'] <= b+.5 and len(s['D']) > 1]; r = dict(id=f'{run}-{i}', hold=f'{run}-{i}', task=i, strokes=len(S)); rows.append(r)
        if not S: r['lost'] = 1.0; continue
        g = out['G'][i]; cut = np.where(g[:, 0] > 0)[0].tolist()+[len(g)]; targets = [even(g[c:d, 1:], .5) for c, d in zip(cut, cut[1:])]; r['lost'] = 0.0
        ink = [even(s['D'], .5) for s in S]; K = np.vstack(ink); near = lambda p: np.min([to_line(p, q)[0] for q in targets], 0); E = np.vstack(targets); r['before'] = float(near(K).mean()); off = np.zeros(2)
        for _ in range(30): d = np.hypot(*(K[:, None]+off-E).transpose(2, 0, 1)); m = d.min(1); keep = m <= np.percentile(m, 80); off = off+(E[d.argmin(1)]-K-off)[keep].mean(0)   # the worst fifth is left out, or one false lead-in drags the whole shape away
        d = near(K+off); r['dist'] = float(d.mean()); r['dist95'] = float(np.percentile(d, 95)); r['missing'] = float((np.hypot(*(E[:, None]-K-off).transpose(2, 0, 1)).min(1) > 4).mean()*100)
        r['ends'] = float(np.mean([near(p[[0, -1]]+off).mean() for p in ink]))   # how far strokes start and stop from the target: false lead-ins and tails
        if i in (10, 11):
            v = np.array(g[1:-1, 1:]); r['corner'] = float(np.mean([min(to_line(k[None], p+off)[0][0] for p in ink) for k in v]))
        w = free(S, out); r.update({k: float(np.nanmean([x[k] for x in w])) if not np.isnan([x[k] for x in w]).all() else np.nan for k in ('wobble', 'turning', 'readings', 'jumps', 'settle', 'settle_max')})
    return rows

def practice(out, run):
    """Practice letters and words, one row per item: no true path, so only what the ink itself gives away."""
    rows = []
    for i, text, a, b in items(out, 'learn'):
        S = [s for s in out['S'] if s['t0'] >= a and s['t1'] <= b+.5]; w = free(S, out); r = dict(id=f'{run}-{i}', hold=f'{run}-{i}', empty=float(not S), strokes=float(len(S))); rows.append(r)
        r['specks'] = float(sum(x['length'] < 2 for x in w)); near = [np.hypot(*(p['D'][-1, :2]-q['D'][0, :2])) < 4 and q['t0']-p['t1'] < .2 for p, q in zip(S, S[1:])]; r['breaks'] = float(sum(near))
        for k in ('wobble', 'turning', 'readings', 'jumps', 'settle', 'settle_max'): v = [x[k] for x in w if x[k] == x[k]]; r[k] = float(np.mean(v)) if v else np.nan
    return rows

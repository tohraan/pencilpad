"""Measures the trackpad and the hand in the real recordings, sets the simulator to match, and shows both side by side.
Works on temporary copies. What it learns goes to private/, which git ignores. Run through: eval/run.sh fit"""
import json, os
import numpy as np
import ink, sim

def readings(log):
    F, T = [], []
    for l in open(log):
        p = l.rstrip('\n').split(',')
        if p[1] == 'F': F.append([float(v) for v in (p[0], p[2], p[3], p[4])])
        elif p[1] == 'T': T.append([float(v) for v in (p[0], p[2], p[3], p[4])])
    F, T = np.array(F), np.array(T); F[:, 1] *= sim.MMX; F[:, 2] *= sim.MMY; T[:, 2] *= sim.MMX; T[:, 3] *= sim.MMY; return F, T

def alone(F, T, out):
    """Readings with only the resting finger down."""
    i = np.clip(np.searchsorted(T[:, 0], F[:, 0], 'right')-1, 0, None); c = T[i]; ok = (c[:, 1] == 1) & (c[:, 3] < .35*85) & ((c[:, 2] < .22*143) | (c[:, 2] > .75*143)) & (F[:, 3] > 60) & (np.hypot(F[:, 1]-c[:, 2], F[:, 2]-c[:, 3]) < 8)
    for s in out['S']: ok &= ~((F[:, 0] > s['t0']-.25) & (F[:, 0] < s['t1']+.25))
    return ok, c

def windows(F, ok, h=5):
    """Finger-only stretches of 11 quick readings: what is left after the best bend, times the push."""
    M = np.vander(np.arange(-h, h+1), 3); H = np.eye(2*h+1)-M@np.linalg.pinv(M); n = 2*h+1; bad = np.r_[0, np.cumsum(~ok)]; gap = np.r_[0, np.cumsum(np.diff(F[:, 0]) > .0125)]
    i = np.arange(len(F)-n); i = i[(bad[i+n]-bad[i] == 0) & (gap[i+n-1]-gap[i] == 0)]; w = i[:, None]+np.arange(n); return (F[w, 1]@H)*F[i+h, 3:4], (F[w, 2]@H)*F[i+h, 3:4]
def shape(a, b, h=5):
    c = lambda u, v: float(np.corrcoef(np.clip(u, -30, 30), np.clip(v, -30, 30))[0, 1])
    return dict(x=float(np.median(abs(a[:, h]))), y=float(np.median(abs(b[:, h]))), xy=c(a[:, h], b[:, h]), next=c(a[:, h], a[:, h+1]), after=c(a[:, h], a[:, h+2]), tail=float(np.percentile(abs(a[:, h]), 99)/np.median(abs(a[:, h]))))

def spread(F, ok, col, lags=(8, 16, 32, 64)):
    """Middle size of the change after so many readings, finger only."""
    bad = np.r_[0, np.cumsum(~ok)]; r = []
    for k in lags:
        i = np.arange(len(F)-k); i = i[(bad[i+k+1]-bad[i] == 0) & (abs(F[i+k, 0]-F[i, 0]-k*.0082) < .01)]; d = F[i+k][:, col]-F[i][:, col]; r.append(float(np.median(np.hypot(*d.T) if len(col) > 1 else abs(d[:, 0]))))
    return r

def bends(F, ok, lo, hi):
    """Fourth difference of the centre, scaled to one reading's noise: middle, by total push."""
    d = lambda v: (v[:-4]-4*v[1:-3]+6*v[2:-2]-4*v[3:-1]+v[4:])/np.sqrt(70); g = np.diff(F[:, 0]) < .0125; q = g[:-3] & g[1:-2] & g[2:-1] & g[3:] & ok[2:-2] & (F[2:-2, 3] >= lo) & (F[2:-2, 3] < hi)
    a = np.hypot(d(F[:, 1]), d(F[:, 2]))[q]; return (float(np.median(a)), float(np.percentile(a, 90)), len(a)) if len(a) > 40 else (np.nan, np.nan, len(a))

def rough(F, ok):
    """Unevenness of the push itself from reading to reading, finger only. Large steps are capped so real presses do not count."""
    v = F[:, 3]; g = np.diff(F[:, 0]) < .0125; q = g[:-3] & g[1:-2] & g[2:-1] & g[3:] & ok[:-4] & ok[2:-2] & ok[4:]; return float(np.minimum(3, abs(v[:-4]-4*v[1:-3]+6*v[2:-2]-4*v[3:-1]+v[4:])/np.sqrt(70))[q].mean())

def clicks(F):
    """Share of quick passes up through 120 where the push froze."""
    f = F[:, 3]; n = k = 0
    for i in range(4, len(f)-10):
        if f[i-1] < 120 <= f[i] and F[i+8, 0]-F[i-3, 0] < .12: n += 1; k += any(f[j] == f[j+1] and abs(f[j]-f[j-1]) >= 8 for j in range(i-1, i+3))
    return n, k

def hand(F, T, out):
    """Per stroke: usual push, finger weight, speed, and the shape of landing and lifting."""
    t, f = F[:, 0], F[:, 3]; ok, _ = alone(F, T, out); r = dict(push=[], finger=[], speed=[], up=[], down=[], var=[], spikes=0, n=0)
    for s in out['S']:
        a, b, P = s['t0'], s['t1'], s['P']
        if b-a < .15: continue
        pk = np.percentile(P[:, 5], 70); L = np.hypot(np.diff(P[:, 1]), np.diff(P[:, 2])).sum(); r['push'].append(pk); r['speed'].append(L/(b-a)); m = P[(P[:, 0] > a+.12) & (P[:, 0] < b-.1)]
        if len(m) > 33: r['var'].append(np.abs(m[32:, 5]-m[:-32, 5])/pk)
        if len(m) > 8:
            for c in (3, 4): d = m[2:-2, c]-np.median([m[:-4, c], m[1:-3, c], m[3:-1, c], m[4:, c]], 0); r['spikes'] += int((abs(d) > 3).sum())
            r['n'] += len(m)
        i = np.searchsorted(t, a); pre = np.where(ok[max(0, i-90):i])[0]+max(0, i-90); j = np.searchsorted(t, b); post = np.where(ok[j:j+90])[0]+j
        if len(pre) > 10:
            w = np.median(f[pre[-15:]]); r['finger'].append(w); k = i
            while k > 1 and f[k]-w > 4 and t[k] > a-.4: k -= 1
            if t[k] > a-.39 and k+41 < len(f): r['up'].append((f[k:k+40]-w)/pk)
        if len(post) > 10:
            w = np.median(f[post[:15]]); k = j
            while k < len(f)-1 and f[k]-w > 4 and t[k] < b+.4: k += 1
            if t[k] < b+.39 and k > 40: r['down'].append(((f[k-39:k+1]-w)/pk)[::-1])
    return r

def fit(app, logs, tmp):
    """logs: name -> copy of a recording. The practice sessions set the simulator; the traced runs are only compared."""
    data = {n: (*readings(p), ink.play(app, p, os.path.join(tmp, f'fit-{n}.out'))) for n, p in logs.items()}; main = [n for n in logs if n.startswith(('session', 'words'))]; q = dict(sim.DEFAULT); rng = np.random.default_rng(5)
    A, B, W, C = [], [], [], []
    for n in main:
        F, T, o = data[n]; ok, c = alone(F, T, o); a, b = windows(F, ok); A.append(a); B.append(b); W.append((ok.sum(), spread(F, ok, [3]))); C.append((F[ok, 1]-c[ok, 2], F[ok, 2]-c[ok, 3]))
    want = shape(np.vstack(A), np.vstack(B)); w = np.average([x[1] for x in W], 0, [x[0] for x in W]); off = [float(np.median(np.concatenate([c[i] for c in C]))) for i in (0, 1)]
    def model(p, n=60000):
        F = np.c_[np.arange(n)*.0082, np.zeros((n, 2)), np.full(n, q['finger'])]; F[:, 1:3] = np.round((np.array([131, 9])+sim.noise(n, {**q, **p}, np.random.default_rng(7))/q['finger'])/[143, 85], 4)*[143, 85]; return shape(*windows(F, np.ones(n, bool)))
    p = {k: q[k] for k in ('nx', 'ny', 'nxy', 'nrho', 'ndf')}; cost = lambda m: sum(((m[k]-want[k])/s)**2 for k, s in dict(x=.3, y=.2, xy=.04, next=.02, after=.02, tail=.7).items()); best = cost(model(p))
    for step in (.3, .15, .07, .03):
        for _ in range(4):
            for k in p:
                for s in (-1, 1):
                    z = {**p, k: p[k]*(1+s*step)}
                    if not (abs(z['nxy']) < .95 and z['nrho'] < .97 and z['ndf'] > 1.6): continue
                    c = cost(model(z))
                    if c < best: best, p = c, z
    q.update(p); q['wstep'] = float(np.median(w/.6745/np.sqrt([8, 16, 32, 64]))); q['offx'], q['offy'] = off
    # finger weight: how far it moves over 8 to 64 readings, and how uneven it is from one reading to the next
    uneven = float(np.average([rough(F, alone(F, T, o)[0]) for F, T, o in (data[n] for n in main)], weights=[x[0] for x in W]))
    def walk(z, sd, n=60000): e = np.random.default_rng(9).standard_t(q['wdf'], n)/np.sqrt(3)*z; v = np.round(sim.soft(np.cumsum(e), sd)); return [np.median(abs(v[k:]-v[:-k])) for k in (8, 16, 32, 64)], rough(np.c_[np.arange(n)*.0082, v, v, v], np.ones(n, bool))
    miss = lambda z: (lambda r: sum(np.log((np.array(r[0])+.5)/(w+.5))**2)+4*np.log(r[1]/uneven)**2)(walk(*z)); q['wstep'], q['wsmooth'] = min(((a, b) for a in np.arange(.4, 5, .2) for b in (0, 1, 1.5, 2, 3, 4, 6, 8, 11, 15)), key=miss)
    H = [hand(*data[n]) for n in main]; J = lambda k: np.concatenate([h[k] for h in H]) if any(len(h[k]) for h in H) else np.zeros(0)
    q['push'], q['push_sd'] = float(np.median(J('push'))), float(np.std(np.log(J('push')))); q['finger'] = float(np.median(J('finger'))); q['finger_sd'] = float(np.subtract(*np.percentile(np.log(J('finger')), [75, 25]))/1.35)
    q['speed'], q['speed_sd'] = float(np.median(J('speed'))), float(np.std(np.log(J('speed')))); q['pushvar'] = float(np.median(np.concatenate(sum([h['var'] for h in H], [])))/.6745/np.sqrt(2))
    up, down = np.median(np.array(sum([h['up'] for h in H], [])), 0), np.median(np.array(sum([h['down'] for h in H], [])), 0); u = np.arange(40)*.0082
    q['rise'] = float(min(np.arange(.03, .3, .005), key=lambda z: ((1-np.exp(-u/z)-up)[:28]**2).sum())); q['fall'] = float(min(np.arange(.02, .2, .0025), key=lambda z: ((1-np.exp(-(u/z)**1.5)-down)[:20]**2).sum()))
    q['spike'] = float(1000*sum(h['spikes'] for h in H)/max(1, sum(h['n'] for h in H))); cl = [clicks(data[n][0]) for n in data]; q['clicks'] = sum(c[1] for c in cl)/max(1, sum(c[0] for c in cl)); q = {k: round(float(v), 5) for k, v in q.items()}
    # writing speed and push are set by what comes out of the app, not what goes in: bends and landings slow the pen and lighten it
    wp, ws = q['push'], q['speed']
    for i in range(4):   # the same 150 letters each time, so the steps settle
        log = os.path.join(tmp, f'fit-try{i}'); sim.make('letters', 800, 150, q, log); h = hand(*readings(log), ink.play(app, log, log+'.out')); q['push'] = round(q['push']*wp/float(np.median(h['push'])), 1); q['speed'] = round(q['speed']*ws/float(np.median(h['speed'])), 1)
    # ---- the same measurements on made-up writing ----
    log = os.path.join(tmp, 'fit-sim.log'); parts = []
    for i, k in enumerate(('letters', 'letters', 'letters')): sim.make(k, 900+i, 100, q, log+str(i)); parts.append((*readings(log+str(i)), ink.play(app, log+str(i), log+f'{i}.out')))
    def summary(sets):
        r = {}; fs = [(F, *alone(F, T, o)) for F, T, o in sets]; sh = [windows(F, ok) for F, ok, _ in fs]; s = shape(np.vstack([a for a, _ in sh]), np.vstack([b for _, b in sh]))
        r.update({'finger only: noise x push, across': s['x'], 'finger only: noise x push, up': s['y'], 'finger only: across against up': s['xy'], 'finger only: this reading against next': s['next'], 'finger only: worst 1% / middle': s['tail']})
        for k, v in zip((8, 16, 32, 64), np.average([spread(F, ok, [3]) for F, ok, _ in fs], 0, [ok.sum() for _, ok, _ in fs])): r[f'finger weight change after {k} readings'] = float(v)
        r['finger weight, unevenness between readings'] = float(np.mean([rough(F, ok) for F, ok, _ in fs]))
        r['finger centre change after 64 readings, mm'] = float(np.average([spread(F, ok, [1, 2], (64,))[0] for F, ok, _ in fs], 0, [ok.sum() for _, ok, _ in fs]))
        allF = [(F, np.ones(len(F), bool)) for F, _, _ in fs]
        r['passes of 120 with a click'] = float(sum(clicks(F)[1] for F, _, _ in fs)/max(1, sum(clicks(F)[0] for F, _, _ in fs)))
        for lo, hi in ((15, 50), (50, 100), (100, 200), (200, 250), (250, 400), (400, 900)): v = [(bends(F, ok, lo, hi)) for F, ok in allF]; v = [x for x in v if x[2] > 40]; r[f'* noise at total push {lo}-{hi}, mm'] = float(np.average([x[0] for x in v], weights=[x[2] for x in v])) if v else np.nan; r[f'* same, worst tenth{" "*len(str(lo))}{lo}'] = float(np.average([x[1] for x in v], weights=[x[2] for x in v])) if v else np.nan
        N = [np.c_[o['N'][:, 0], o['N'][:, 1:3], o['N'][:, 3]] for _, _, o in sets]
        for lo, hi in ((80, 150), (150, 250), (250, 400)): v = [bends(n, np.ones(len(n), bool), lo, hi) for n in N]; v = [x for x in v if x[2] > 40]; r[f'* pen place noise at pen push {lo}-{hi}, mm'] = float(np.average([x[0] for x in v], weights=[x[2] for x in v])) if v else np.nan
        h = [hand(*x) for x in sets]; g = lambda k: np.concatenate([x[k] for x in h]); r['pen push'] = float(np.median(g('push'))); r['speed, mm/s'] = float(np.median(g('speed')))
        U, D = np.median(np.array(sum([x['up'] for x in h], [])), 0), np.median(np.array(sum([x['down'] for x in h], [])), 0); r['push 50, 100, 200 ms after landing'] = [round(float(U[i]), 2) for i in (6, 12, 24)]; r['push 25, 50, 100 ms before lifting'] = [round(float(D[i]), 2) for i in (3, 6, 12)]
        fr = [x for _, _, o in sets for x in ink.free(o['S'], o)]
        for k, n in (('wobble', '* finished ink: wobble, mm'), ('turning', '* finished ink: total turning, degrees'), ('settle', '* finished against live, mm'), ('settle_max', '* finished against live, largest, mm'), ('length', '* stroke length, mm')): r[n] = float(np.nanmedian([x[k] for x in fr]))
        return r
    real = summary([data[n] for n in main]); made = summary(parts); trace = [n for n in data if n not in main]; other = summary([data[n] for n in trace]) if trace else {}
    show = lambda v: '-' if v is None else ' '.join('-' if x is None else f'{x:.2f}' for x in v) if isinstance(v, list) else f'{v:.3g}'
    text = ['The simulator against the recordings. Rows with * were not used to set it: they are the test.', f"{'':52}{'practice':>16}{'simulator':>16}{'traced runs':>16}"]+[f'{k:52}{show(real[k]):>16}{show(made[k]):>16}{show(other.get(k)):>16}' for k in real]
    d = os.path.join(sim.DATA, 'eval', 'private'); os.makedirs(d, exist_ok=True); json.dump(q, open(os.path.join(d, 'sim-params.json'), 'w'), indent=1); open(os.path.join(d, 'fit.txt'), 'w').write('\n'.join(text)+'\n\n'+json.dumps(q)+'\n'); print('\n'.join(text)); print(q)

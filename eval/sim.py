"""Made-up pen strokes with a known true path, seen through a simulated trackpad. Writes logs in the app's own format.

The trackpad reports one push: F = pen + finger, and where it is centred, c = (pen * place + finger * corner) / F.
Everything that spoils the ink enters here, before the app: noise that shrinks with F, whole-number force, finger weight that
wanders and drops as the pen lands, a finger that rolls, the click (force freezes, place jumps), slow mode, wild readings."""
import json, os, subprocess
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
_g = subprocess.run(['git', '-C', HERE, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True).stdout.strip()
DATA = os.path.dirname(_g) if _g else os.path.dirname(HERE)   # the main folder: recordings and fitted numbers exist only there, not in other worktrees
MMX, MMY = 143.0, 85.0
# Made-up round numbers so anyone can run this; the hand ones are not from any recording. fit.py measures the real ones into private/sim-params.json, which git ignores.
DEFAULT = dict(
    dt=0.0082, slow_dt=0.0325,        # seconds between readings, normal and slow
    nx=9.0, ny=5.5, nxy=-0.5,         # noise of the centre times total push (mm x push units), x and y, and how they go together
    nrho=0.7, ndf=3.0,                # how much of one reading's noise is still there in the next, and the tail (Student t)
    wstep=1.2, wdf=3.0, wsmooth=5.0,  # finger weight wander per reading, its tail, and over how many readings it is smooth (muscle, not noise)
    roll=0.01,                        # finger centre wander, mm per reading
    drop=6.0, drop_sd=3.0,            # finger gets this much lighter while the pen is down
    rise=0.1, fall=0.05,            # seconds: how the pen's push builds up and goes away
    push=200.0, push_sd=0.25, pushvar=0.1, pushtau=8.0,   # usual pen push, its spread between strokes, change within one, readings over which it changes
    finger=250.0, finger_sd=0.2, offx=0.0, offy=0.0,     # finger weight, spread, where its push is against where its touch is reported
    speed=80.0, speed_sd=0.3,        # mm/s along big letters
    spike=1.0, spike_mm=6.0,          # wild readings per 1000, and their size
    clicks=0.5)                       # how often passing 120 up freezes the push for 3 readings and throws the place about 6 mm

def params():
    p = dict(DEFAULT); f = os.path.join(DATA, 'eval', 'private', 'sim-params.json'); fitted = os.path.exists(f)
    if fitted: p.update(json.load(open(f)))
    return p, 'fitted to the recordings' if fitted else 'generic defaults'

# ---- true paths, in mm. '*' marks a sharp corner; other points are joined by a smooth curve ----
LETTERS = {  # own simple designs on a 1 x 1 grid, one list of points per stroke
    'e': [[(.1,.5),(.5,.52),(.88,.6),(.75,.9),(.45,1),(.12,.75),(.1,.4),(.35,.05),(.65,0),(.92,.2)]],
    'a': [[(.85,.85),(.5,1),(.12,.7),(.12,.3),(.45,0),(.8,.3),(.88,1,'*'),(.86,.3),(1,0)]],
    's': [[(.85,.85),(.5,1),(.2,.8),(.45,.55),(.8,.3),(.5,0),(.12,.15)]],
    'l': [[(.1,.1),(.5,.7),(.55,1.6),(.35,1.75),(.28,1),(.35,.15),(.65,0),(.9,.2)]],
    'n': [[(.1,1),(.1,.5),(.1,0,'*'),(.15,.6),(.5,1),(.8,.7),(.82,0)]],
    'u': [[(.1,1),(.12,.3),(.45,0),(.8,.35),(.85,1,'*'),(.85,.4),(.9,0)]],
    'c': [[(.85,.8),(.5,1),(.12,.6),(.2,.15),(.55,0),(.88,.2)]],
    'm': [[(0,1),(0,0,'*'),(.05,.6),(.28,1),(.45,.6),(.46,0,'*'),(.5,.6),(.75,1),(.95,.6),(.96,0)]],
    'g': [[(.85,.85),(.45,1),(.12,.6),(.4,.1),(.82,.5),(.88,1,'*'),(.85,0),(.6,-.6),(.15,-.45)]],
    'v': [[(0,1),(.4,0,'*'),(.8,1)]], 'w': [[(0,1),(.25,0,'*'),(.5,.8,'*'),(.75,0,'*'),(1,1)]],
    'z': [[(.05,1),(.9,1,'*'),(.05,0,'*'),(.95,0)]],
    't': [[(.45,1.5),(.45,.4),(.55,.03),(.85,.1)],[(.1,1),(.85,1)]], 'x': [[(.05,1),(.85,0)],[(.85,1),(.05,0)]],
    'k': [[(.1,1.7),(.1,0)],[(.8,1),(.15,.45,'*'),(.85,0)]], 'i': [[(.2,1),(.2,0)],[(.2,1.4),(.24,1.5)]]}

def curve(pts):
    """Dense path through the points, about 0.05 to 0.3 mm apart. Returns path and the indices of its sharp corners."""
    out, corners, seg = [], [], []
    def smooth(P):
        P = np.array(P, float)
        if len(P) == 2: u = np.linspace(0, 1, 200)[:, None]; return P[0]*(1-u)+P[1]*u
        Q = np.vstack([2*P[0]-P[1], P, 2*P[-1]-P[-2]]); o = []
        for i in range(1, len(Q)-2):
            u = np.linspace(0, 1, 60, endpoint=False)[:, None]; a, b, c, d = Q[i-1:i+3]
            o.append(.5*(2*b+(c-a)*u+(2*a-5*b+4*c-d)*u**2+(3*b-a-3*c+d)*u**3))
        return np.vstack(o+[P[-1:]])
    for p in pts:
        seg.append(p[:2])
        if len(p) > 2: out.append(smooth(seg)[:-1]); corners.append(sum(map(len, out))); seg = [p[:2]]
    out.append(smooth(seg)); return np.vstack(out), corners

def place(paths, rng, size, box=(12, 22, 128, 80), slant=.15, angle=.12):
    """Scale, slant, turn and put a letter somewhere on the trackpad, clear of the resting finger."""
    a = rng.normal(0, angle); R = np.array([[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]])@np.array([[rng.uniform(.8, 1.15), rng.normal(0, slant)], [0, 1]])
    paths = [p@R.T*size for p in paths]; al = np.vstack(paths); lo, hi = al.min(0), al.max(0); k = min(1, (box[2]-box[0])/max(1e-6, hi[0]-lo[0]), (box[3]-box[1])/max(1e-6, hi[1]-lo[1]))
    al, lo, hi = al*k, lo*k, hi*k
    for _ in range(100):
        o = np.array([rng.uniform(box[0], box[2]-(hi[0]-lo[0])+1e-9), rng.uniform(box[1], box[3]-(hi[1]-lo[1])+1e-9)])-lo
        if np.hypot(*(al+o-[131, 9]).T).min() > 26: break
    return [p*k+o for p in paths]

def timed(path, corners, v0, flying):
    """How a hand moves along it: slower in bends and corners, starting and ending slowly unless flying. Returns t, x, y."""
    s = np.r_[0, np.cumsum(np.hypot(*np.diff(path, axis=0).T))]; n = max(40, int(s[-1]/.1)); S = np.linspace(0, s[-1], n)
    x, y = np.interp(S, s, path[:, 0]), np.interp(S, s, path[:, 1]); h = max(2, int(.6/(S[1]+1e-9)))
    th = np.unwrap(np.arctan2(np.gradient(y), np.gradient(x))); kern = np.ones(2*h+1)/(2*h+1); bend = np.convolve(np.pad(np.abs(np.gradient(th, S)), h, 'edge'), kern, 'valid')
    v = v0*(1+bend*8)**(-1/3)
    for c in corners: v *= 1-.75*np.exp(-np.abs(S-s[c])/2.0)
    edge = lambda d: np.clip(.25+.75*d/(.05*v0), 0, 1); v *= edge(S[-1]-S)*(1 if flying else edge(S))
    t = np.r_[0, np.cumsum(np.diff(S)/((v[1:]+v[:-1])/2))]; return np.c_[t, x, y]

FAMILIES = ['lines', 'circles', 'zigzags', 'letters', 'small', 'light', 'slow', 'click', 'early', 'ticks', 'finger']
EVERYDAY = ['lines', 'circles', 'zigzags', 'letters', 'small', 'ticks']   # the headline; the rest are stress tests

def trial(kind, rng, q):
    """Strokes of one trial: list of (timed path, corners' places), plus the pen push."""
    push = q['push']*np.exp(rng.normal(0, q['push_sd'])); v = q['speed']*np.exp(rng.normal(0, q['speed_sd']))
    base = kind if kind in ('lines', 'circles', 'zigzags', 'letters', 'small', 'ticks', 'finger') else ['letters', 'zigzags', 'circles'][rng.integers(3)]
    if kind == 'light': push = rng.uniform(80, 130)
    if base == 'finger': return [], push
    if base == 'lines': P = [curve([(0, 0), (np.cos(a), np.sin(a))]) for a in [rng.uniform(0, 2*np.pi)]]; size = rng.uniform(10, 70)
    elif base == 'circles':
        a = rng.uniform(0, 2*np.pi)+np.linspace(0, 2*np.pi*rng.choice([-1, 1]), 300); P = [(np.c_[np.cos(a), np.sin(a)*rng.uniform(.7, 1.1)], [])]; size = rng.uniform(4, 22)
    elif base == 'zigzags':
        m = rng.integers(3, 7); w = rng.uniform(.3, 1.1); P = [curve([(i*w, i % 2)+(('*',) if 0 < i < m-1 else ()) for i in range(m)])]; size = rng.uniform(8, 32)
    elif base == 'ticks': P = [curve([(0, 0), (1, rng.uniform(-.3, .3))])]; size = rng.uniform(1.5, 5); v *= .5
    else:
        P = [curve(s) for s in LETTERS[list(LETTERS)[rng.integers(len(LETTERS))]]]; size = rng.uniform(16, 42) if base == 'letters' else rng.uniform(4, 10); v *= 1 if base == 'letters' else .75
    XY = place([p for p, _ in P], rng, size); out = []
    for xy, (_, c) in zip(XY, P): out.append((timed(xy, c, v, rng.random() < .3), xy[c] if len(c) else np.zeros((0, 2))))
    return out, push

def noise(n, q, rng):
    """Centre noise times push: each reading keeps part of the last one's, with a heavy tail."""
    C = np.linalg.cholesky([[1, q['nxy']], [q['nxy'], 1]]); rho = q['nrho']; e = rng.standard_normal((n+50, 2))@C.T/np.sqrt(rng.chisquare(q['ndf'], n+50)/q['ndf'])[:, None]*np.sqrt(1-rho*rho)
    for i in range(1, len(e)): e[i] += rho*e[i-1]
    return e[50:]*[q['nx'], q['ny']]

def soft(v, sd):
    """Bell-shaped average, sd in readings."""
    if sd < .2: return v
    h = int(4*sd)+1; m = np.exp(-.5*(np.arange(-h, h+1)/sd)**2); return np.convolve(np.pad(v, h, 'edge'), m/m.sum(), 'valid')

OFF = ('noise', 'round', 'wander', 'roll', 'drop', 'click', 'spike')   # each can be switched off, to see what it costs
def make(kind, seed, trials, q, path, off=()):
    """Writes one log. Returns the truth: per stroke, t x y of the pen from touch to lift, corners, family."""
    rng = np.random.default_rng([seed, FAMILIES.index(kind)]); T0 = 1000.0; rows = []; truth = []; dt = q['slow_dt'] if kind == 'slow' else q['dt']
    per = 1 if kind in ('early', 'finger') else 5   # letters written before the finger is lifted
    for k in range(0, trials, per):
        t0 = T0+.3; plan = []; at = t0+(rng.uniform(.5, 1.5) if kind == 'early' else 4.2)   # after a firm landing the app needs about 3 s to learn the finger's weight; 'early' writes before that
        for _ in range(min(per, trials-k)):
            strokes, push = trial(kind, rng, q)
            for s, corners in strokes: plan.append((s, corners, at, push)); at += s[-1, 0]+rng.uniform(.28, .7)
            at += .3
        end = at+.35; t = np.r_[np.arange(t0, t0+4, q['dt']), np.arange(t0+4, end, dt)]; n = len(t); t = t+rng.normal(0, .0002, n)   # the pad only turns slow once the finger has been still for 4 s
        W0 = rng.uniform(75, 112) if kind == 'click' else np.clip(q['finger']*np.exp(rng.normal(0, q['finger_sd'])), 140, 560); a0 = np.array([rng.uniform(126, 134), rng.uniform(5, 12)])
        T = lambda df, size: rng.standard_t(df, size)/np.sqrt(3 if df <= 3 else df/(df-2))   # heavy tailed steps, about one unit big
        wander = T(q['wdf'], n)*q['wstep']*np.sqrt(dt/q['dt']); roll = np.cumsum(rng.normal(0, q['roll'], (n, 2)), 0)*np.sqrt(dt/q['dt'])
        for i in range(1, n): wander[i] += wander[i-1]*(1-dt/5)   # drifts, but is pulled back within about 5 s
        wander = soft(wander, q['wsmooth']*q['dt']/dt); roll = np.c_[soft(roll[:, 0], q['wsmooth']*q['dt']/dt), soft(roll[:, 1], q['wsmooth']*q['dt']/dt)]
        if kind == 'finger':   # no pen at all: the finger presses harder, softer and rolls. Any ink is false
            for _ in range(3): c = rng.uniform(t0+.6, end-.3); s = 1/(1+np.exp(-(t-c)/.05)); wander += rng.normal(0, 45)*s; roll += np.outer(s, rng.normal(0, 1, 2))
        P = np.zeros(n); at = np.tile(a0, (n, 1)); light = np.zeros(n); g = rng.standard_normal(n+80); m = np.exp(-.5*(np.arange(-40, 41)/(q['pushtau']*q['dt']/dt/np.sqrt(2)))**2); m /= np.sqrt((m*m).sum()); wob = np.convolve(g, m, 'valid')
        for s, corners, b, push in plan:
            d = s[-1, 0]; u = t-b; on = (u > 0) & (u < d); p = push*(1-np.exp(-np.maximum(u, 0)/q['rise']))*(1-np.exp(-(np.maximum(d-u, 0)/q['fall'])**1.5))*np.clip(1+q['pushvar']*wob, .4, 1.8)
            P[on] = p[on]; at[on] = np.c_[np.interp(u[on], s[:, 0], s[:, 1]), np.interp(u[on], s[:, 0], s[:, 2])]; light += rng.normal(q['drop'], q['drop_sd'])*np.minimum(1, P/(.3*push))*on
            truth.append(dict(family=kind, id=f'{kind}-{seed}-{len(truth)}', hold=f'{kind}-{seed}-{k//per}', t=(s[:, 0]+b), xy=s[:, 1:], corners=corners))
        land = np.clip((t-t0)/.2, 0, 1)
        # the draws never depend on `off`, so switching one source off changes nothing else
        W = np.maximum(0, land*(W0+(0 if 'wander' in off else wander))-(0 if 'drop' in off else light)); F = P+W; ok = F > .5
        c = np.tile([MMX/2, MMY/2], (n, 1)); c[ok] = ((P[:, None]*at+W[:, None]*(a0+(0 if 'roll' in off else roll)))[ok])/F[ok, None]; e = noise(n, q, rng); sp = rng.random(n) < q['spike']/1000; se = rng.normal(0, q['spike_mm'], (n, 2)); jump = rng.normal(0, 1, (n, 2)); luck = rng.random(n)
        if 'noise' not in off: c += e/np.maximum(F, 15)[:, None]
        if 'spike' not in off: c[sp] += se[sp]
        if 'click' not in off:
            i = 1
            while i < n-6:
                if F[i-1] < 120 <= F[i] and luck[i] < q['clicks']:
                    d = jump[i]/np.hypot(*jump[i])*np.exp(jump[i, 0]*.5); F[i:i+3] = F[i]; c[i:i+7] += np.outer([0, 4, 6, 3.7, 2.6, 1.5, .5], d)*min(1, .0082/dt); i += 6
                i += 1
        if 'round' not in off: F = np.round(F)
        touch = a0-[q['offx'], q['offy']]; T1 = f'T,1,{touch[0]/MMX:.4f},{touch[1]/MMY:.4f},0.900\n'
        for i in range(n): rows.append(f'{t[i]:.4f},{T1}{t[i]:.4f},F,{c[i,0]/MMX:.4f},{c[i,1]/MMY:.4f},{F[i]:.1f},\n')
        rows.append(f'{end:.4f},T,0,0.0000,0.0000,0.000\n'); T0 = end+.2
    with open(path, 'x') as f: f.writelines(rows)
    return truth

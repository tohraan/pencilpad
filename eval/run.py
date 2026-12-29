"""Scores the ink. See run.sh for the commands."""
import argparse, concurrent.futures, glob, hashlib, json, os, re, shutil, subprocess, sys, tempfile, time, warnings
import numpy as np
import ink, sim

HERE = sim.HERE; REPO = os.path.dirname(HERE); DATA = sim.DATA; OUT = os.path.join(HERE, 'results')
SETS = dict(tune=(101, 102, 103), held=(1001, 1002, 1003)); TRIALS, FULL, JOBS = 60, 240, 4   # letters or shapes per family and seed, the same with --full, parts run side by side (the Mac stays usable)
REAL = ['logs/run-1797156117.csv', 'logs/run-1797156774.csv', 'practice/session-2.csv', 'practice/words-1.csv']   # named one by one on purpose: practice/locked is never looked at
STRESS = ('light', 'slow', 'click', 'early')
ROWS = [('dist', 'distance to true path, mean mm'), ('shape', 'same after sliding to fit, mm'), ('dist95', 'distance, worst 5% mm'), ('back', 'true path to nearest ink, mean mm'), ('wobble', 'wobble finer than 4 mm, mm'), ('turning', 'extra turning, degrees a stroke'), ('corner', 'corner cut off by, mm'), ('start', 'start error, mm'), ('end', 'end error, mm'),
        ('false', 'false ink, mm a stroke'), ('missing', 'missing line, mm a stroke'), ('lost', 'strokes lost, share'), ('split', 'strokes split, share'), ('joined', 'strokes joined, share'), ('jumps', 'jumps over 6 mm a stroke'), ('lag', 'live tip lag, ms'), ('pointer', 'live pointer lag, ms'), ('settle', 'finished against live, mean mm'), ('settle_max', 'finished against live, largest mm')]
TRACED = [('dist', 'distance to target after sliding, mm'), ('dist95', 'same, worst 5%'), ('before', 'distance as drawn, mm'), ('ends', 'stroke ends off target, mm'), ('corner', 'corner missed by, mm'), ('missing', 'target without ink, %'), ('strokes', 'strokes'), ('lost', 'no ink')]
FREE = [('wobble', 'wobble finer than 2 mm, mm'), ('turning', 'total turning, degrees'), ('readings', 'ink against readings, mm'), ('jumps', 'jumps over 6 mm'), ('settle', 'finished against live, mean mm'), ('settle_max', 'finished against live, largest mm')]
PRACTICE = FREE+[('strokes', 'strokes an item'), ('breaks', 'likely broken strokes an item'), ('specks', 'specks under 2 mm an item'), ('empty', 'items without ink')]

def build(src, tmp, patch=()):
    """Builds in a copy, as test.sh does, so the real app is never replaced. patch: (file, old, new) for the proof."""
    d = tempfile.mkdtemp(dir=tmp)
    for f in glob.glob(os.path.join(src, '*.m'))+glob.glob(os.path.join(src, '*.h'))+[os.path.join(src, 'build.sh')]: shutil.copy(f, d)
    for f, a, b in patch:
        p = os.path.join(d, f); s = open(p).read()
        if a not in s: raise SystemExit(f'the proof no longer fits the code: "{a}" is not in {f}. Update VARIANTS in eval/run.py')
        open(p, 'w').write(s.replace(a, b))
    # the player always comes from this folder, so a build cannot be judged by its own copy of the ruler; its live drawing and its rule for ending a stroke come from the build
    own, theirs = open(os.path.join(REPO, 'PencilPad.m')).read(), open(os.path.join(d, 'PencilPad.m')).read(); inkh, typ = (open(os.path.join(d, f)).read() for f in ('Ink.h', 'Type.h'))
    a, z = own.index('// Scoring only (eval/run.sh)'), own.index('static void onCrash('); player = own[a:z]; hook = '  if (argc>3 && !strcmp(argv[1],"--eval")) return evalLog(argv[2],argv[3]); // recording.csv out.csv (a new file)\n'
    if '// Scoring only (eval/run.sh)' in theirs: theirs = theirs[:theirs.index('// Scoring only (eval/run.sh)')]+theirs[theirs.index('static void onCrash('):].replace(hook, '')
    if 'static BOOL touchLine(' in theirs:   # newer recordings list every contact on a line: choose the resting finger the way the live app does
        for x, y in (('sscanf(l,"%lf,T,%lf,%lf,%lf,%lf",&t,&a,&b,&c,&d)==5', 'touchLine(l,&t,&a,&b,&c,&d)'), ('fgets(l,sizeof l,f)', 'row(l,sizeof l,f)')):
            if player.count(x) != 1: raise SystemExit('the player in PencilPad.m changed: update build() in eval/run.py')
            player = player.replace(x, y)
    if re.search(r'\*\s*drawn\b', theirs): player = player.replace('[pad->pts copy]', '[pad->drawn copy]')   # builds that keep finished ink apart from the letter reader's points
    live = re.search(r'- \(void\)draw \{.*?if \(pad->down\) \{ (.*?\bNSData \*d = [^;]*;)', inkh, re.S); gap = re.search(r'if \(pad->down && now-pad->lastT>(.*?)\) \[pad finish\];', typ); at = '  if (argc>2 && !strcmp(argv[1],"--inktest"))'
    if not gap and 'if ([pad quiet:now]) [pad finish];' in typ and '- (BOOL)quiet:' in theirs:   # newer builds keep the rule in one method
        player, k = re.subn(r'pad->down && t-pad->lastT>/\*gap\*/.*?/\*gap\*/', '[pad quiet:t]', player); gap = k == 1 or None
    if not live or not gap or theirs.count(at) != 1 or theirs.count('static void onCrash(') != 1: raise SystemExit(f'{src}: cannot find '+('how LiveView draws the live stroke (it must make NSData *d inside "if (pad->down) {")' if not live else 'the rule in typeTick that ends a stroke' if not gap else 'where to add the player in PencilPad.m')+'. Ask the QA engineer to adapt build() in eval/run.py')
    player = re.sub(r'/\*live\*/.*?/\*live\*/', lambda m: live.group(1), player, flags=re.S); player = player if gap is True else re.sub(r'/\*gap\*/.*?/\*gap\*/', lambda m: re.sub(r'\bnow\b', 't', gap.group(1)), player)
    open(os.path.join(d, 'PencilPad.m'), 'w').write(theirs.replace('static void onCrash(', player+'static void onCrash(').replace(at, hook+at))
    r = subprocess.run(['sh', 'build.sh'], cwd=d, capture_output=True, text=True)
    if not os.path.exists(os.path.join(d, 'PencilPad')): raise SystemExit('build failed:\n'+(r.stdout+r.stderr)[-1500:])
    return os.path.join(d, 'PencilPad')

def part(job):
    """One log through the app: made-up strokes of one family and seed, or one recording."""
    app, tmp, kind, seed, trials, off, q = job; d = tempfile.mkdtemp(dir=tmp); log, out = os.path.join(d, 'log.csv'), os.path.join(d, 'out.csv'); warnings.simplefilter('ignore', RuntimeWarning)
    try:
        if seed is not None: truth = sim.make(kind, seed, trials, q, log, off); o = ink.play(app, log, out); rows, extra = ink.against(truth, o)
        else: shutil.copyfile(os.path.join(DATA, kind), log); o = ink.play(app, log, out); n = os.path.basename(kind)[:-4]; rows, extra = (ink.traced if n.startswith('run') else ink.practice)(o, n), []
        return rows, extra, o['time']
    finally: shutil.rmtree(d)

def score(app, tmp, seeds, off=(), real=True, families=sim.FAMILIES, trials=TRIALS):
    q, source = sim.params(); R = dict(params=source, params_id=digest([q, trials]), seeds=list(seeds), off=list(off), made=[], ghosts={}, traced=[], practice=[]); clock = {}
    jobs = [(app, tmp, p, None, 0, off, q) for p in REAL if real and os.path.exists(os.path.join(DATA, p))]+[(app, tmp, k, s, trials, off, q) for k in families for s in seeds]
    with concurrent.futures.ProcessPoolExecutor(JOBS) as pool: done = list(pool.map(part, jobs))   # kept in order, so the result does not depend on which part ends first
    for (_, _, k, s, *_), (rows, extra, t) in zip(jobs, done):
        for n, v in t.items(): clock.setdefault(n, []).append(v)
        if s is None: R['traced' if k.startswith('logs') else 'practice'] += rows
        else: R['made'] += rows; g = R['ghosts'].setdefault(k, dict(count=0, mm=0.0, holds=0)); g['count'] += len(extra); g['mm'] += sum(extra); g['holds'] += trials if k == 'finger' else trials//5
    R = tidy(R); R['id'] = digest(R); R['timing_us'] = {k: dict(middle=round(float(np.median([x[0] for x in v])), 2), worst_1_in_100=round(float(np.median([x[1] for x in v])), 2), longest=round(max(x[2] for x in v), 1)) for k, v in clock.items()}; return R

def tidy(v):
    if isinstance(v, dict): return {k: tidy(x) for k, x in v.items()}
    if isinstance(v, (list, tuple)): return [tidy(x) for x in v]
    if isinstance(v, (float, np.floating)): return None if v != v else round(float(v), 5)
    return v
def digest(v): return hashlib.sha256(json.dumps(v, sort_keys=True).encode()).hexdigest()[:12]

def boot(rows, key, base=None, level=95, n=2000):
    """Mean and its range. Whole holds (finger down to finger up) are redrawn together, because strokes in one hold share the same finger drift.
    With base: the mean change from base to rows, on the strokes both have."""
    get = lambda r: abs(r[key]) if base is not None and key == 'turning' else r[key]
    b = {r['id']: r for r in base} if base is not None else None; v, h = [], []
    for r in rows:
        if r.get(key) is None or b is not None and (r['id'] not in b or b[r['id']].get(key) is None): continue
        v.append(get(r)-(get(b[r['id']]) if b is not None else 0)); h.append(r['hold'])
    if len(v) < 3: return None
    v = np.array(v); _, g = np.unique(h, return_inverse=True); m = g.max()+1; s, c = np.bincount(g, v, m), np.bincount(g, minlength=m); i = np.random.default_rng(1).integers(0, m, (n, m)); t = s[i].sum(1)/c[i].sum(1)
    return float(v.mean()), float(np.percentile(t, (100-level)/2)), float(np.percentile(t, 50+level/2)), len(v)

def num(x): return '-' if x is None else f'{x:.0f}' if abs(x) >= 100 else f'{x:.1f}' if abs(x) >= 10 else f'{x:.2f}' if abs(x) >= .1 or x == 0 else f'{x:.3f}'
def groups(R): return {'everyday': [r for r in R['made'] if r['family'] in sim.EVERYDAY], **{k: [r for r in R['made'] if r['family'] == k] for k in ('small', *STRESS)}}

def table(R):
    G = groups(R); L = [f"Made-up strokes, simulator {R['params']}. Lower is better. Everyday: {', '.join(sim.EVERYDAY)}; 95% range in brackets.", f"{'':37}{'everyday':>22}"+''.join(f'{k:>9}' for k in ('small', *STRESS))]
    for k, n in ROWS:
        a = boot(G['everyday'], k); L.append(f"{n:37}{'-' if a is None else f'{num(a[0])} [{num(a[1])}, {num(a[2])}]':>22}"+''.join(f"{num((boot(G[g], k, n=2) or [None])[0]):>9}" for g in ('small', *STRESS)))
    f = R['ghosts'].get('finger'); w = [v for k, v in R['ghosts'].items() if k != 'finger']
    if f: L.append(f"ink with no pen down: {f['count']} marks, {num(f['mm'])} mm in {f['holds']} rests of the finger alone; {sum(v['count'] for v in w)} stray marks between {len(R['made'])} strokes")
    if R['traced']: L += ['', f"Traced shapes, {len(R['traced'])} tasks (the hand's own error is included)"]+line(R['traced'], TRACED+FREE)
    if R['practice']: L += ['', f"Practice letters and words, {len(R['practice'])} items (true path unknown)"]+line(R['practice'], PRACTICE)
    if 'timing_us' in R: L += ['', 'Computing, microseconds: '+'; '.join(f"{n} middle {num(R['timing_us'][k]['middle'])}, worst 1 in 100 {num(R['timing_us'][k]['worst_1_in_100'])}" for k, n in (('reading', 'a reading'), ('live', 'a live frame'), ('finish', 'finishing a stroke')) if k in R['timing_us'])]
    return '\n'.join(L+[f"result {R['id']}"])
def line(rows, keys):
    o = []
    for k, n in keys:
        a = boot(rows, k)
        if a: o.append(f'{n:37}'+f'{num(a[0])} [{num(a[1])}, {num(a[2])}]'.rjust(22))
    return o

def compare(A, B, a='before', b='after'):
    """Change from A to B on the same strokes. 99% ranges, because many rows are looked at together."""
    if A['params_id'] != B['params_id'] or A['seeds'] != B['seeds'] or A['off'] != B['off']: raise SystemExit('these two were scored on different made-up strokes: score both again')
    L = [f'{a} -> {b}. Change per stroke with 99% range, same strokes both times. "same" means the range includes no change.']; V = {}; GA, GB = groups(A), groups(B)
    todo = [('everyday', GA['everyday'], GB['everyday'], ROWS), *[(g, GA[g], GB[g], ROWS) for g in ('small', *STRESS)], ('traced', A['traced'], B['traced'], TRACED[:-2]+FREE), ('practice', A['practice'], B['practice'], [x for x in PRACTICE if x[0] != 'strokes'])]
    for g, x, y, keys in todo:
        for k, n in keys:
            c = boot(y, k, x, 99)
            if not c: continue
            v = V[g, k] = 'same' if c[1] <= 0 <= c[2] else 'WORSE' if c[0] > 0 else 'better'
            if g == 'everyday' or v != 'same': L.append(f"{g:9} {n:37}{num((boot(x, k, n=2) or [None])[0]):>8} ->{num((boot(y, k, n=2) or [None])[0]):>8}  {f'{c[0]:+.3g} [{c[1]:+.3g}, {c[2]:+.3g}]':>30}  {v}")
    up, down = ([n for k, n in ROWS if V.get(('everyday', k)) == w] for w in ('better', 'WORSE')); L.append(f"everyday: {len(up)} better, {len(down)} worse{' ('+'; '.join(down)+')' if down else ''}. Smoother ink that cuts corners, trails the pen or leaves more of the path without ink is not a gain")
    fa, fb = A['ghosts'].get('finger'), B['ghosts'].get('finger')
    if fa and fb: L.append(f"finger alone: {fa['count']} false marks, {num(fa['mm'])} mm -> {fb['count']}, {num(fb['mm'])} mm")
    return '\n'.join(L), V

# deliberately bad builds: no smoothing anywhere, and far too much of it
A1, A2 = '(.15+.5*MIN(1,p/100))', '(.15+.5*MIN(1,p[i].f/100))'
VARIANTS = {'jagged': [('PencilPad.m', A1, '(1)'), ('PencilPad.m', A2, '(1)'), ('Ink.h', 'clean(s,.8)', 'clean(s,0)'), ('Ink.h', 'clean(u,.4)', 'clean(u,0)')],
            'oversmooth': [('PencilPad.m', A1, '(.2*(.15+.5*MIN(1,p/100)))'), ('PencilPad.m', A2, '(.2*(.15+.5*MIN(1,p[i].f/100)))'), ('Ink.h', 'clean(s,.8)', 'clean(s,3)'), ('Ink.h', 'clean(u,.4)', 'clean(u,3)')]}

def rulers(tmp):
    """The measures on ink whose error is known: perfect, slid 1 mm, shaken, corners cut, one end missing."""
    q, _ = sim.params(); truth = sim.make('zigzags', 77, 30, q, os.path.join(tmp, 'rulers.csv')); rng = np.random.default_rng(3); r = {}
    def ink_of(change): S = []; [S.append(dict(t0=g['t'][0], t1=g['t'][-1], D=np.c_[p, p[:, 0]], A=np.c_[p], P=np.c_[np.interp(ink.arc(p)/ink.arc(p)[-1], ink.arc(g['xy'])/ink.arc(g['xy'])[-1], g['t']), p, p, p[:, 0]])) for g in truth for p in [change(ink.even(g['xy'], .4))]]; return dict(S=S, V=np.zeros((0, 6)))
    def blur(p): return np.c_[tuple(np.convolve(np.pad(p[:, i], 12, 'edge'), np.ones(25)/25, 'valid') for i in (0, 1))]
    for n, c in (('perfect', lambda p: p), ('slid 1 mm', lambda p: p+[.6, .8]), ('shaken 0.2 mm', lambda p: p+rng.normal(0, .2, p.shape)), ('corners cut', blur), ('last 5 mm gone', lambda p: p[:-13])):
        x = ink.against(truth, ink_of(c))[0]; r[n] = {k: float(np.nanmean([y.get(k, np.nan) for y in x])) for k in ('dist', 'back', 'wobble', 'turning', 'corner', 'start', 'end', 'missing')}
    p = r['perfect']; ok = {'perfect ink scores nothing': p['dist'] < .01 and p['back'] < .05 and p['wobble'] < .02 and abs(p['turning']) < 15 and p['corner'] < .15 and p['start'] < .01 and p['end'] < .01, 'slid ink: start and end off by 1 mm': abs(r['slid 1 mm']['start']-1) < .01 and abs(r['slid 1 mm']['end']-1) < .01 and .3 < r['slid 1 mm']['dist'] < 1,
        'shaken ink: only wobble and turning rise': .1 < r['shaken 0.2 mm']['wobble'] < .3 and r['shaken 0.2 mm']['turning'] > 5*max(1, p['turning']) and r['shaken 0.2 mm']['corner'] < .4, 'cut corners: only corners rise': r['corners cut']['corner'] > 1 and r['corners cut']['wobble'] < .05, 'missing end: end off by 5 mm': 4.5 < r['last 5 mm gone']['end'] < 5.5}; return r, ok

def prove(tmp):
    r, ok = rulers(tmp); print('1. The measures, on ink with a known fault'); [print(f'   {n:16}'+'  '.join(f'{k} {num(v)}' for k, v in x.items())) for n, x in r.items()]
    now = build(REPO, tmp); A = score(now, tmp, SETS['tune']); B = score(now, tmp, SETS['tune']); ok['same numbers twice'] = A['id'] == B['id']; print(f"\n2. Scored twice: {A['id']} and {B['id']}\n\n3. Bad builds against the current one")
    # Distance from ink to path does NOT get worse with over-smoothing (tried, it failed): short, cut ink still lies near the path. Path to ink does.
    want = {'jagged': dict(worse=[('everyday', 'wobble'), ('everyday', 'turning'), ('practice', 'wobble'), ('practice', 'turning'), ('traced', 'wobble')], notworse=[('everyday', 'corner'), ('everyday', 'lag')]), 'oversmooth': dict(worse=[('everyday', 'corner'), ('everyday', 'lag'), ('everyday', 'back'), ('small', 'corner'), ('practice', 'readings'), ('traced', 'readings')], notworse=[('everyday', 'wobble')])}
    for n, w in want.items():
        X = score(build(REPO, tmp, VARIANTS[n]), tmp, SETS['tune']); t, V = compare(A, X, 'current', n); print('\n'.join(l for l in t.splitlines() if l[:9].strip() in ('everyday', 'traced', 'practice') or '->' in l[:30]), '\n')
        for g, k in w['worse']:
            if (g, k) in V: ok[f'{n}: {g} {k} is worse'] = V[g, k] == 'WORSE'
        for g, k in w['notworse']: ok[f'{n}: {g} {k} is not worse'] = V[g, k] != 'WORSE'
        save(X, n)
    save(A, 'current'); [print('  pass ' if v else '  FAIL ', k) for k, v in ok.items()]; return all(ok.values())

def costs(app, tmp):
    """Switches one source of error off at a time on the same strokes: what gets better was that source's cost."""
    keys = ('dist', 'shape', 'back', 'wobble', 'turning', 'corner', 'start', 'end', 'false', 'lost', 'settle'); fam = [f for f in sim.FAMILIES if f != 'finger']; full = score(app, tmp, SETS['tune'], real=False, families=fam); G = groups(full)
    names = dict(noise='noise of the push centre', round='push in whole numbers', wander='finger weight wander', roll='finger rolling', drop='finger lighter as pen lands', click='the click', spike='wild readings'); tests = [((), 'everything on')]+[((k,), 'without '+n) for k, n in names.items()]+[(sim.OFF, 'without all: the app alone')]
    for g in ('everyday', 'light', 'early', 'click'):
        print(f'{g:30}'+''.join(f'{k:>9}' for k in keys))
        for off, n in tests:
            key = '+'.join(off); R = cache.get(key) if (cache := costs.__dict__.setdefault('seen', {'': full})) else None
            if R is None: R = cache[key] = score(app, tmp, SETS['tune'], off, real=False, families=fam)
            print(f'  {n:28}'+''.join(f"{num((boot(groups(R)[g], k, n=2) or [None])[0]):>9}" for k in keys))

def save(R, name): os.makedirs(OUT, exist_ok=True); p = os.path.join(OUT, name+'.json'); t = f'{p}.{os.getpid()}'; json.dump(R, open(t, 'w')); os.replace(t, p); return p

def main():
    warnings.simplefilter('ignore', RuntimeWarning); a = argparse.ArgumentParser(prog='eval/run.sh'); a.add_argument('what', nargs='?', default='score', choices=('score', 'compare', 'prove', 'costs', 'fit')); a.add_argument('files', nargs='*'); a.add_argument('--src', default=REPO); a.add_argument('--name'); a.add_argument('--held', action='store_true'); a.add_argument('--full', action='store_true'); a = a.parse_args(); here = os.environ.get('EVAL_FROM', '.'); a.src = os.path.realpath(os.path.join(here, a.src)); a.name = (a.name or os.path.basename(a.src))+('-full' if a.full else ''); trials = FULL if a.full else TRIALS
    if a.what == 'compare':
        A, B = (json.load(open(os.path.join(here, f) if os.path.isfile(os.path.join(here, f)) else os.path.join(OUT, f+'.json'))) for f in a.files); print(compare(A, B, *(os.path.basename(f) for f in a.files))[0]); return 0
    with tempfile.TemporaryDirectory(prefix='pencil-eval-') as tmp:
        if a.what == 'prove': return 0 if prove(tmp) else 1
        app = build(a.src, tmp)
        if a.what == 'costs': costs(app, tmp); return 0
        if a.what == 'fit':
            import fit; logs = {}
            for p in REAL:
                if os.path.exists(os.path.join(DATA, p)): n = os.path.basename(p)[:-4]; logs[n] = shutil.copyfile(os.path.join(DATA, p), os.path.join(tmp, n+'.csv'))
            if not logs: raise SystemExit('no recordings here: the generic numbers in sim.py are used')
            fit.fit(app, logs, tmp); return 0
        z = time.time(); R = score(app, tmp, SETS['held' if a.held else 'tune'], trials=trials); R['set'] = 'held' if a.held else 'tune'; p = save(R, a.name+('-held' if a.held else '')); print(table(R)); print(f'{time.time()-z:.0f} s, saved to {os.path.relpath(p, REPO)}')
        if a.held:
            f = os.path.join(OUT, 'held-out-uses.txt'); open(f, 'a').write(f"{time.strftime('%Y-%m-%d %H:%M')} {a.name} {R['id']}\n"); print(f'held-out set used {len(open(f).readlines())} times. Each look makes it worth less: use it once per finished change')
    return 0

if __name__ == '__main__': sys.exit(main())

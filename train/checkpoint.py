import sys;seed=int(sys.argv[1]);sys.argv=['x',str(seed)]
from feasibility import *
import data,collections
L=[(w,[q[:,:2] for q in s if len(q)>2]) for i,w,s in data.load(1) if i<78]
for art in (False,True):
    W=train(art);a=b=0;miss=collections.defaultdict(list)
    for c,s in L:
        p=prob(W,s);p[[C.index(z) for z in 'DT']]=0;t=[C[i] for i in np.argsort(-p)[:3]];a+=t[0]==c;b+=c in t
        if t[0]!=c: miss[c].append(t[0])
    print('seed',seed,'messy' if art else 'clean','first %d/78 (%.0f%%) top three %d/78 (%.0f%%)'%(a,a/.78,b,b/.78),' '.join(k+'>'+''.join(v) for k,v in sorted(miss.items())) if art else '')

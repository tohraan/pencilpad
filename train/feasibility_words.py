import sys;sys.argv=['x',sys.argv[1]]
from feasibility import *
import collections
D=[w.strip() for w in open('/usr/share/dict/words')];D=set(w for w in D if 1<len(w)<9 and all(c.lower() in C for c in w))|{'Dubai','Tohraan','live','in'}
B=collections.defaultdict(list)
for w in D:B[len(w)].append(w)
Ws=[train(True) for _ in range(3)]
for r in R:
    if not all(r['letters']):print(r['run'][-3:],r['word'],'a letter has no ink');continue
    P=[np.log(sum(prob(W,[np.array(q)[:,:2] for q in s if len(q)>2]) for W in Ws)/3+.003) for s in r['letters']]
    def lp(w):
        return sum(P[i][C.index(c if c in C else c.lower())] for i,c in enumerate(w))
    L=sorted(B[len(r['word'])],key=lambda w:-lp(w));print(r['run'][-3:],r['word'],'letters alone:',''.join(C[int(np.argmax(p))] for p in P),'| dictionary rank',L.index(r['word'])+1,'of',len(L),L[:4])

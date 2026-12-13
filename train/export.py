"""Train the release model on the practice sessions given and write model.bin + words.txt for the app.  python3 export.py 1,2 [key=value ...]"""
import sys,struct,numpy as np
from model import *
import loop
if __name__=='__main__':
    ses=tuple(map(int,sys.argv[1].split(',')));assert 3 not in ses,'session 3 is the exam'
    cfg=dict(CFG);dec=dict(DEC)
    for a in sys.argv[2:]:
        k,v=a.split('=');t=cfg if k in cfg else dec;t[k]=type(t[k])(v)
    L=[(w,V) for s in ses for i,w,V in loop.views(s,cfg['view']) if i<78];tr=[(w,S) for w,V in L for S in V];nets=[]
    for k in range(cfg['ens']):
        X,y=simset(cfg,k%3);P,q=personal(tr,cfg,np.random.default_rng(k+7));nets.append(fit(np.r_[X,P],np.r_[y,q],cfg,100*k))
    with open(ROOT/'model.bin','wb') as f:
        f.write(b'PPR1'+struct.pack('<4i',len(nets),nets[0][0].shape[0],cfg['hidden'],27));f.write(struct.pack('<6f',*[dec[k] for k in ('lm','junk','bonus','oov','oovc','gp')]))
        f.write(strokeprior(tr).astype('<f4').tobytes())
        for W in nets:
            for w in W: f.write(w.astype('<f4').tobytes())
    D=lexicon(['dubai','tohraan']);open(ROOT/'words.txt','w').write(''.join(f'{w} {p:.4f}\n' for w,p in D.items()));print('model.bin',len(nets),'nets',len(tr),'letters;',len(D),'words')

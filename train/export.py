"""Train the release model on the practice sessions given and write model.bin + words.txt for the app.  python3 export.py 1,2 [key=value ...]"""
import sys,struct,numpy as np
from sim import rs
from model import *
import loop,model
def hand(nets,L):
    """the writer's own alphabet: the sample of each letter the networks find clearest, smoothed, sized to sit on a line"""
    o=[];ln=lambda S:sum(np.hypot(*np.diff(q[:,:2],axis=0).T).sum() for q in S)
    for c in AZ:
        A=[V[0] if ln(V[0])>.8*ln(V[-1]) else V[-1] for w,V in L if w==c];F=np.array([feat(S) for S in A]);m=np.bincount([len(S) for S in A]).argmax()  # trimmed, unless trimming took a real piece
        d=[np.median(np.linalg.norm(F-f,axis=1))+(0 if len(S)==m else 9) for f,S in zip(F,A)];best=A[int(np.argmin(d))]                             # the most typical one
        if c in 'ij' and len(best)>1:                                                                                                         # a clean dot above the stem
            q=max(best,key=lambda q:np.ptp(q[:,1]));t=q[q[:,1].argmax()];h=np.ptp(q[:,1]);best=[q,np.array([[t[0]+.02*h*k,t[1]+.4*h,0,0] for k in range(6)])]
        Q=[]
        for q in best:
            q=rs(q[:,:2],48);e=np.pad(q,((4,4),(0,0)),'edge');g=np.exp(-.5*(np.arange(-4,5)/1.7)**2);g/=g.sum();Q.append(np.c_[np.convolve(e[:,0],g,'valid'),np.convolve(e[:,1],g,'valid')])
        P=np.concatenate(Q);lo,hi=P.min(0),P.max(0);b,t={**dict.fromkeys('bdfhkl',(0,1.75)),'t':(0,1.5),'i':(0,1.45),'j':(-.75,1.45),**dict.fromkeys('gpqy',(-.8,1))}.get(c,(0,1));k=(t-b)/max(hi[1]-lo[1],1e-6)
        for n,q in enumerate(Q):
            for x,y in q: o.append(f'{c} {n} {(x-lo[0])*k:.3f} {(y-lo[1])*k+b:.3f}\n')
    open(ROOT/'hand.txt','w').write(''.join(o))
if __name__=='__main__':
    ses=tuple(map(int,sys.argv[1].split(',')));assert 3 not in ses,'session 3 is the exam'
    cfg=dict(CFG);dec=dict(DEC)
    for a in sys.argv[2:]:
        k,v=a.split('=');t=cfg if k in cfg else dec;t[k]=type(t[k])(v)
    model.PATH=cfg['path']
    L=[(w,V) for s in ses for i,w,V in loop.views(s,cfg['view']) if i<78];tr=[(w,S) for w,V in L for S in V];nets=[]
    for k in range(cfg['ens']):
        X,y=simset(cfg,k%3);P,q=personal(tr,cfg,np.random.default_rng(k+7));nets.append(fit(np.r_[X,P],np.r_[y,q],cfg,100*k))
    with open(ROOT/'model.bin','wb') as f:
        f.write(b'PPR1'+struct.pack('<4i',len(nets),nets[0][0].shape[0],cfg['hidden'],27));f.write(struct.pack('<6f',*[dec[k] for k in ('lm','junk','bonus','oov','oovc','gp')]))
        f.write(strokeprior(tr).astype('<f4').tobytes())
        for W in nets:
            for w in W: f.write(w.astype('<f4').tobytes())
    hand(nets,L);D=lexicon(['dubai','tohraan']);open(ROOT/'words.txt','w').write(''.join(f'{w} {p:.4f}\n' for w,p in D.items()));print('model.bin',len(nets),'nets',len(tr),'letters;',len(D),'words')

"""Letter reader: simulated + personal strokes -> small network. Plus the word decoder. numpy only."""
import math,numpy as np
import sim as base
from pathlib import Path
from sim import rs
ROOT=Path(__file__).resolve().parent.parent
AZ='abcdefghijklmnopqrstuvwxyz';JUNK=26
CFG=dict(ens=3,sim=500,per=900,junk=4000,hidden=200,epochs=25,view='both',tail=1.0,path=32,inword=0.)  # best so far; EXPERIMENTS.md says why
PATH=0      # set from cfg['path']: points along the pen's route added to the picture, so direction and stroke order count
def route(S,n):
    """n points along the whole route, pen lifts included: place, heading, pen down or up"""
    P=np.concatenate(S);lo,hi=P.min(0),P.max(0);z=max((hi-lo).max(),1e-3);Q=[(q-(lo+hi)/2)/z*2 for q in S];A=np.concatenate(Q);up=np.zeros(len(A));i=0
    for q in Q[:-1]: i+=len(q);up[i]=1                                   # the step that arrives at point i was in the air
    st=np.hypot(*np.diff(A,axis=0).T);d=np.r_[0,np.cumsum(st)]+np.arange(len(A))*1e-9;u=np.linspace(0,d[-1],n)
    x=np.interp(u,d,A[:,0]);y=np.interp(u,d,A[:,1]);j=np.clip(np.searchsorted(d,u,'left'),1,len(A)-1) if len(A)>1 else np.zeros(n,int)
    dx=np.gradient(x);dy=np.gradient(y);h=np.hypot(dx,dy)+1e-6;return np.r_[x,y,dx/h,dy/h,up[j]]
def feat(S):
    S=[np.asarray(q)[:,:2] for q in S];return np.r_[base.feat(S),route(S,PATH)*.5] if PATH else base.feat(S)
def norm(S):
    P=np.concatenate(S)[:,:2];lo,hi=P.min(0),P.max(0);z=max(*(hi-lo),1e-6);return [(np.asarray(q)[:,:2]-lo)/z for q in S]
def augment(S,rng,tail):
    """a new believable version of a real letter"""
    A=np.array([[rng.uniform(.8,1.25),rng.normal(0,.12)],[rng.normal(0,.08),1]]);ph=rng.uniform(0,6.28,4);am=rng.uniform(0,.035);out=[]
    for q in norm(S):
        q=rs(q,max(12,min(60,len(q))))@A.T;q=q+am*np.c_[np.sin(4*q[:,1]+ph[0])+np.sin(7*q[:,0]+ph[1]),np.sin(4*q[:,0]+ph[2])+np.sin(7*q[:,1]+ph[3])]+rng.normal(0,.025,2)
        n=len(q)
        if rng.random()<.4: q=q[rng.integers(0,max(1,n//8)):]
        if rng.random()<.4: q=q[:len(q)-rng.integers(0,max(1,n//8))]
        for end in (0,1):
            if rng.random()<.2*tail:
                th=rng.choice([-.6,math.pi-.6])+rng.normal(0,.6);L=rng.exponential(.2);e=q[-1 if end else 0];t=e+np.outer(np.linspace(0,1,8)[1:],[math.cos(th)*L,math.sin(th)*L]);q=np.r_[q,t] if end else np.r_[t[::-1],q]
        if len(q)>16 and rng.random()<.06: k=rng.integers(5,len(q)-5);out.append(q[:k]);q=q[k:]
        out.append(q)
    return out
def simset(cfg,seed):
    f=ROOT/f"data/cache-sim{cfg['sim']}-{seed}{'-p%d'%cfg['path'] if cfg['path'] else ''}.npz"
    if f.exists(): z=np.load(f);return z['X'],z['y']
    X,y=_simset(cfg,seed);np.savez(f,X=X,y=y);return X,y
def _simset(cfg,seed):
    """features of simulated letters; does not depend on any personal data, so it is shared by all folds"""
    base.rng=np.random.default_rng(seed);return np.array([feat(base.sim(c,True)) for c in AZ for _ in range(cfg['sim'])],np.float32),np.repeat(np.arange(26),cfg['sim'])
def personal(L,cfg,rng):
    X=[];y=[];n=max(1,cfg['per']*26//max(1,len(L)))
    for c,S in L:
        for _ in range(n): X.append(feat(augment(S,rng,cfg['tail'])));y.append(AZ.index(c))
    if cfg['junk']:
        for _ in range(cfg['junk']):   # scraps of letters and two letters run together are not letters
            a=L[rng.integers(len(L))][1];b=L[rng.integers(len(L))][1];A=augment(a,rng,0);B=augment(b,rng,0)
            X.append(feat(A+[q+[rng.uniform(-.2,1.3),rng.uniform(-.2,.2)] for q in B]));y.append(JUNK)
    return np.array(X,np.float32),np.array(y)
def fit(X,y,cfg,seed):
    rng=np.random.default_rng(seed+99);K=27;H=cfg['hidden'];W=[rng.normal(0,.05,(X.shape[1],H)).astype('f'),np.zeros(H,'f'),rng.normal(0,.05,(H,K)).astype('f'),np.zeros(K,'f')];M=[w*0 for w in W];V=[w*0 for w in W];t=0
    for e in range(cfg['epochs']):
        o=rng.permutation(len(X))
        for b in range(0,len(o),128):
            j=o[b:b+128];x=X[j]*(rng.random((len(j),X.shape[1]))>.1);h=np.maximum(0,x@W[0]+W[1]);dr=(rng.random(h.shape)>.2)/.8;h=h*dr;k=h@W[2]+W[3];p=np.exp(k-k.max(1,keepdims=True));p/=p.sum(1,keepdims=True);p[np.arange(len(j)),y[j]]-=1;p/=len(j);gh=(p@W[2].T)*(h>0)*dr;t+=1
            for i,g in enumerate([x.T@gh,gh.sum(0),h.T@p,p.sum(0)]):
                M[i]=.9*M[i]+.1*g;V[i]=.999*V[i]+.001*g*g;W[i]=(W[i]-(.002*(1-e/cfg['epochs'])+5e-5)*(M[i]/(1-.9**t))/(np.sqrt(V[i]/(1-.999**t))+1e-8)).astype('f')
    return W
def logp(W,*V):
    if isinstance(W[0],list): return np.mean([logp(w,*V) for w in W],0)   # several networks vote
    """letter scores for one group of strokes, averaged over the views given (trimmed, untrimmed)"""
    if len(V)>1: return np.mean([logp(W,S) for S in V],0)
    S=V[0];
    k=np.maximum(0,feat(S)@W[0]+W[1])@W[2]+W[3];k=k-k.max();return k-np.log(np.exp(k).sum())

def lexicon(extra=()):
    D={}
    for l in open(ROOT/'data/words/english.txt'):      # subtitles word counts, kept only if the Mac's spell checker knows the word
        w,n,k=l.split();D[w]=int(n)/(8 if k=='c' else 1)
    T=sum(D.values());
    for w in extra: D[w]=max(D.get(w,0),2000)
    return {w:math.log(n/T) for w,n in D.items()}
def trie(D):
    R={}
    for w,p in D.items():
        n=R
        for c in w: n=n.setdefault(c,{})
        n['$']=p
    return R
DEC=dict(lm=.85,junk=-5.,bonus=0.,beam=300,maxg=3,gp=1.,oov=-10.,oovc=-6.)   # oov, oovc: cost of a word that is not in the dictionary, per word and per letter
def strokeprior(L):
    """how many strokes this person uses for each letter: log P(strokes | letter)"""
    P=np.full((26,4),.1);P[:,1]=.6
    for c,S in L: P[AZ.index(c),min(3,sum(len(q)>2 for q in S))]+=1
    return np.log(P/P.sum(1,keepdims=True))
def decode(W,S,T,dec=DEC,top=5,prior=None):
    """best words for a list of strokes, trying every way of grouping neighbours into letters"""
    V=S if isinstance(S,tuple) else (S,);ok=[i for i in range(len(V[0])) if len(V[0][i])>2];V=[[v[i] for i in ok] for v in V];n=len(ok);G={}
    for i in range(n):
        for g in range(1,dec['maxg']+1):
            if i+g<=n: G[i,g]=logp(W,*[v[i:i+g] for v in V])[:26]+(dec['gp']*prior[:,g] if prior is not None else 0)
    B=[[] for _ in range(n+1)];B[0]=[(0.,'',T)]
    for i in range(n):
        B[i]=sorted(B[i],key=lambda a:-a[0])[:dec['beam']]
        for sc,w,node in B[i]:
            B[i+1].append((sc+dec['junk'],w,node))
            for g in range(1,dec['maxg']+1):
                if (i,g) in G:
                    p=G[i,g]
                    for c,nx in node.items():
                        if c!='$': B[i+g].append((sc+max(p[AZ.index(c)],-14)+dec['bonus'],w+c,nx))
    R={}
    for sc,w,node in B[n]:
        if '$' in node: s=sc+dec['lm']*node['$'];R[w]=max(R.get(w,-1e9),s)
    F=[(0.,'')]+[None]*n                  # the letters exactly as read, for names and words the dictionary lacks
    for i in range(1,n+1):
        o=[(F[i-1][0]+dec['junk'],F[i-1][1])]
        for g in range(1,min(i,dec['maxg'])+1): k=int(np.argmax(G[i-g,g]));o.append((F[i-g][0]+max(G[i-g,g][k],-14)+dec['bonus']+dec['lm']*dec['oovc'],F[i-g][1]+AZ[k]))
        F[i]=max(o,key=lambda a:a[0])
    if n and F[n][1]: s=F[n][0]+dec['lm']*dec['oov'];R[F[n][1]]=max(R.get(F[n][1],-1e9),s)
    return sorted(R.items(),key=lambda a:-a[1])[:top]
def align(W,V,w,dec=DEC,prior=None):
    """cut a word whose text is known into its letters: [(letter, score, [strokes in each view])], leaving stray marks out"""
    ok=[i for i in range(len(V[0])) if len(V[0][i])>2];V=[[v[i] for i in ok] for v in V];n=len(ok);m=len(w);B={(0,0):(0.,None)}
    for i in range(n+1):
        for j in range(m+1):
            if (i,j) not in B: continue
            s=B[i,j][0];o=[((i+1,j),s+dec['junk'],None)] if i<n else []
            for g in range(1,dec['maxg']+1):
                if i+g<=n and j<m: k=AZ.index(w[j]);q=logp(W,*[v[i:i+g] for v in V])[k]+(dec['gp']*prior[k,g] if prior is not None else 0);o.append(((i+g,j+1),s+max(q,-14),(i,g,q)))
            for to,c,how in o:
                if to not in B or c>B[to][0]: B[to]=(c,((i,j),how))
    if (n,m) not in B: return []
    at=(n,m);R=[]
    while B[at][1]:
        fr,how=B[at][1]
        if how: i,g,q=how;R.append((w[fr[1]],float(q),[v[i:i+g] for v in V]))
        at=fr
    return R[::-1]

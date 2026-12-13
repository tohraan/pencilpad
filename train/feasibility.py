import json,math,re,sys,numpy as np
rng=np.random.default_rng(int(sys.argv[1]) if len(sys.argv)>1 else 0)
src=open('/Users/tohraan/Projects/pencil-trackpad/Trace.h').read()
G={m[0]:m[1] for m in re.findall(r"\{'(.)',[\d.]+,\"([^\"]+)\"\}",src)}
G.update({'c':"a .5 .5 .45 .5 50 310",'d':"A .45 .5 .4 .5 0 360 M .85 1.8 L .85 0",'f':"a .55 1.5 .3 .3 60 180 L .25 0 M 0 1 L .55 1",'g':"A .45 .5 .4 .5 0 360 M .85 1 L .85 -.4 a .45 -.4 .4 .35 0 -150",
'j':"M .3 1 L .3 -.4 a .05 -.4 .25 .3 0 -120 M .3 1.4 L .31 1.43",'k':"M .05 1.8 L .05 0 M .65 1 L .05 .45 L .7 0",'m':"M .05 1 L .05 0 M .05 .6 a .3 .6 .25 .4 180 0 L .55 0 M .55 .6 a .8 .6 .25 .4 180 0 L 1.05 0",
'p':"M .05 1 L .05 -.8 M .05 .5 a .45 .5 .4 .5 180 -180",'q':"A .45 .5 .4 .5 0 360 M .85 1 L .85 -.8",'s':"a .4 .75 .33 .25 40 270 a .4 .25 .35 .25 90 -140",'t':"M .3 1.6 L .3 0 M 0 1 L .65 1",
'w':"M 0 1 L .3 0 L .6 .9 L .9 0 L 1.2 1",'x':"M 0 1 L .75 0 M .75 1 L 0 0",'y':"M 0 1 L .4 .1 M .8 1 L .2 -.8",'z':"M 0 1 L .75 1 L 0 0 L .8 0"})
C=sorted(G)
def parse(s):
    t=s.split();i=0;S=[]
    while i<len(t):
        c=t[i];k=6 if c in'Aa' else 2;v=list(map(float,t[i+1:i+1+k]));i+=1+k
        P=[v] if k==2 else [[v[0]+v[2]*math.cos(a),v[1]+v[3]*math.sin(a)] for a in np.radians(np.linspace(v[4],v[5],24))]
        if c in'MA' or not S:S.append([])
        S[-1]+=P
    return [rs(np.array(s),24) for s in S]
def rs(p,n):
    d=np.r_[0,np.cumsum(np.hypot(*np.diff(p,axis=0).T))];
    if d[-1]<1e-9:return np.repeat(p[:1],n,0)
    u=np.linspace(0,d[-1],n);return np.c_[np.interp(u,d,p[:,0]),np.interp(u,d,p[:,1])]
T={c:parse(G[c]) for c in C}
def sim(c,art):
    A=np.array([[rng.uniform(.75,1.3),rng.normal(0,.15)],[rng.normal(0,.08),1]]);ph=rng.uniform(0,6.28,4);am=rng.uniform(0,.07);out=[]
    tgt=np.array([rng.uniform(.6,3),-rng.uniform(.3,2)])  # resting finger: down and right
    for s in T[c]:
        q=s@A.T;q=q+am*np.c_[np.sin(3*q[:,1]+ph[0])+np.sin(5*q[:,0]+ph[1]),np.sin(3*q[:,0]+ph[2])+np.sin(5*q[:,1]+ph[3])]+rng.normal(0,.04,2)
        if rng.random()<.1:q=q[::-1]
        if art:
            g=tgt-q.mean(0);g/=np.hypot(*g);q=q+np.outer(np.linspace(0,1,24)**2,g)*rng.normal(0,.12)
            for end in(0,1):
                if rng.random()<.45:
                    th=math.atan2(g[1],g[0])+(math.pi if rng.random()<.5 else 0)+rng.normal(0,.5);L=rng.exponential(.3);e=q[-1 if end else 0];tail=e+np.outer(np.linspace(0,1,8)[1:],[math.cos(th)*L,math.sin(th)*L]);q=np.r_[q,tail] if end else np.r_[tail[::-1],q]
            q=q+rng.normal(0,.015,q.shape)
            if rng.random()<.12:k=rng.integers(4,len(q)-4);out.append(q[:k]);q=q[k:]
        out.append(q)
    if art and rng.random()<.2:e=out[rng.integers(len(out))][0]+rng.normal(0,.15,2);out.append(np.array([e,e+rng.normal(0,.25,2)]))
    return out
N=14
def feat(S):
    P=np.concatenate(S);lo,hi=P.min(0),P.max(0);z=max((hi-lo).max(),1e-3);m=np.zeros((5,N,N));asp=(hi-lo)/z
    for s in S:
        L=np.hypot(*np.diff(s,axis=0).T).sum()/z;q=(rs(np.asarray(s),max(3,int(L*40)))-(lo+hi)/2)/z*(N-3)+(N-1)/2;d=np.gradient(q,axis=0);a=np.arctan2(d[:,1],d[:,0])
        W=np.stack([np.maximum(0,np.cos(a-k*np.pi/4)**2-.5)*2 for k in range(4)]+[np.ones(len(q))*.5])
        i=np.floor(q).astype(int);f=q-i
        for dx in(0,1):
            for dy in(0,1):
                w=(f[:,0] if dx else 1-f[:,0])*(f[:,1] if dy else 1-f[:,1])
                for k in range(5):np.add.at(m[k],(np.clip(i[:,1]+dy,0,N-1),np.clip(i[:,0]+dx,0,N-1)),w*W[k])
    return np.r_[np.sqrt(m).ravel(),asp*2,len(S)*.3]
def train(art,n=700,ep=25):
    X=np.array([feat(sim(c,art)) for c in C for _ in range(n)],np.float32);y=np.repeat(np.arange(len(C)),n);H=200
    W=[rng.normal(0,.05,(X.shape[1],H)).astype(np.float32),np.zeros(H,np.float32),rng.normal(0,.05,(H,len(C))).astype(np.float32),np.zeros(len(C),np.float32)];M=[w*0 for w in W];V=[w*0 for w in W];t=0
    for e in range(ep):
        o=rng.permutation(len(X))
        for b in range(0,len(o),128):
            j=o[b:b+128];x=X[j]*(rng.random((len(j),X.shape[1]))>.1);h=np.maximum(0,x@W[0]+W[1]);k=h@W[2]+W[3];p=np.exp(k-k.max(1,keepdims=True));p/=p.sum(1,keepdims=True);p[np.arange(len(j)),y[j]]-=1;p/=len(j);gh=(p@W[2].T)*(h>0);t+=1
            for i,g in enumerate([x.T@gh,gh.sum(0),h.T@p,p.sum(0)]):
                M[i]=.9*M[i]+.1*g;V[i]=.999*V[i]+.001*g*g;W[i]-=(.002*(1-e/ep)+1e-4)*(M[i]/(1-.9**t))/(np.sqrt(V[i]/(1-.999**t))+1e-8)
    return W
def prob(W,S):
    k=np.maximum(0,feat(S)@W[0]+W[1])@W[2]+W[3];p=np.exp(k-k.max());return p/p.sum()
R=json.load(open('/Users/tohraan/Projects/pencil-trackpad/data/traced.json'));Q=[(r['run'][-3:],c,[np.array(q)[:,:2]/[1,1] for q in s if len(q)>2]) for r in R for c,s in zip(r['word'],r['letters']) if s]
if __name__=='__main__':
    for art in(False,True):
        W=train(art);t1=t3=0;o=[]
        for r,c,s in Q:
            p=prob(W,s);top=[C[i] for i in np.argsort(-p)[:3]];t1+=top[0]==c;t3+=c in top;o.append(c+'>'+''.join(top))
        sy=np.mean([np.argmax(prob(W,sim(c,True)))==i for i,c in enumerate(C) for _ in range(30)])
        print('trained on','messy' if art else 'clean','strokes: real top1 %d/%d top3 %d/%d | simulated messy %.0f%%'%(t1,len(Q),t3,len(Q),100*sy),' '.join(o))

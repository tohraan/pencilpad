"""One round: python3 loop.py "what changed" key=value ...   Cross-validated letters (hold out a whole round of 26) and words never trained on."""
import os,sys,json,time,collections,hashlib,pickle,numpy as np,data,model
from model import *
from concurrent.futures import ProcessPoolExecutor
def views(s,v):
    """[(item, text, (strokes in view 1, strokes in view 2))]"""
    T=data.load(s);N=data.load(f'{s}-notrim');return [(i,w,{'trim':(a,),'raw':(b,),'both':(a,b)}[v]) for (i,w,a),(_,_,b) in zip(T,N) if len(a)==len(b)]
WF=4   # words are scored in this many parts, when letters cut from the other words are used for training
def net(cfg,seed,ses,tr,fold):
    key=ROOT/('data/net-'+hashlib.md5(repr((data.SET,sorted((k,v) for k,v in cfg.items() if k!='inword'),seed,ses,[(c,len(q)) for c,S in tr for q in S])).encode()).hexdigest()[:12]+'.pkl')
    if key.exists(): return pickle.load(open(key,'rb'))
    X,y=simset(cfg,seed)
    if cfg['per']: P,q=personal(tr,cfg,np.random.default_rng(seed+7));X=np.r_[X,P];y=np.r_[y,q]
    W=fit(X,y,cfg,seed) if cfg['ens']==1 else [fit(X,y,cfg,seed+100*k) for k in range(cfg['ens'])]
    pickle.dump(W,open(key,'wb'));return W
def job(a):
    cfg,dec,seed,fold,ses=a;model.PATH=cfg['path'];D=[(s,*x) for s in ses for x in views(s,cfg['view'])];L=[((s,i//26),w,S) for s,i,w,S in D if i<78];rnds=sorted({r for r,_,_ in L})
    hold=rnds[fold] if fold<len(rnds) else None;tr=[(w,S) for r,w,V in L if r!=hold for S in V];W=net(cfg,seed,ses,tr,fold);words=None
    if hold is None and cfg['inword']:      # letters cut out of the words that are not being scored; good cuts only
        f=fold-len(rnds);A=[x for x in D if x[1]>=78];words=[x for n,x in enumerate(A) if n%WF==f];pr=strokeprior(tr)
        more=[(c,S) for n,x in enumerate(A) if n%WF!=f for c,q,V in align(W,x[3],x[2],dec,pr) if q>-cfg['inword'] for S in V];W=net(cfg,seed,ses,tr+more,fold)
    return score(W,cfg,dec,seed,hold,L,words or D,tr)
def score(W,cfg,dec,seed,hold,L,D,tr):
    if hold is not None: return 'L',seed,[(w,[AZ[k] for k in np.argsort(-logp(W,*V)[:26])[:3]]) for r,w,V in L if r==hold]
    T=trie(lexicon(['dubai','tohraan']));pr=strokeprior(tr);return 'W',seed,[(w,[z for z,_ in decode(W,S,T,dec,prior=pr)]) for s,i,w,S in D if i>=78]
def run(cfg,dec,seeds=3,ses=(1,)):
    J=[(cfg,dec,s,f,ses) for s in range(seeds) for f in range(3*len(ses)+(WF if cfg['inword'] else 1))];L=collections.defaultdict(list);Wd=collections.defaultdict(list)
    with ProcessPoolExecutor(6) as ex:
        for k,s,r in ex.map(job,J): (L if k=='L' else Wd)[s]+=r
    return L,Wd
def edits(a,b):
    r=list(range(len(b)+1))
    for i,x in enumerate(a,1):
        p,r[0]=r[0],i
        for j,y in enumerate(b,1): p,r[j]=r[j],min(r[j]+1,r[j-1]+1,p+(x!=y))
    return r[-1]
def show(L,Wd):
    n=len(L[0]);m=len(Wd[0]);a=[sum(t[0]==w for w,t in L[s]) for s in L];b=[sum(w in t for w,t in L[s]) for s in L];c=[sum(bool(t) and t[0]==w for w,t in Wd[s]) for s in Wd];d=[sum(w in t[:3] for w,t in Wd[s]) for s in Wd]
    bad=collections.Counter(f'{w}>{t[0]}' for s in L for w,t in L[s] if t[0]!=w)
    print(f'letters first {a} of {n} ({np.mean(a)/n:.0%}) | top three {b} ({np.mean(b)/n:.0%}) | words first {c} of {m} | top three {d}')
    cer=[sum(edits(w,t[0] if t else '') for w,t in Wd[s])/sum(len(w) for w,_ in Wd[s]) for s in Wd];print('in words: wrong characters',' '.join(f'{v:.0%}' for v in cer),'| wrong words',' '.join(f'{1-v/m:.0%}' for v in c));print('mix-ups',' '.join(f'{k}x{v}' for k,v in bad.most_common(14)))
    Wd={s:sorted(v,key=lambda a:a[0]) for s,v in Wd.items()}
    for (w,_),*ts in zip(Wd[0],*[[t for _,t in Wd[s]] for s in Wd]): print('  ',w,'->',' | '.join(','.join(t[:3]) for t in ts))
    return dict(first=[int(v) for v in a],top3=[int(v) for v in b],n=n,words=[int(v) for v in c],words3=[int(v) for v in d],m=m,cer=[round(v,3) for v in cer])
if __name__=='__main__':
    cfg=dict(CFG);dec=dict(DEC);ses=(1,)
    for a in sys.argv[2:]:
        k,v=a.split('=')
        if k=='ses': ses=tuple(map(int,v.split(',')));continue
        t=cfg if k in cfg else dec;t[k]=type(t[k])(v)
    t0=time.time();r=show(*run(cfg,dec,ses=ses));print(f'{time.time()-t0:.0f}s')
    open(ROOT/'data/rounds.jsonl','a').write(json.dumps(dict(what=sys.argv[1],set=data.SET,cfg=cfg,dec=dec,ses=ses,**r))+'\n')

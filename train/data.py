"""Cleaned practice strokes: [(item, text, [stroke as Nx4 array x_mm,y_mm,push,t])]"""
import collections,os,numpy as np
from pathlib import Path
ROOT=Path(__file__).resolve().parent.parent
SET=os.environ.get('SET','fix')   # fix: finger weight change taken out of the strokes (--refix).  SET= for the strokes as first exported
def load(s):
    I=collections.OrderedDict()
    for l in open(ROOT/f"data/{SET}/s{s}.csv"):
        i,w,k,t,x,y,f=l.strip().split(',');I.setdefault((int(i),w),collections.OrderedDict()).setdefault(int(k),[]).append((float(x),float(y),float(f),float(t)))
    return [(i,w,[np.array(q) for q in v.values()]) for (i,w),v in I.items()]

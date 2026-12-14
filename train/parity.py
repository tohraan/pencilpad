"""Does the app read exactly like the trainer? python3 parity.py 1   Fails if any answer differs."""
import sys,struct,subprocess,numpy as np,loop,model as m
s=int(sys.argv[1]);b=(m.ROOT/'model.bin').read_bytes();n,d,h,k=struct.unpack('<4i',b[4:20]);v=np.frombuffer(b[44:],'<f4');prior=v[:104].reshape(26,4);v=v[104:];nets=[];m.PATH=m.CFG['path']
for _ in range(n):
    W=[]
    for sh in ((d,h),(h,),(h,k),(k,)): z=int(np.prod(sh));W.append(v[:z].reshape(sh));v=v[z:]
    nets.append(W)
T=m.trie(m.lexicon(['dubai','tohraan']));A={int(l.split(',')[0]):l.strip().split(',') for l in subprocess.run([m.ROOT/'PencilPad','--read',m.ROOT/f'practice/session-{s}.csv'],capture_output=True,text=True).stdout.splitlines()}
D=[];worst=0;diff=0;right=0
for i,w,V in loop.views(s,'both'):
    g=m.logp(nets,*[[q for q in x if len(q)>2][:1] for x in V])[:26]+prior[:,1];e=np.abs(g-np.array(A[i][3].split(),float)).max();D.append((round(float(e),3),i,w));worst=max(worst,e)
    py=[z for z,_ in m.decode(nets,V,T,prior=prior)];c=A[i][2].split()
    if py!=c: diff+=1;print('differs',w,py,c)
print('items',len(A),'| largest letter-score difference %.4f'%worst,'| different answers',diff)
D.sort();print('median',D[len(D)//2][0],'largest',D[-4:])
sys.exit(int(diff>0 or worst>.01))

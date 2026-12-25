import numpy as np, wave, os, sys
from scipy.signal import lfilter
SR=22050; NY=SR/2*0.95
out=sys.argv[1]; os.makedirs(out,exist_ok=True)
rng=np.random.default_rng(1225)
def save(name,x):
    x=np.clip(x,-1,1); d=(x*32767).astype('<i2')
    with wave.open(os.path.join(out,name),'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(d.tobytes())
    print(name, round(len(d)/SR,2),'s peak',round(float(np.abs(x).max()),3))
def coef(kind,fc,q):
    w0=2*np.pi*fc/SR; c=np.cos(w0); s=np.sin(w0)
    if kind=='lp': al=s/(2*10**(q/20)); b=[(1-c)/2,1-c,(1-c)/2]
    else: al=s/(2*q); b=[al,0,-al]
    a=[1+al,-2*c,1-al]; return np.array(b)/a[0], np.array(a)/a[0]
def hiss(dur):
    N=int(dur*SR); k=np.arange(N)/SR; b,a=coef('bp',4200,0.8)
    return lfilter(b,a,rng.uniform(-1,1,N))*0.28*(0.001/0.28)**(k/dur)
def saw_var(freq):  # band-limited sawtooth with a changing frequency (per-sample Hz)
    ph=2*np.pi*np.cumsum(freq)/SR; s=np.zeros_like(ph); k=1
    while k*freq.min() < NY:
        s+=np.where(k*freq<NY,1.0,0.0)*(-1)**(k+1)*np.sin(k*ph)/k; k+=1
    return s*2/np.pi
def lp_var(x,fc,qdb):  # biquad low-pass with per-sample cutoff
    y=np.zeros_like(x); x1=x2=y1=y2=0.0
    for i in range(len(x)):
        b,a=coef('lp',fc[i],qdb)
        yi=b[0]*x[i]+b[1]*x1+b[2]*x2-a[1]*y1-a[2]*y2
        x2,x1=x1,x[i]; y2,y1=y1,yi; y[i]=yi
    return y
def smooth(target,tau,x0):
    a=1-np.exp(-1/(SR*tau)); y=np.empty_like(target); v=x0
    for i in range(len(target)): v+=a*(target[i]-v); y[i]=v
    return y
def engine_from_q(q,c):
    lp=smooth(170*(0.45+0.55*q),0.35,170*(0.45+0.55*q[0]))
    sf=smooth(36*(0.3+0.7*q),0.35,36*(0.3+0.7*q[0]))
    pf=smooth(np.maximum(1.2,6.5*q),0.35,max(1.2,6.5*q[0]))
    gt=np.where(q>0,0.15*np.minimum(1.3,0.35+0.65*q+c),0.0)
    g=smooth(gt,0.15,0.0)
    src=rng.uniform(-1,1,len(q))+0.35*saw_var(sf)
    y=lp_var(src,lp,1.0)
    y*=0.6+0.45*np.sin(2*np.pi*np.cumsum(pf)/SR)
    return y*g
# --- wheel squeal loop, 2 s seamless (noise tile filtered in steady state)
L=2*SR; n=np.tile(rng.uniform(-1,1,L),3)
b1,a1=coef('bp',2700,28); b2,a2=coef('bp',4100,35)
sq=(lfilter(b1,a1,n)+lfilter(b2,a2,n))[L:2*L]*2.2
save('brake_squeal_loop.wav',sq)
# --- emergency brake
save('emergency_brake.wav',hiss(2.2))
save('emergency_release.wav',hiss(1.6))
# --- engine start: 8 s
N=8*SR; t=np.arange(N)/SR; q=np.zeros(N); v=0.0
for i in range(N):
    tt=t[i]
    if tt<2.4: v+=4*(0.38-v)/SR
    elif tt<4.5: v+=4*(1.25-v)/SR
    else: v+=1.5*(1.0-v)/SR
    q[i]=v
c=np.where(t<2.4,0.2,0.0)
y=engine_from_q(q,c)
sg=smooth(np.where(t<2.4,0.05,0.0),0.05,0.0)
y+=lfilter(*coef('lp',900,1.0),saw_var(np.full(N,210.0)))*sg
save('startup.wav',y)
# --- shutdown: 8 s wind-down, then thump + 0.8 s hiss
N=int(8.9*SR); t=np.arange(N)/SR
q=np.where(t<8,np.clip(1-t/8,0,1)**0.8,0.0)
y=engine_from_q(q,np.zeros(N))
k0=8*SR; nt=int(0.35*SR); kt=np.arange(nt)/SR
thump=lfilter(*coef('bp',140,0.8),rng.uniform(-1,1,nt))*0.7*(0.001/0.7)**(kt/0.35)
y[k0:k0+nt]+=thump; h=hiss(0.8); y[k0:k0+len(h)]+=h[:N-k0]
save('shutdown.wav',y)

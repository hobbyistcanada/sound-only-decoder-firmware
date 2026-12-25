import numpy as np, wave, os, sys
from scipy.signal import lfilter
SR=22050
out=sys.argv[1]; os.makedirs(out,exist_ok=True)
rng=np.random.default_rng(2026)
def saw(f,t):
    s=np.zeros_like(t); k=1
    while f*k < SR/2*0.95:
        s+=(-1)**(k+1)*np.sin(2*np.pi*f*k*t)/k; k+=1
    return s*2/np.pi
def biquad(kind,fc,q):
    w0=2*np.pi*fc/SR; c=np.cos(w0); s=np.sin(w0)
    if kind=='lp':   # Web Audio lowpass: Q in dB
        al=s/(2*10**(q/20)); b=[(1-c)/2,1-c,(1-c)/2]
    else:            # Web Audio bandpass: Q linear, 0 dB peak
        al=s/(2*q); b=[al,0,-al]
    a=[1+al,-2*c,1-al]
    return np.array(b)/a[0], np.array(a)/a[0]
def save(name,x):
    x=np.clip(x,-1,1); d=(x*32767).astype('<i2')
    with wave.open(os.path.join(out,name),'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(d.tobytes())
    print(name, round(len(d)/SR,2),'s peak',round(float(np.abs(x).max()),3),'rms',round(float(np.sqrt((x**2).mean())),3))
# 2 s loop: saw (36+6n Hz) and pulse (6.5+1.5n Hz) both make whole cycles in 2 s;
# the noise is a 2 s tile filtered in steady state, so the loop repeats exactly.
L=2*SR; t=np.arange(L)/SR
for n in range(9):
    noise=rng.uniform(-1,1,L)
    src=noise+0.35*saw(36+6*n,t)
    b,a=biquad('lp',170+48*n,1.0)
    y=lfilter(b,a,np.tile(src,3))[L:2*L]       # middle tile = periodic steady state
    y*=0.6+0.45*np.sin(2*np.pi*(6.5+1.5*n)*t)
    y*=0.15+0.028*n
    save('idle_loop.wav' if n==0 else f'notch{n}_loop.wav', y)
for name,dur in [('brake_apply.wav',0.5),('brake_release.wav',0.9)]:
    N=int(dur*SR); k=np.arange(N)/SR
    b,a=biquad('bp',4200,0.8)
    y=lfilter(b,a,rng.uniform(-1,1,N))*0.28*(0.001/0.28)**(k/dur)
    save(name,y)

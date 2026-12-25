import numpy as np, wave, os, sys
SR=22050
out=sys.argv[1]; os.makedirs(out,exist_ok=True)
# integer-Hz detune (0.16-0.32% up, inside the 0-0.4% recipe) -> exact 1 s period, seamless loop
freqs=[312,371,416,495,623]
def saw(f,t):  # band-limited sawtooth, peak ~1 (like Web Audio)
    s=np.zeros_like(t); k=1
    while f*k < SR/2*0.95:
        s+=(-1)**(k+1)*np.sin(2*np.pi*f*k*t)/k; k+=1
    return s*2/np.pi
def biquad_lp(x,fc,qdb):
    w0=2*np.pi*fc/SR; alpha=np.sin(w0)/(2*10**(qdb/20)); c=np.cos(w0)
    b0=(1-c)/2; b1=1-c; b2=b0; a0=1+alpha; a1=-2*c; a2=1-alpha
    b=np.array([b0,b1,b2])/a0; a=np.array([1,a1/a0,a2/a0])
    from scipy.signal import lfilter
    return lfilter(b,a,x)
def save(name,x):
    x=np.clip(x,-1,1); d=(x*32767).astype('<i2')
    with wave.open(os.path.join(out,name),'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(d.tobytes())
    print(name, len(d)/SR, 's peak', round(float(np.abs(x).max()),3))
T=6.0; t=np.arange(int(T*SR))/SR
src=sum(0.2*saw(f,t) for f in freqs)
def env_seg(segs):  # list of (duration, target, tau) exponential approaches
    g=np.zeros(len(t)); cur=0.0; i=0
    for dur,tgt,tau in segs:
        n=int(round(dur*SR)); k=np.arange(n)/SR
        g[i:i+n]=tgt+(cur-tgt)*np.exp(-k/tau); cur=g[i+n-1]; i+=n
    g[i:]=cur; return g
A=0.30   # attack part length
# horn_start: press at t=0
y=biquad_lp(src*env_seg([(T,0.42,0.05)]),2300,0.6)
save('horn_start.wav',y[:int(A*SR)])
# horn_loop: steady, one exact 1 s period whose phase continues from horn_start
save('horn_loop.wav',y[int((A+3)*SR):int((A+4)*SR)])
# horn_end: release right where a loop ends (same phase as A)
rel=3+A
y2=biquad_lp(src*env_seg([(rel,0.42,0.05),(T-rel,0.0,0.09)]),2300,0.6)
save('horn_end.wav',y2[int(rel*SR):int((rel+0.6)*SR)])
def held(hold):
    y3=biquad_lp(src*env_seg([(hold,0.42,0.05),(T-hold,0.0,0.09)]),2300,0.6)
    return y3[:int((hold+0.6)*SR)]
save('horn_full.wav',held(2.0))
save('horn_short.wav',held(0.6))
# bell
parts=[(830,.16),(1245,.08),(1990,.09),(2710,.04)]
n9=int(0.9*SR); tk=np.arange(n9)/SR
strike=sum(g*(0.0008/g)**(tk/0.9)*np.sin(2*np.pi*f*tk) for f,g in parts)
save('bell_strike.wav',strike)
step=int(round(0.62*SR)); N=4; L=N*step
loop=np.zeros(L)
for k in range(N):
    idx=(k*step+np.arange(n9))%L   # tail of the last strike wraps to the start: seamless
    np.add.at(loop,idx,strike)
save('bell_loop.wav',loop)

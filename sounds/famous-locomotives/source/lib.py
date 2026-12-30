import numpy as np, soundfile as sf
from scipy import signal
SR=22050
def rd(p):
    x,s=sf.read(p); 
    if x.ndim>1:x=x.mean(1)
    if s!=SR: x=signal.resample_poly(x,SR,s) if s!=44100 else signal.resample_poly(x,1,2)
    return x
def psd(x,n=16384):
    f,p=signal.welch(x,SR,nperseg=min(n,len(x)),noverlap=min(n,len(x))//2); return f,p
B=[(20,60),(60,120),(120,250),(250,500),(500,1000),(1000,2000),(2000,4000),(4000,8000)]
def bands(x):
    f,p=psd(x); t=p[(f>=20)&(f<8000)].sum(); return [round(10*np.log10(p[(f>=a)&(f<b)].sum()/t+1e-9),1) for a,b in B]
def cent(x):
    f,p=psd(x); m=(f>20)&(f<8000); return (f[m]*p[m]).sum()/p[m].sum()
def flat(x):
    f,p=psd(x,4096); m=(f>60)&(f<6000); return np.exp(np.log(p[m]+1e-15).mean())/p[m].mean()
def peaks(x,lo,hi,n=6,prom=6):
    f,p=psd(x); d=10*np.log10(p+1e-15); base=signal.medfilt(d,41); m=(f>=lo)&(f<=hi)
    i,_=signal.find_peaks(d,prominence=prom); i=[k for k in i if m[k]]; i=sorted(i,key=lambda k:-d[k])[:n]
    top=d[m].max(); return [(round(float(f[k]),1),round(float(d[k]-top),1),round(float(d[k]-base[k]),1)) for k in i]
def env(x,hop=0.02):
    h=int(hop*SR); n=len(x)//h; return np.sqrt((x[:n*h].reshape(n,h)**2).mean(1))
def modrate(x,lo=.5,hi=40,band=None):
    "dominant amplitude-pulse rate and strength"
    if band: x=signal.sosfilt(signal.butter(4,band,'band',fs=SR,output='sos'),x)
    e=env(x,.005); e=e-signal.sosfiltfilt(signal.butter(2,.3,'low',fs=200,output='sos'),e); 
    a=signal.correlate(e,e,'full',method='fft')[len(e)-1:]; a/=a[0]+1e-12
    L=np.arange(int(200/hi),int(200/lo)); k=L[np.argmax(a[L])]; return round(200/k,2),round(float(a[k]),2)

"""Builds the famous-locomotive packs from the ElevenLabs takes. usage: build.py RAW_DIR FINAL_EMD_DIR OUT_DIR"""
import sys,os,json,numpy as np,soundfile as sf
from scipy import signal
RAW,EMD,OUT=sys.argv[1:4]; SR=22050; SRC=44100; rng=np.random.default_rng(7)
S=lambda t:int(round(t*SR)); rms=lambda x:np.sqrt(np.mean(x**2)+1e-15)
def raw(n):
    x,s=sf.read(f'{RAW}/{n}.wav'); assert s==SRC; return x
def speed(x,r):   # play x (44.1k) r times faster, output 22.05k, band-limited
    from fractions import Fraction
    f=Fraction(SR/(SRC*r)).limit_denominator(400); return signal.resample_poly(x,f.numerator,f.denominator)
def filt(x,fc,t): return signal.sosfiltfilt(signal.butter(2,fc,t,fs=SR,output='sos'),x)
def xloop(x,n,X):  # equal-power seamless loop from x[0:n+X]; picks the start with the best level match
    w=np.sin(np.linspace(0,np.pi/2,X)); y=x[:n].copy(); y[:X]=x[:X]*w+x[n:n+X]*np.sqrt(1-w**2); return y
def cloop(x,lo,hi,X,a): # tonal loop: search end point with highest correlation
    seg=x[a:a+X]; best=(-2,0)
    for b in range(a+lo,min(a+hi,len(x)-X),2):
        t=x[b:b+X]; c=seg@t/(np.linalg.norm(seg)*np.linalg.norm(t)+1e-12)
        if c>best[0]: best=(c,b)
    b=best[1]; w=np.sin(np.linspace(0,np.pi/2,X))**2; c=max(0,best[0]); k=1/np.sqrt(w**2+(1-w)**2+2*c*w*(1-w)); y=x[a:b].copy(); y[:X]=(x[a:a+X]*w+x[b:b+X]*(1-w))*k; return y,b,best[0]
def fade(x,i=.005,o=.05):
    x=x.copy(); a,b=S(i),S(o)
    if a:x[:a]*=np.linspace(0,1,a)
    if b:x[-b:]*=np.linspace(1,0,b)
    return x
def rd(p):
    x,s=sf.read(p); assert s==SR; return x
def norm(x,p=.89): return x*p/np.abs(x).max()
EDG=np.array([45,90,180,355,710,1400,2800,5600,9000.]); CEN=np.sqrt(EDG[1:]*EDG[:-1])
def oct_db(x):
    f,p=signal.welch(x,SR,nperseg=8192); return np.array([10*np.log10(p[(f>=a)&(f<b)].sum()+1e-15) for a,b in zip(EDG,EDG[1:])])
def eq(x,g):  # g dB at CEN
    f=np.fft.rfftfreq(len(x),1/SR); G=np.interp(np.log(np.maximum(f,1)),np.log(CEN),g); return np.fft.irfft(np.fft.rfft(x)*10**(G/20),len(x))
def match(x,ref,k=.5,lim=8):
    d=oct_db(ref)-oct_db(x); d-=np.median(d); return eq(x,np.clip(d*k,-lim,lim))
def save(pack,name,x):
    x=np.clip(x,-.97,.97); os.makedirs(f'{OUT}/{pack}',exist_ok=True); sf.write(f'{OUT}/{pack}/{name}.wav',x,SR,subtype='PCM_16')
def tile(x,n): return np.tile(x,int(np.ceil(n/len(x))))[:n]
# ---------- engines ----------
ref_idle=rd(EMD+'/idle_loop.wav'); ref_n4=rd(EMD+'/notch4_loop.wav'); ref_n8=rd(EMD+'/notch8_loop.wav')
GEVO_IDLE=[.05,.06,.15,0,0,.12,0,0,.15,0,0,.10,0,0,.06]   # three real ES44ACs idling (YouTube) pulse at 3.66 Hz steps = 439 rpm, strongest at every third one
def lope(y,rpm,depth,seed,lines=(.16,.12,.13,.05,.05,.10,.10)):
    """Four-stroke chug: pulses at half crank speed and its multiples. Line strengths follow a real GE freight engine under load
    (Freesound 133728: 16, 12, 13, 5, 10, 10 % at 8.5 Hz steps). Whole cycles per loop, so the loop stays seamless."""
    r=np.random.default_rng(seed); a=np.array(lines)*depth; ph=r.uniform(0,2*np.pi,len(a)); n=len(y); cyc=max(1,round(n/SR*rpm/120)); t=np.arange(n)/n*2*np.pi*cyc
    m=1+sum(q*np.cos((k+1)*t+p) for k,(q,p) in enumerate(zip(a,ph))); return y*m/np.sqrt(np.mean(m**2))
def engine(pack,rpm,anchors,crank,stop,chug=0,twin=0,idle_lines=None):
    "anchors: (notch, take, speed ratio that puts the firing rate on the real engine's value)"
    A={}
    for n,t,r in anchors:
        t,a,b=t if isinstance(t,tuple) else (t,.05,9.9); x=raw(t)[int(a*SRC):int(b*SRC)]
        A[n]=(x,r)
    ref={0:ref_idle,4:ref_n4,8:ref_n8}; g={}
    for n,(x,r) in A.items():
        y=filt(speed(x,r),38,'high'); d=oct_db(ref[n])-oct_db(y); d-=np.median(d); g[n]=np.clip(d*.5,-7,7)
    def at(n,m):  # anchor n played at notch m's rpm
        x,r=A[n]; y=eq(filt(speed(x,r*rpm[m]/rpm[n]),38,'high'),g[n])
        if twin:  # second engine of an E unit: same take, other part of it, a touch slower
            z=eq(filt(speed(x,r*rpm[m]/rpm[n]*(1-twin)),38,'high'),g[n]); h=len(z)//2; X=S(.3); w=np.sin(np.linspace(0,np.pi/2,X)); z=np.concatenate([z[h:-X],z[-X:]*np.sqrt(1-w**2)+z[:X]*w,z[X:h]]); q=min(len(y),len(z)); y=y[:q]+.85*z[:q]
        return y/rms(y)
    L={}
    for m in range(9):
        if m in (4,8): y=at(m,m)
        elif m==0: y=at(0,0)
        else:
            lo,hi=(0,4) if m<4 else (4,8)
            u=(rpm[m]-rpm[lo])/(rpm[hi]-rpm[lo]) if m>1 or rpm[1]!=rpm[0] else 0
            if m==1: u=max(u,.10)
            a,b=at(lo,m),at(hi,m); n=min(len(a),len(b)); y=np.cos(u*np.pi/2)*a[:n]+np.sin(u*np.pi/2)*b[:n]
        X=S(.6); n=min(S(4.6),len(y)-X-10); y=xloop(y,n,X)
        if idle_lines and m<2: y=lope(y,rpm[m],1,sum(map(ord,pack)),idle_lines)
        elif chug: y=lope(y,rpm[m],chug*min(1,.45+.11*m),sum(map(ord,pack)))
        L[m]=y/rms(y)*10**((-19+ m*6/8)/20)
    pk=max(np.quantile(np.abs(v),.9998) for v in L.values()); 
    k=min(1,.9/pk)
    for m in L: L[m]=L[m]*k; save(pack,'idle_loop' if m==0 else f'notch{m}_loop',L[m])
    idle=L[0]; n3=L[3]
    # start-up: AI cranking + catch, then this engine's own idle flares and settles (recipe the user approved for the EMD set)
    t,cut=crank; c=filt(speed(raw(t)[int(.15*SRC):int((cut+.4)*SRC)],1),38,'high')
    T=11.5; tt=np.arange(S(T))/SR; sm=lambda u:np.clip(u,0,1)**2*(3-2*np.clip(u,0,1))
    sp=.6+(1.5-.6)*sm(tt/1.4); sp=np.where(tt>3,1.5-.25*sm((tt-3)/1.5),sp); sp=np.where(tt>7,1.25-.25*sm((tt-7)/3.5),sp)
    def vs(l,s): p=np.cumsum(s); i=p.astype(int); f=p-i; return l[i%len(l)]*(1-f)+l[(i+1)%len(l)]*f
    B=vs(idle,sp); R=vs(n3,sp*rpm[0]/rpm[3]); w=np.clip(.45*(sp-1)/.5,0,.45); B=(B*(1-w)+R*w)*(.75+.25*sm(tt/1.4)+.4*(sp-1))
    X=S(.8); q=np.linspace(0,1,X); B[-X:]=B[-X:]*(1-q)+idle[-X:]*q
    c*=rms(idle)*1.0/rms(c[-S(.8):]); c=np.clip(c,-.8,.8); X=S(.5); q=np.sin(np.linspace(0,np.pi/2,X)); st=np.concatenate([c[:-X],c[-X:]*np.sqrt(1-q**2)+B[:X]*q,B[X:]])
    save(pack,'startup',fade(st,.05,0))
    # shutdown: own idle runs down in speed under the AI stop
    t,a=stop; z=filt(speed(raw(t)[int(a*SRC):int(7.9*SRC)],1),38,'high'); z*=rms(idle)/rms(z[:S(.8)])
    n=len(z); tt=np.arange(n)/SR; stp=5.6-a; sp=1-.55*np.clip((tt-.8)/(stp-.3),0,1)**1.5; I=vs(idle,sp)*np.clip(1-(tt-.5)/(stp),0,1)**.7
    q=np.clip(tt/1.2,0,1); save(pack,'shutdown',fade(I+z*q*.8,0,.6)*.9)
    return L
# ---------- horns: one AI single-chime take, re-pitched to each real chime and stacked ----------
H=raw('h09'); HF=318.6; A0,A1=.42,4.35   # blast start / valve close in the take
def chime(f,dur,delay,start_at=.0,tail=True):
    r=f/HF; on=H[int(A0*SRC):int(1.3*SRC)]; body=H[int(1.3*SRC):int(4.1*SRC)]; off=H[int(4.1*SRC):int(5.3*SRC)]
    X=int(.25*SRC); w=np.sin(np.linspace(0,np.pi/2,X))**2
    # phase-aligned repetition of the steady part so a chime can hold any length
    need=int(dur*r*SRC); out=on.copy(); seg=body
    lag=lambda a,b:max(range(0,200),key=lambda k:float(a[:4000]@b[k:k+4000]))
    first=True
    while len(out)<need:
        nx=np.concatenate([H[int((1.3)*SRC)-X:int(1.3*SRC)],body]); k=lag(out[-X:],nx); nx=nx[k:]
        out=np.concatenate([out[:-X],out[-X:]*(1-w)+nx[:X]*w,nx[X:]])
    out=out[:need]; nx=H[int(4.1*SRC)-X:]; nx=nx[:int(1.45*SRC)]; k=lag(out[-X:],nx); nx=nx[k:]
    out=np.concatenate([out[:-X],out[-X:]*(1-w)+nx[:X]*w,nx[X:]])
    y=speed(out,r); n=len(y); dr=lambda hz:np.interp(np.arange(n),np.linspace(0,n,max(4,int(n/SR*hz)+2)),rng.standard_normal(max(4,int(n/SR*hz)+2)))
    y=np.interp(np.clip(np.arange(n)+np.cumsum(.0009*dr(5)),0,n-1),np.arange(n),y)*(1+.05*dr(7))   # small real-horn pitch and pressure drift
    lo=signal.sosfiltfilt(signal.butter(2,f*1.4,'low',fs=SR,output='sos'),y); y=y+1.2*lo              # lift the fundamental (weak in the take)
    return np.concatenate([np.zeros(S(delay)),y])
def horn(pack,notes,gains=None,short=.55,bright=0):
    gains=gains or [1]*len(notes); dl=[0]+list(rng.uniform(.008,.05,len(notes)-1)); det=1+rng.uniform(-.002,.002,len(notes))
    def blast(d):
        ys=[g*chime(f*q,d,e)/1 for f,g,e,q in zip(notes,gains,dl,det)]; n=max(map(len,ys)); return sum(np.pad(y,(0,n-len(y))) for y in ys)
    def tone(x): 
        return match(filt(x,110,'high'),ref_horn,.45,7)
    lng=tone(blast(5.0)); g=.89/np.abs(lng).max(); lng*=g
    a=S(1.1); lp,b,c=cloop(lng,S(1.3),S(2.9),S(.25),a)
    save(pack,'horn_start',fade(lng[:a],.004,0)); save(pack,'horn_loop',lp)
    end=lng[S(4.75):S(6.2)]; e0=max(range(0,400),key=lambda k:float(lng[a+S(.0):a+1500]@end[k:k+1500])); save(pack,'horn_end',fade(end[e0:],0,.3))
    full=tone(blast(2.4)); save(pack,'horn_full',fade(norm(full),.004,.3)[:S(3.6)])
    sh=tone(blast(short)); save(pack,'horn_short',fade(norm(sh)[:S(short+1.1)],.004,.25)); return c
ref_horn=rd(EMD+'/horn_full.wav')
# ---------- whistles ----------
def whistle(pack,take,r,on,lo,off,cut=(),lmin=1.0,end=5.9):
    x=filt(speed(raw(take)[int(on*SRC):int(end*SRC)],r),110,'high')
    for f in cut: x=signal.sosfiltfilt(signal.butter(3,[f*.93,f*1.07],'bandstop',fs=SR,output='sos'),x)
    t=lambda s:S((s-on)/r)
    a=t(lo); X=S(.35); lp,b,c=cloop(x[:t(off)],S(lmin),S(3.5),X,a); g=.89/np.abs(x).max()
    save(pack,'horn_start',fade(x[:a],.02,0)*g); save(pack,'horn_loop',lp*g)
    e=x[t(off)-S(.25):t(off)+S(1.25)]; q=max(range(400),key=lambda k:float(x[a:a+1500]@e[k:k+1500])); save(pack,'horn_end',fade(e[q:],0,.35)*g); save(pack,'horn_full',fade(x,.02,.4)*g)
    k=t(off)-S(.35); w=np.sin(np.linspace(0,np.pi/2,S(.15)))**2; p=t(on)+S(.75); q=len(w)
    sh=np.concatenate([x[:p-q],x[p-q:p]*(1-w)+x[k:k+q]*w,x[k+q:]]); save(pack,'horn_short',fade(sh,.02,.3)*g); return c,(b-a)/SR
# ---------- bells: one clean AI strike, repeated at the real ringing rate ----------
def bell(pack,take,t0,r,gap,n,decay):
    x=raw(take)[int(t0*SRC):int((t0+1.9)*SRC)]; N=S(gap*n); y=np.zeros(N)
    for i in range(n):
        s=speed(x,r*(1+rng.uniform(-.0015,.0015))); s=filt(s,300,'high'); s=s*np.exp(-np.arange(len(s))/SR/decay); s=fade(s,.001,.1)*(1 if i%2==0 else .82)*rng.uniform(.95,1.05)
        p=S(i*gap*(1)+(rng.uniform(-.01,.01) if i else 0)); idx=(p+np.arange(len(s)))%N; np.add.at(y,idx,s)
    save(pack,'bell_loop',norm(y))
# ---------- one-shots ----------
def shot(pack,name,take,a,b,r=1,hp=60,pk=.89,o=.3): save(pack,name,fade(norm(filt(speed(raw(take)[int(a*SRC):int(b*SRC)],r),hp,'high'),pk),.003,o))
def squeal(pack): save(pack,'brake_squeal_loop',rd(EMD+'/brake_squeal_loop.wav'))
# ---------- steam ----------
def steam(pack,chuffs,body,rates,arti,idle_take,start,stop):
    hiss=filt(speed(raw(idle_take)[:int(11.9*SRC)],1),60,'high'); hiss/=rms(hiss); idle=xloop(hiss,S(6.5),S(.8)); lv=lambda d:10**(d/20)
    save(pack,'idle_loop',idle/rms(idle)*lv(-22))
    Cs=[]
    for t in chuffs+body:
        x=speed(raw(t)[:int(1.45*SRC)],1); e=np.abs(signal.hilbert(x)); e=filt(e,30,'low'); k=int(np.argmax(e>.35*e.max())); x=x[max(0,k-S(.012)):]; Cs.append(filt(x,45,'high')/np.sqrt((x[:S(.15)]**2).mean()))
    nc=len(chuffs); acc=[1,.84,.94,.8]
    for m,rt in enumerate(rates,1):
        n=max(4,4*int(round(rt*4.2/4))); N=S(n/rt); per=1/rt; y=np.zeros(N); tau=min(.30,per*.55)
        sets=[(n,0,1.0)]+([(n+1,.37,.9)] if arti else [])   # articulated: second engine slips in and out of step
        for cnt,ph,g in sets:
            for i in range(cnt):
                j=int(rng.integers(nc)); s=np.zeros(S(1.2))
                a=Cs[j]; q=min(len(a),len(s)); s[:q]+=a[:q]
                b=Cs[nc+int(rng.integers(len(body)))]; q=min(len(b),len(s)); s[:q]+=.75*b[:q]
                tt=np.arange(len(s))/SR; s*=np.where(tt<.05,1,np.exp(-(tt-.05)/tau)); s*=g*acc[i%4]*rng.uniform(.92,1.08); 
                v=rng.uniform(.96,1.04); s=np.interp(np.arange(0,len(s)-1,v),np.arange(len(s)),s)
                p=int((i+ph)*N/cnt+rng.uniform(-.006,.006)*SR*min(1,per*2)); np.add.at(y,(p+np.arange(len(s)))%N,s)
        y=y/rms(y); h=xloop(hiss[S(.5*m):],N,S(.5)) if N<S(6) else tile(idle,N)
        y=y+h*lv(-15+m*.4); save(pack,f'notch{m}_loop',np.tanh(1.1*y/rms(y)*lv(-17.5+m*.45))/1.1)
    t,a,b=start; x=filt(speed(raw(t)[int(a*SRC):int(b*SRC)],1),60,'high'); X=S(1.5); q=np.sin(np.linspace(0,np.pi/2,X)); x*=lv(-22)/rms(x[-X:]); idl=idle/rms(idle)*lv(-22); tail=tile(idl,S(6.5)); x=np.clip(x,-.85,.85)
    save(pack,'startup',np.concatenate([fade(x[:-X],.3,0),x[-X:]*np.sqrt(1-q**2)+tail[:X]*q,tail[X:]]))
    n=S(6); tt=np.arange(n)/SR; y=tile(idl,n)*np.clip(1-tt/5.8,0,1)**1.6; z=filt(speed(raw(stop[0])[int(stop[1]*SRC):int(stop[2]*SRC)],1),100,'high'); z=fade(norm(z,.35),.05,.4); y[S(.6):S(.6)+len(z)]+=z[:n-S(.6)]; save(pack,'shutdown',fade(y,0,.3))
def man(pack,name,rpm,cv={}): json.dump({"name":name,"rpm":rpm,"cv":cv},open(f'{OUT}/{pack}/pack.json','w'),indent=2)
PACKS={}
if __name__=='__main__':
    only=sys.argv[4:]; go=lambda p:not only or any(o in p for o in only)
    lin=lambda a,b:[a]+[round(a+(b-a)*i/7) for i in range(8)]
    P='diesel-first-generation/emd-f7'
    if go(P):
        r=[275,275,350,425,500,575,650,725,800]; engine(P,r,[(0,'a19',.991),(4,'g03',1.001),(8,'a06',.89)],('e11',2.2),('e13',3.0))
        horn(P,[277,330,392,440,554]); bell(P,'e07',2.44,.90,.50,4,.55); shot(P,'air_release','f01',0,2.9); shot(P,'coupler','f05',.8,2.9,o=.5); squeal(P); man(P,'EMD F7',r)
    P='diesel-first-generation/alco-rs3'
    if go(P):
        r=lin(350,1000); engine(P,r,[(0,'a09',1.041),(4,'g06',.954),(8,'a12',1.108)],('e10',2.6),('e16',3.0))
        horn(P,[156],short=.6); bell(P,'e06',.54,.78,.55,4,.6); shot(P,'air_release','f03',.13,2.9); shot(P,'coupler','f07',.7,2.7,o=.5); squeal(P); man(P,'ALCO RS-3',r)
    P='diesel-second-generation/emd-sd40-2'
    if go(P):
        r=[315,315,399,483,567,652,736,820,904]; engine(P,r,[(0,'a14',.96),(4,'g10',.942),(8,'a05',1.035)],('e11',2.2),('e13',3.0))
        horn(P,[255,311,440]); save(P,'bell_loop',rd(EMD+'/bell_loop.wav')); shot(P,'air_release','f02',0,2.9); shot(P,'coupler','f08',.2,2.6,o=.5); squeal(P); man(P,'EMD SD40-2',r)
    P='diesel-modern/ge-es44ac'
    if go(P):
        r=lin(440,1050); engine(P,r,[(0,'b03',1.02),(4,'g14',.918),(8,'b04',1.04)],('e09',2.0),('e15',3.0),chug=.9,idle_lines=GEVO_IDLE)
        horn(P,[311,370,466,523,622]); bell(P,'e05',.74,.88,.40,6,.35); shot(P,'air_release','f04',0,2.9); shot(P,'coupler','f06',.15,2.6,o=.5); squeal(P); man(P,'GE ES44AC',r)
    P='diesel-modern/emd-sd70ace'
    if go(P):
        r=[269,269,343,490,568,651,729,820,904]; engine(P,r,[(0,'b13',1.006),(4,'h08',.995),(8,'b18',.918)],('e12',2.2),('e14',3.0))
        horn(P,[311,370,415,494,622],[.9,1,1,1.05,.95]); bell(P,'e08',.09,.80,.42,6,.35); shot(P,'air_release','f02',0,2.9,r=.92); shot(P,'coupler','f08',.2,2.6,r=.93,o=.5); squeal(P); man(P,'EMD SD70ACe',r)
    P='diesel-passenger/amtrak-p42'
    if go(P):
        r=[335]+lin(450,1050)[1:]; engine(P,r,[(0,'b07',1.106),(4,'h01',1.0),(8,'b10',.981)],('e09',2.0),('e15',3.0),chug=.9)
        horn(P,[311,370,415,494,622],[1.1,.95,1,.95,1.05]); bell(P,'e07',2.44,1.0,.45,5,.4); shot(P,'air_release','f01',0,2.9,r=1.06); shot(P,'coupler','f05',.8,2.9,r=1.05,o=.5); squeal(P); man(P,'Amtrak P42',r)
    scv={"170":4,"171":4,"172":3,"173":0}
    ch=lambda D,mx:[(k-.5)/8*mx*1.46667/(np.pi*D/12)*4 for k in range(1,9)]
    P='steam/up-big-boy-4014'
    if go(P):
        steam(P,['i01','i02'],['i03','i04'],ch(68,42),True,'c12',('i18',1.2,9.4),('i14',.7,3.9)); print('BB',whistle(P,'c14',.735,.7,1.5,3.6))
        bell(P,'e06',.54,.62,1.05,2,.9); shot(P,'air_release','i15',.2,3.9); shot(P,'coupler','f06',.15,2.6,r=.9,o=.5); squeal(P); man(P,'UP Big Boy 4014',[100]*9,scv)
    P='steam/co-greenbrier-614'
    if go(P):
        steam(P,['i05','i06','i07','i08'],['i01','i02'],ch(74,56),False,'c10',('i19',1.6,9.0),('i13',.6,3.9)); print('614',whistle(P,'c15',.985,.9,1.8,4.0))
        bell(P,'e07',2.44,.80,.95,2,.9); shot(P,'air_release','i16',.9,3.9); shot(P,'coupler','f07',.7,2.7,r=.95,o=.5); squeal(P); man(P,'C&O 614',[100]*9,scv)

    # ----- second batch: more popular and Canadian locomotives -----
    P='diesel-first-generation/emd-gp9'
    if go(P):
        r=[275,275,355,435,515,595,675,755,835]; engine(P,r,[(0,'j01',1.123),(4,'j04',.996),(8,'n03',.948)],('e11',2.2),('e13',3.0))
        horn(P,[277,330,440]); bell(P,'e07',2.44,.86,.48,4,.55); shot(P,'air_release','f03',.13,2.9,r=1.05); shot(P,'coupler','f05',.8,2.9,r=.95,o=.5); squeal(P); man(P,'EMD GP9',r)
    P='diesel-second-generation/emd-gp38-2'
    if go(P):
        r=[315,315,399,483,567,652,736,820,904]; engine(P,r,[(0,'j08',1.156),(4,'n05',1.06),(8,'j12',1.012)],('e12',2.2),('e14',3.0))
        horn(P,[255,311,370,440,554]); save(P,'bell_loop',rd(EMD+'/bell_loop.wav')); shot(P,'air_release','f02',0,2.9,r=1.05); shot(P,'coupler','f07',.7,2.7,o=.5); squeal(P); man(P,'EMD GP38-2',r)
    P='diesel-modern/ge-dash9'
    if go(P):
        r=lin(440,1050); engine(P,r,[(0,'j13',1.002),(4,'n08',.932),(8,'j17',1.045)],('e09',2.0),('e15',3.0),chug=1)
        horn(P,[311,370,494]); bell(P,'e05',.74,.92,.42,6,.35); shot(P,'air_release','f04',0,2.9,r=.95); shot(P,'coupler','f06',.15,2.6,r=.95,o=.5); squeal(P); man(P,'GE Dash 9-44CW',r)
    P='diesel-passenger/emd-e8'
    if go(P):
        r=[275,275,350,425,500,575,650,725,800]; engine(P,r,[(0,'k01',1.048),(4,'k04',1.018),(8,'n11',1.012)],('e11',2.2),('e13',3.0),twin=.012)
        horn(P,[277,330,392,466,554]); bell(P,'e06',.54,.84,.52,4,.6); shot(P,'air_release','f01',0,2.9,r=.95); shot(P,'coupler','f05',.8,2.9,o=.5); squeal(P); man(P,'EMD E8',r)
    P='canadian-diesel/mlw-fpa4'
    if go(P):
        r=lin(350,1000); engine(P,r,[(0,'k07',1.0),(4,'n13',1.005),(8,'n17',.997)],('e10',2.6),('e16',3.0),chug=.7)
        horn(P,[311,370,466]); bell(P,'e07',2.44,.95,.46,5,.45); shot(P,'air_release','f03',.13,2.9,r=.95); shot(P,'coupler','f07',.7,2.7,r=1.05,o=.5); squeal(P); man(P,'MLW FPA-4 CN VIA',r)
    P='canadian-diesel/gmd-gmd1'
    if go(P):
        r=[275,275,355,435,515,595,675,755,835]; engine(P,r,[(0,'k13',1.009),(4,'k16',1.034),(8,'k18',.929)],('e12',2.2),('e14',3.0))
        horn(P,[330,392,440]); bell(P,'e05',.74,.97,.45,5,.4); shot(P,'air_release','f04',0,2.9,r=1.05); shot(P,'coupler','f08',.2,2.6,r=1.05,o=.5); squeal(P); man(P,'GMD GMD1 CN',r)
    def st(P,name,chuffs,body,D,mph,idle,wh,bl,start=('i18',1.2,9.4),stop=('i14',.7,3.9),air='i15',cr=1):
        steam(P,chuffs,body,ch(D,mph),False,idle,start,stop); print(P,whistle(P,*wh)); bell(P,*bl); shot(P,'air_release',air,.2 if air=='i15' else .9,3.9); shot(P,'coupler','f07',.7,2.7,r=cr,o=.5); squeal(P); man(P,name,[100]*9,scv)
    P='steam/usra-mikado'
    if go(P): st(P,'USRA Mikado 2-8-2',['m07','m05'],['m06'],63,45,'c10',('l09',.87,.4,1.2,3.3,(),1.5,4.8),('e06',.54,.70,1.0,2,.9))
    P='canadian-steam/cpr-374'
    if go(P): st(P,'CPR 374',['m01','m04'],['m02','m03'],63,45,'c10',('l13',.9,1.0,2.2,4.6,(510*.9,),1.5,5.9),('e07',2.44,.95,.85,2,.8),('i19',1.6,9.0),('i13',.6,3.9),'i16',1.1)
    CPR=('l03',.80,.1,.9,3.0,(),1.6,4.5)   # 2860 and 5935 carried the same CPR 5-chime whistle type
    P='canadian-steam/cpr-royal-hudson-2860'
    if go(P): st(P,'CPR Royal Hudson 2860',['i06','i08','m05'],['i03'],75,58,'c12',CPR,('e07',2.44,.76,.95,2,.9))
    P='canadian-steam/cpr-selkirk-5935'
    if go(P): st(P,'CPR Selkirk 5935',['m05','i01'],['i03','m06'],63,45,'c12',CPR,('e06',.54,.66,1.05,2,.9),cr=.92)
    P='canadian-steam/cn-6060'
    if go(P): st(P,'CN 6060',['i05','i07','m07'],['i04'],73,56,'c12',('l07',1.084,.6,1.3,2.85,(),.95,4.35),('e07',2.44,.84,.9,2,.85),('i19',1.6,9.0),('i13',.6,3.9),'i16')

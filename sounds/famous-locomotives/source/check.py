import sys,glob,os,json; sys.argv+=['']; from lib import *
O=sys.argv[1]; EMD='/mnt/project-files/sounds/emd-diesel/final/'
CYL={'emd-f7':16,'emd-sd40-2':16,'emd-sd70ace':16,'alco-rs3':6,'ge-es44ac':6,'amtrak-p42':8,'emd-gp9':16,'emd-gp38-2':16,'ge-dash9':8,'emd-e8':12,'mlw-fpa4':6,'gmd-gmd1':12}
CH={'emd-f7':[277,330,392,440,554],'alco-rs3':[156],'emd-sd40-2':[255,311,440],'ge-es44ac':[311,370,466,523,622],'emd-sd70ace':[311,370,415,494,622],'amtrak-p42':[311,370,415,494,622],'up-big-boy-4014':[270,330,390],'co-greenbrier-614':[346,367,431,486],'emd-gp9':[277,330,440],'emd-gp38-2':[255,311,370,440,554],'ge-dash9':[311,370,494],'emd-e8':[277,330,392,466,554],'mlw-fpa4':[311,370,466],'gmd-gmd1':[330,392,440],'usra-mikado':[344,413,518,618],'cpr-374':[615],'cpr-royal-hudson-2860':[305,374,405,460,495],'cpr-selkirk-5935':[305,374,405,460,495],'cn-6060':[335,388,458,575]}
def near(x,f0,tol):
    f,p=signal.welch(x,SR,nperseg=32768,noverlap=16384); d=10*np.log10(p+1e-15); m=(f>f0*(1-tol))&(f<f0*(1+tol)); k=np.where(m)[0][np.argmax(d[m])]; loc=(f>f0*.75)&(f<f0*1.3); return f[k],d[k]-np.median(d[loc])
def seam(x):
    y=np.concatenate([x[-400:],x[:400]]); h=signal.sosfilt(signal.butter(4,3000,'high',fs=SR,output='sos'),np.tile(x,3)); n=len(x); a=np.abs(h[n-60:n+60]).max(); b=np.quantile([np.abs(h[i:i+120]).max() for i in range(n,2*n-120,97)],.98); return a/b
for d in sorted(glob.glob(O+'/*/*')):
    p=os.path.basename(d); man=json.load(open(d+'/pack.json')); X={os.path.basename(f)[:-4]:rd(f) for f in glob.glob(d+'/*.wav')}
    print('==',p,len(X),'peak max',round(max(abs(v).max() for v in X.values()),2))
    print(' seam ratio',{k:round(float(seam(X[k])),2) for k in sorted(X) if 'loop' in k})
    eng=['idle_loop']+[f'notch{i}_loop' for i in range(1,9)]
    print(' rms',[round(float(20*np.log10(np.sqrt((X[k]**2).mean()))),1) for k in eng],'wobble dB',[round(float(np.ptp(20*np.log10(env(np.tile(X[k],2),.4)))),1) for k in eng])
    if p in CYL:
        o=[]
        for k,r in zip(eng,man['rpm']):
            t=r/60*CYL[p]; f,s=near(np.tile(X[k],6),t,.06); o.append(f'{t:.0f}->{f:.0f}({s:.0f}dB)')
        print(' firing',*o)
        for k in ('idle_loop','notch8_loop'):
            a=np.array(bands(np.tile(X[k],3))); b=np.array(bands(np.tile(rd(EMD+k+'.wav'),3))); print(' ',k,[int(v) for v in a],'ref',[int(v) for v in b],'cent',round(cent(np.tile(X[k],3))))
    else: print(' chuff rate',[modrate(np.tile(X[k],3),.7,20,(150,3000)) for k in eng[1:]], [int(v) for v in bands(X['notch4_loop'])])
    h=np.tile(X['horn_loop'],6); print(' horn',*[(lambda r:f'{t}->{r[0]:.0f}({r[1]:.0f}dB)')(near(h,t,.05)) for t in CH[p]],[int(v) for v in bands(h)],'len',{k:round(len(X[k])/SR,2) for k in X if 'horn' in k or k in('startup','shutdown','bell_loop','air_release','coupler')})

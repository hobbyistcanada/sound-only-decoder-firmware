// Rebuilds the loco sounds Minhaj kept on 2026-12-25. Self-contained: node make-wavs.js [output folder]
// All sounds are calculated; no recordings. Output: WAV, mono, 16-bit, 22050 Hz.
const fs=require('fs'),path=require('path'),out=process.argv[2]||'wav',SR=22050,TAU=Math.PI*2;

/* tools */
function rng(seed){let a=seed>>>0;return()=>{a=a+0x6D2B79F5|0;let t=Math.imul(a^a>>>15,1|a);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296}}
const noise=(n,seed)=>{const r=rng(seed),b=new Float32Array(n);for(let i=0;i<n;i++)b[i]=r()*2-1;return b};
// Biquad (RBJ cookbook; band = 0 dB peak). ring=true runs round the buffer twice, which makes loops seamless
function filt(x,type,f,q,ring=true){
  const w=TAU*Math.min(f,SR*.45)/SR,c=Math.cos(w),al=Math.sin(w)/(2*q),a0=1+al;let b0,b1,b2;
  if(type==='low'){b1=(1-c)/a0;b0=b2=b1/2}else if(type==='high'){b1=-(1+c)/a0;b0=b2=-b1/2}else{b0=al/a0;b1=0;b2=-b0}
  const a1=-2*c/a0,a2=(1-al)/a0,n=x.length,y=new Float32Array(n);let x1=0,x2=0,y1=0,y2=0;
  for(let p=ring?0:1;p<2;p++)for(let i=0;i<n;i++){const v=b0*x[i]+b1*x1+b2*x2-a1*y1-a2*y2;x2=x1;x1=x[i];y2=y1;y1=v;y[i]=v}
  return y}
const add=(a,b,g)=>{for(let i=0;i<a.length;i++)a[i]+=b[i]*g;return a};
const rms=b=>{let s=0;for(const v of b)s+=v*v;return Math.sqrt(s/b.length)};
const soft=(v,g)=>Math.tanh(v*g*1.6)/1.6;                                          // rounds off the peaks
const level=(b,target)=>{const g=target/(rms(b)||1);return b.map(v=>soft(v,g))};
const body=(x,peaks,ring=true)=>{const o=new Float32Array(x.length);for(const[f,q,g]of peaks)add(o,filt(x,'band',f,q,ring),g);return o};

/* sustained part of the horns: 2 s loop */
const HORNS={emd:[311,370,415,494,622],ge:[311,370,466,523,622],alco:[247,311,440]};
function horn(kind){const n=SR*2,b=new Float32Array(n),r=rng(5);
  HORNS[kind].forEach(f0=>{const f=Math.round(f0*2*(1+(r()-.5)*.006))/2;
    for(let k=1;k*f<5200;k++){const g=1/k/Math.sqrt(1+(k*f/2300)**4)*(1+.7*Math.exp(-(((k*f-1100)/600)**2))),ph=r()*TAU;for(let j=0;j<n;j++)b[j]+=g*Math.sin(TAU*k*f*j/SR+ph)}});
  const k=rms(b);add(b,level(filt(noise(n,8),'band',1800,.8),1),k*.07);return level(b,.2)}
/* sustained part of the whistles: 3 s loop */
const WHISTLES={deep:[220,262,330],high:[277,311,349,392,466,554]};
function whistle(kind){const n=SR*3,b=new Float32Array(n),z=noise(n,17),r=rng(9);
  for(const f0 of WHISTLES[kind]){const f=Math.round(f0*3)/3,a=r()*TAU,w=2+Math.floor(r()*3);
    for(const[k,g]of[[1,1],[2,.2],[3,.34],[5,.1]]){const ph=r()*TAU;for(let j=0;j<n;j++){const t=j/SR;b[j]+=g*(1+.13*Math.sin(TAU*w*5/3*t+a))*Math.sin(TAU*k*f*t+ph+.35*k*Math.sin(TAU*w*4/3*t+a))}}
    add(b,filt(z,'band',f,14),5);add(b,filt(z,'band',f*3,12),2.2)}
  const k=rms(b);add(b,level(filt(z,'high',1800,.6),1),k*.16);return level(b,.2)}
/* bells: a loop of four strikes, plus the ring-out after the last one */
function bell(kind){const steam=kind==='steam',gap=steam?.66:{emd:.56,ge:.5,alco:.62}[kind],n=Math.round(gap*4*SR),f=steam?640:{emd:830,ge:910,alco:760}[kind],z=noise(400,3);
  const parts=steam?[[.5,.35,1.5],[1,1,1.1],[1.19,.6,.9],[1.5,.35,.7],[2,.7,.6],[2.74,.35,.35],[3.76,.25,.22],[5.4,.12,.12]]:[[1,1,.55],[1.5,.5,.45],[2.4,.55,.33],[3.27,.3,.22],[4.9,.16,.1]];   // [pitch ratio, loudness, ring time]
  const loop=new Float32Array(n),end=new Float32Array(Math.round(SR*(steam?3.2:1.3)));
  const put=(i,v)=>{loop[i%n]+=v;for(let j=i-n;j>=0;j-=n)if(j<end.length)end[j]+=v};
  for(let h=0;h<4;h++){const at=Math.round((h+(steam&&h%2?.07:0))*gap*SR),v=steam&&h%2?.78:1;
    for(const[m,g,d]of parts)for(let k=0,l=Math.round(d*4*SR);k<l;k++)put(at+k,v*g*Math.exp(-k/SR/d*1.7)*Math.sin(TAU*f*m*k/SR));
    for(let k=0;k<400;k++)put(at+k,v*.5*z[k]*Math.exp(-k/60))}
  const g=.13/rms(loop);return{loop:loop.map(v=>soft(v,g)),end:tail(end.map(v=>soft(v,g)),.15)}}
/* cylinder steam: 3 s hiss loop */
const jet=()=>level(body(noise(SR*3,43),[[3000,.6,1],[6300,.7,.6],[1050,.8,.35]]),.1);
/* air release: one shot, 1.3 s */
function release(){const n=Math.round(SR*1.3),x=noise(n,71);for(let k=0;k<n;k++){const t=k/SR;x[k]*=Math.min(1,t/.004)*(Math.exp(-t/.09)+.4*Math.exp(-t/.33))}
  return tail(level(body(x,[[3400,.7,1],[1300,.8,.5]],false),.12),900/SR)}

/* start and end pieces: the loop itself, bent in pitch and faded */
function tail(b,secs){const m=Math.round(secs*SR);for(let k=0;k<m;k++)b[b.length-1-k]*=k/m;return b}
const at=(b,p)=>{const n=b.length;p=((p%n)+n)%n;const i=Math.floor(p),f=p-i;return b[i]*(1-f)+b[(i+1)%n]*f};
// rate goes r0 -> 1 with time constant tr, loudness 0 -> 1 with tg; lands exactly on the loop's first sample
function starting(b,secs,r0,tr,tg){const m=Math.round(secs*SR),pos=t=>t+(r0-1)*tr*(1-Math.exp(-t/tr)),P=pos(m/SR),k=1-Math.exp(-secs/tg);
  return Float32Array.from({length:m},(_,j)=>at(b,(pos(j/SR)-P)*SR)*(1-Math.exp(-j/SR/tg))/k)}
// leaves from the loop's first sample; rate 1 -> r1, loudness fades with tg
function ending(b,secs,r1,tr,tg){const m=Math.round(secs*SR);return tail(Float32Array.from({length:m},(_,j)=>{const t=j/SR;return at(b,(t+(r1-1)*(t-tr*(1-Math.exp(-t/tr))))*SR)*Math.exp(-t/tg)}),.03)}

const files={};
function put(name,parts){let p=0;for(const b of Object.values(parts))for(const v of b)p=Math.max(p,Math.abs(v));   // one gain per sound, peak 0.7
  for(const[k,b]of Object.entries(parts))files[k==='one'?name:name+'-'+k]=b.map(v=>v*.7/p)}
for(const k of['emd','ge','alco']){const l=horn(k);put(k+'-horn',{start:starting(l,.25,.965,.035,.03),loop:l,end:ending(l,.5,1,1,.07)});put(k+'-bell',bell(k))}
for(const k of['deep','high']){const l=whistle(k);put('steam-whistle-'+k,{start:starting(l,.55,.9,.09,.07),loop:l,end:ending(l,.5,.93,.09,.07)})}
put('steam-bell',bell('steam'));put('steam-cylinder-loop',{one:jet()});put('diesel-air-release',{one:release()});

if(require.main===module){fs.mkdirSync(out,{recursive:true});
for(const[n,b]of Object.entries(files)){const h=Buffer.alloc(44+b.length*2);h.write('RIFF',0);h.writeUInt32LE(36+b.length*2,4);h.write('WAVEfmt ',8);h.writeUInt32LE(16,16);h.writeUInt16LE(1,20);h.writeUInt16LE(1,22);h.writeUInt32LE(SR,24);h.writeUInt32LE(SR*2,28);h.writeUInt16LE(2,32);h.writeUInt16LE(16,34);h.write('data',36);h.writeUInt32LE(b.length*2,40);b.forEach((v,i)=>h.writeInt16LE(Math.round(v*32767),44+i*2));fs.writeFileSync(path.join(out,n+'.wav'),h)}
console.log(Object.keys(files).length+' files in '+out)}
module.exports={files,horn,whistle,bell,jet,release};

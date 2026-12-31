// The sound of flies: real recordings, cut and laid over each other so that they go on without a seam. All four are CC0, from freesound.org:
// 692840 swarm of flies (bruno.auzet), 818691 large fly (studioste), 866635 two flies (hz37), 531235 a fly (dermoid_cyst).
// First each one as mono, 44100 Hz, raw 32 bit floats named <number>.f32, with ffmpeg:
//   -af "pan=mono|c0=c0,highpass=f=125,highpass=f=125,lowpass=f=9000" -ar 44100 -f f32le
// Then, in that folder: node flysound.js. The mod uses C, as Sound/FX/NPC/LVX_Flies_LP.wav
const fs=require('fs'),R=44100,X=1.5;const load=id=>{const b=fs.readFileSync(id+'.f32');return new Float32Array(b.buffer.slice(b.byteOffset,b.byteOffset+(b.length>>2)*4))};
const rms=(x,a=0,b=x.length)=>{let s=0;for(let i=a;i<b;i++)s+=x[i]*x[i];return Math.sqrt(s/(b-a))};
// a seamless bed: the end runs into the start with a crossfade
const bed=(x,from,L)=>{const n=Math.round(L*R),c=Math.round(X*R),o=Math.round(from*R),y=new Float64Array(n);if(o+n+c>x.length)throw 'short';for(let i=0;i<n;i++){y[i]=x[o+i];if(i<c){const w=i/c*Math.PI/2;y[i]=x[o+i]*Math.sin(w)+x[o+n+i]*Math.cos(w)}}const r=rms(y);return y.map(v=>v/r)};
// one fly going by, faded in and out, laid over the loop (it may run over the seam)
const pass=(y,x,a,b,at,level)=>{const o=Math.round(a*R),n=Math.round((b-a)*R),f=Math.round(.18*R);let m=0;const w=Math.round(.1*R);for(let i=0;i+w<n;i+=w)m=Math.max(m,rms(x,o+i,o+i+w));for(let i=0;i<n;i++){const e=Math.min(1,i/f,(n-i)/f);y[(Math.round(at*R)+i)%y.length]+=x[o+i]/m*level*(.5-.5*Math.cos(Math.PI*e))}};
const save=(name,y)=>{let r=rms(y),g=.135/r,out=y.map(v=>{const z=v*g;const a=Math.abs(z);return a<.5?z:Math.sign(z)*(.5+.42*Math.tanh((a-.5)/.42))});const n=out.length,b=Buffer.alloc(44+n*2);b.write('RIFF',0);b.writeUInt32LE(36+n*2,4);b.write('WAVEfmt ',8);b.writeUInt32LE(16,16);b.writeUInt16LE(1,20);b.writeUInt16LE(1,22);b.writeUInt32LE(R,24);b.writeUInt32LE(R*2,28);b.writeUInt16LE(2,32);b.writeUInt16LE(16,34);b.write('data',36);b.writeUInt32LE(n*2,40);let pk=0,j=0;for(let i=0;i<n;i++){pk=Math.max(pk,Math.abs(out[i]));if(i)j=Math.max(j,Math.abs(out[i]-out[i-1]));b.writeInt16LE(Math.round(out[i]*32767),44+i*2)}fs.writeFileSync(name+'.wav',b);const lv=[];for(let i=0;i+R/2<=n;i+=R/2)lv.push((20*Math.log10(rms(out,i,i+R/2))).toFixed(0));console.log(name,(n/R).toFixed(1)+' s','rms',(20*Math.log10(rms(out))).toFixed(1),'peak',pk.toFixed(2),'seam',Math.abs(out[0]-out[n-1]).toFixed(3),'largest step',j.toFixed(3),'\n   level each half second:',lv.join(' '))};
const sw=load(692840),big=load(818691),two=load(866635),one=load(531235);
// calmest stretch of the swarm: least sound above 2.5 kHz (birds) and no sudden bumps
let hp=new Float32Array(sw.length);{const a=Math.exp(-2*Math.PI*2500/R);let l=0;for(let i=0;i<sw.length;i++){l=(1-a)*sw[i]+a*l;hp[i]=sw[i]-l}}
const h=Math.round(.25*R),q=[];for(let i=0;i+h<sw.length;i+=h){let p=0;for(let k=i;k<i+h;k++)p=Math.max(p,Math.abs(sw[k]));q.push([rms(hp,i,i+h),p])}
const LS=20,len=Math.ceil((LS+X)*4);let best=1e9,from=0;for(let i=4;i+len<q.length-8;i++){const w=q.slice(i,i+len);const v=Math.max(...w.map(z=>z[0]))*3+Math.max(...w.map(z=>z[1]));if(v<best){best=v;from=i*.25}}console.log('swarm taken from',from,'s');
const P=[[big,39.1,41.4],[one,4.9,6.0],[big,28.9,30.9],[big,9.0,9.7],[big,22.4,24.5],[big,4.0,5.0],[big,31.9,32.7],[big,18.1,19.1]];
const A=bed(sw,from,LS);save('A real swarm',A);
const B=bed(two,.6,15);[[0,1.2,2.6],[1,4.9,2.3],[3,7.3,2.0],[4,9.0,2.3],[2,12.6,2.6]].forEach(([p,at,l])=>pass(B,...P[p],at,l));save('B big flies passing close',B);
const C=bed(sw,from,LS).map(v=>v*.6);[[0,.9,2.6],[3,4.1,1.7],[1,5.8,2.4],[5,7.9,1.5],[2,10.1,2.5],[7,13.0,1.6],[4,15.2,2.2],[6,18.2,1.8]].forEach(([p,at,l])=>pass(C,...P[p],at,l));save('C swarm with flies passing close',C);

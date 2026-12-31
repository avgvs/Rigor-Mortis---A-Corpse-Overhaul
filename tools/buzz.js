// The buzz of flies, made from nothing: a few of them that come closer and go away again. Everything in it fits into the length a
// whole number of times, so that it goes on without a seam: node buzz.js out.wav
const fs=require('fs'),R=44100,SEC=9,N=R*SEC,out=new Float64Array(N);let sd=77;const rnd=()=>(sd=(sd*1103515245+12345)&0x7fffffff)/0x7fffffff,TAU=2*Math.PI;
// a slow, smooth change that repeats after the whole length
const drift=(most,size)=>{const w=[];for(let k=1;k<=most;k++)w.push([k,(rnd()*2-1)*size/Math.sqrt(k),rnd()*TAU]);return t=>w.reduce((s,[k,a,p])=>s+a*Math.sin(TAU*k*t/SEC+p),0)};
for(const[base,loud]of[[172,1],[196,.8],[214,.75],[238,.5],[187,.6]]){const pitch=drift(22,.028),dist=drift(9,1.0),shake=drift(60,.10),bright=drift(12,.35),wave=[];
let sum=0;const step=new Float64Array(N);for(let i=0;i<N;i++){step[i]=base*(1+pitch(i/R));sum+=step[i]/R}const fit=Math.round(sum)/sum;let ph=0;const tone=[...Array(14)].map((_,h)=>[h+1,(h===0?.55:h===1?1:1/Math.pow(h+.4,1.15)),rnd()*TAU]);
for(let i=0;i<N;i++){const t=i/R,near=1/(1+Math.exp(-2.2*(dist(t)-.35))),b=1+bright(t);ph+=step[i]*fit/R;let s=0;for(const[h,a,p]of tone)s+=a*Math.pow(.35+.65*near,(h-1)*.22*Math.max(.3,b))*Math.sin(TAU*h*ph+p);out[i]+=s*loud*(.10+.90*near)*(1+shake(t))}}
let top=0;for(const v of out)top=Math.max(top,Math.abs(v));const b=Buffer.alloc(44+N*2);b.write('RIFF',0);b.writeUInt32LE(36+N*2,4);b.write('WAVEfmt ',8);b.writeUInt32LE(16,16);b.writeUInt16LE(1,20);b.writeUInt16LE(1,22);b.writeUInt32LE(R,24);b.writeUInt32LE(R*2,28);b.writeUInt16LE(2,32);b.writeUInt16LE(16,34);b.write('data',36);b.writeUInt32LE(N*2,40);
let e=0;for(let i=0;i<N;i++){const v=Math.tanh(out[i]/top*1.6)*.6;e+=v*v;b.writeInt16LE(Math.round(v*32767),44+i*2)}fs.mkdirSync(require('path').dirname(process.argv[2]),{recursive:true});fs.writeFileSync(process.argv[2],b);
let jump=0;for(let i=1;i<N;i++)jump=Math.max(jump,Math.abs(out[i]-out[i-1]));console.log('buzz ok:',SEC,'s, level',(10*Math.log10(e/N)).toFixed(1),'dB, step at the seam',(Math.abs(out[0]-out[N-1])/top).toFixed(3),'largest elsewhere',(jump/top).toFixed(3));

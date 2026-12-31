// The cawing of crows, cut from real recordings. Both are CC0, from freesound.org: 75162 crow (nigelcoop), 274439 raven caw (KiddoFish86).
// First each one as mono, 44100 Hz, raw 32 bit floats named <number>.f32, with ffmpeg:
//   -af "pan=mono|c0=c0,highpass=f=220,highpass=f=220,lowpass=f=10000" -ar 44100 -f f32le
// Then: node crowsound.js folder-with-both out-folder. The mod plays one of them by chance, Sound/FX/NPC/LVX_Crow_01.wav and on
const fs=require('fs'),R=44100,[,,IN,OUT]=process.argv;const load=id=>{const b=fs.readFileSync(IN+'/'+id+'.f32');return new Float32Array(b.buffer.slice(b.byteOffset,b.byteOffset+(b.length>>2)*4))};
const a=load(75162),b=load(274439);
// from, to, when it starts, how fast it plays (lower = deeper), how loud
const cut=(x,f,t,at,by=1,level=1)=>({x,f,t,at,by,level});
const all=[[cut(a,.04,.98,0)],[cut(a,1.12,1.9,0),cut(a,1.89,2.6,.77)],[cut(a,2.74,3.48,0)],[cut(a,.04,.98,0,.93),cut(a,1.12,1.88,.95,.93),cut(a,2.74,3.45,1.75,.93,.8)],
[cut(b,3.34,3.75,0,.82),cut(b,1.96,2.4,.48,.82),cut(b,9.70,10.1,.98,.82,.85)],[cut(b,88.04,88.5,0,.78)],[cut(b,44.98,45.4,0,.8),cut(b,45.66,46.05,.55,.8)],[cut(a,1.12,1.9,0,1.05),cut(a,1.12,1.88,.72,1.02,.85)]];
all.forEach((cuts,i)=>{const n=Math.ceil(Math.max(...cuts.map(c=>c.at+(c.t-c.f)/c.by))*R+.5*R),y=new Float64Array(n);for(const c of cuts){const len=Math.floor((c.t-c.f)/c.by*R),o=Math.round(c.at*R),fi=.012*R,fo=.09*R;let m=0;for(let k=Math.round(c.f*R);k<c.t*R;k++)m=Math.max(m,Math.abs(c.x[k]));for(let k=0;k<len;k++){const p=c.f*R+k*c.by,j=Math.floor(p),v=c.x[j]+(c.x[j+1]-c.x[j])*(p-j);y[o+k]+=v/m*c.level*Math.min(1,k/fi,(len-k)/fo)}}
// a faint answer from the land around it
const w=Float64Array.from(y);for(const[d,g]of[[.13,.07],[.21,.05],[.34,.03]]){const D=Math.round(d*R);let l=0;for(let k=D;k<n;k++){l+=.25*(y[k-D]-l);w[k]+=l*g}}
let pk=0;for(const v of w)pk=Math.max(pk,Math.abs(v));const o=Buffer.alloc(44+n*2);o.write('RIFF',0);o.writeUInt32LE(36+n*2,4);o.write('WAVEfmt ',8);o.writeUInt32LE(16,16);o.writeUInt16LE(1,20);o.writeUInt16LE(1,22);o.writeUInt32LE(R,24);o.writeUInt32LE(R*2,28);o.writeUInt16LE(2,32);o.writeUInt16LE(16,34);o.write('data',36);o.writeUInt32LE(n*2,40);for(let k=0;k<n;k++)o.writeInt16LE(Math.round(w[k]/pk*.8*32767),44+k*2);fs.writeFileSync(OUT+'/LVX_Crow_0'+(i+1)+'.wav',o);console.log(i+1,(n/R).toFixed(2)+' s')});

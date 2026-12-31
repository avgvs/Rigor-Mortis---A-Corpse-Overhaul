// Twenty flies in one mesh, each on a bone of its own that the plugin moves. Made from woundmesh.js: node flies.js out.nif texture-folder
const fs=require('fs');const [,,OUT,TEX]=process.argv,COUNT=20,SPREAD=20;
class W{constructor(){this.p=[]}raw(b){this.p.push(b);return this}n(s,f,v){const b=Buffer.alloc(s);b[f](v);return this.raw(b)}u4(...v){v.forEach(x=>this.n(4,'writeUInt32LE',x>>>0));return this}u2(...v){v.forEach(x=>this.n(2,'writeUInt16LE',x));return this}u1(...v){return this.raw(Buffer.from(v))}f(...v){v.forEach(x=>this.n(4,'writeFloatLE',x));return this}str(s){return this.u4(s.length).raw(Buffer.from(s,'latin1'))}get b(){return Buffer.concat(this.p)}}
const half=v=>{if(!v)return 0;if(v<0)return 0x8000|half(-v);const e=Math.floor(Math.log2(v));if(e<-14)return Math.round(v*2**24);let m=Math.round((v/2**e-1)*1024),x=e+15;if(m===1024){m=0;x++}return x<<10|m};
// One fly: y is ahead, z is up. A person is about 128 tall
const P=[],T=[],unit=v=>{const l=Math.hypot(...v)||1;return v.map(x=>x/l)},SIDES=6,rings=[[-.50,0],[-.42,.10],[-.24,.17],[-.03,.10],[.10,.15],[.24,.13],[.30,.07],[.36,.12],[.44,.10],[.48,0]];
rings.forEach(([y,r],i)=>{for(let s=0;s<=SIDES;s++){const a=2*Math.PI*s/SIDES,c=Math.cos(a),z=Math.sin(a),slope=i===0?-1:i===rings.length-1?1:0;P.push({p:[c*r,y,z*r*.9],n:unit([c*(1-Math.abs(slope)),slope,z*(1-Math.abs(slope))]),t:[0,1,0],uv:[s/SIDES*.45+.02,.02+.96*(y+.5)/.98]})}});
for(let r=0;r+1<rings.length;r++)for(let s=0;s<SIDES;s++){const a=r*(SIDES+1)+s,b=a+1,c=a+SIDES+1,d=c+1;if(r>0)T.push([a,c,b]);if(r+2<rings.length)T.push([b,c,d])}
for(const q of [-1,1]){const o=P.length;[[.06,.14,.12,0,1],[.34,-.10,.20,.6,1],[.40,-.52,.17,1,.4],[.16,-.60,.13,1,0],[.05,-.20,.12,.4,0]].forEach(([x,y,z,u,v])=>P.push({p:[q*x,y,z],n:[0,0,1],t:[0,1,0],uv:[.53+u*.44,.03+v*.94]}));T.push([o,o+1,o+4],[o+1,o+2,o+4],[o+2,o+3,o+4])}
const ID=[1,0,0,0,1,0,0,0,1],S=[],si=s=>{let i=S.indexOf(s);if(i<0)i=S.push(s)-1;return i},blocks=[],add=(t,w)=>blocks.push([t,w.b])-1,av=(n,f,t)=>new W().u4(si(n),0,-1,f).f(...t,...ID,1).u4(-1);
const at=i=>[(i%5-2)*SPREAD,(Math.floor(i/5)-1.5)*SPREAD,0],nB=COUNT,SHAPE=1+nB;
{const w=av('LVX_Flies',14,[0,0,0]);w.u4(nB+1);for(let i=0;i<=nB;i++)w.u4(1+i);w.u4(0);add('BSFadeNode',w)}
for(let i=0;i<nB;i++){const w=av('LVX_Fly'+i,14,at(i));w.u4(0,0);add('NiNode',w)}
const DESC=0x7b0008765040bn,desc=()=>{const b=Buffer.alloc(8);b.writeBigUInt64LE(DESC);return b};
add('BSTriShape',av('LVX_FliesShape',14,[0,0,0]).f(0,0,0,SPREAD*3).u4(SHAPE+1,SHAPE+4,SHAPE+6).raw(desc()).u2(0,0).u4(0,0));
{const w=new W().u4(SHAPE+2,SHAPE+3,0,nB);for(let i=0;i<nB;i++)w.u4(1+i);w.u4(1).u2(0x101,32);add('BSDismemberSkinInstance',w)}
const N=P.length;{const w=new W().f(...ID,0,0,0,1).u4(nB).u1(1);for(let k=0;k<nB;k++){w.f(...ID,...at(k).map(x=>-x),1).f(0,0,0,1).u2(N);for(let i=0;i<N;i++)w.u2(k*N+i).f(1)}add('NiSkinData',w)}
const tris=[];for(let k=0;k<nB;k++)for(const t of T)tris.push(t.map(i=>i+k*N));const by=x=>Math.round(Math.min(1,Math.max(0,x*.5+.5))*255),cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
{const vd=new W();for(let k=0;k<nB;k++)for(const{p,n,t,uv}of P){const c=at(k),x=unit(cross(t,n)),al=unit(cross(n,x));vd.f(...p.map((v,i)=>v+c[i]),x[0]).u2(...uv.map(half)).u1(...n.map(by),by(x[1]),...al.map(by),by(x[2]),255,255,255,255).u2(half(1),0,0,0).u1(k,0,0,0)}
const nv=N*nB,w=new W().u4(1,vd.b.length,44).raw(desc()).raw(vd.b).u2(nv,tris.length,nB,0,4);for(let i=0;i<nB;i++)w.u2(i);
w.u1(1);for(let i=0;i<nv;i++)w.u2(i);w.u1(1);for(let i=0;i<nv;i++)w.f(1,0,0,0);w.u1(1);tris.forEach(t=>w.u2(...t));w.u1(1);for(let i=0;i<nv;i++)w.u1(Math.floor(i/N),0,0,0);w.u1(0,0).raw(desc());tris.forEach(t=>w.u2(...t));add('NiSkinPartition',w)}
// specular, skinned, no shadow, seen from both sides
add('BSLightingShaderProperty',new W().u4(0,-1,0,-1,0x82400103,0x8031).f(0,0,1,1).u4(SHAPE+5).f(0,0,0,1).u4(3).f(1,0,60,.45,.55,.55,.35,.3,2));
add('BSShaderTextureSet',(()=>{const w=new W().u4(9).str('textures\\effects\\LVX_Fly.dds').str('textures\\effects\\LVX_Fly_n.dds');for(let i=0;i<7;i++)w.u4(0);return w})());
add('NiAlphaProperty',new W().u4(-1,0,-1).u2(0x12ed).u1(8));
const types=[...new Set(blocks.map(b=>b[0]))],h=new W().raw(Buffer.from('Gamebryo File Format, Version 20.2.0.7\n')).u4(0x14020007).u1(1).u4(12,blocks.length,100);for(let i=0;i<3;i++)h.u1(1,0);
h.u2(types.length);types.forEach(t=>h.str(t));blocks.forEach(b=>h.u2(types.indexOf(b[0])));blocks.forEach(b=>h.u4(b[1].length));h.u4(S.length,Math.max(...S.map(s=>s.length)));S.forEach(s=>h.str(s));h.u4(0);
fs.writeFileSync(OUT,Buffer.concat([h.b,...blocks.map(b=>b[1]),new W().u4(1,0).b]));
const n=require('./nif.js')(OUT),b=n.b,last=n.B.at(-1);if(last.o+last.s+8!==b.length)throw Error('length');const q=n.B.find(x=>x.t==='NiSkinPartition');let o=q.o+20+b.readUInt32LE(q.o+4);const nv=b.readUInt16LE(o),nt=b.readUInt16LE(o+2),nb=b.readUInt16LE(o+4);o+=10+2*nb+1+2*nv+1+16*nv+1+6*nt+1+4*nv+2+8+6*nt;if(o!==q.o+q.s)throw Error('partition');const s=n.B.find(x=>x.sh!==undefined);
// which way do the triangles face? As those of the maggots and the game: away from the middle
let out=0;for(const t of T.slice(0,(rings.length-2)*SIDES*2)){const[a,c,d]=t.map(i=>P[i].p),f=cross(c.map((v,i)=>v-a[i]),d.map((v,i)=>v-a[i])),m=a.map((v,i)=>(v+c[i]+d[i])/3);out+=f[0]*m[0]+f[2]*m[2]>0?1:-1}
console.log('mesh ok:',nv,'points,',nt,'triangles,',nb,'bones,',n.B[s.sh].t,n.B[s.al].t,'facing out',out);
// The body on the left half of the texture, the wings on the right, mostly clear
const Z=64,cl=x=>Math.min(1,Math.max(0,x)),C=new Float32Array(Z*Z*4),M=new Float32Array(Z*Z*4);for(let y=0;y<Z;y++)for(let x=0;x<Z;x++){const u=x/Z,v=y/Z,i=(y*Z+x)*4;if(u<.5){const eye=v>.86,band=v<.45&&Math.sin(v*70)>.35;C.set(eye?[.13,.025,.02,1]:band?[.012,.013,.015,1]:[.028,.034,.034,1],i);M.set([.5,.5,1,eye?.6:.4],i)}else{const w=(u-.5)*2,vein=Math.abs(Math.sin(v*13+w*3))<.12||v<.06||v>.94;C.set([.07,.07,.065,vein?.60:.34],i);M.set([.5,.5,1,.06],i)}}
const dds=(im,f)=>{const mips=[];let n=Z,c=im;for(;;){const b=Buffer.alloc(n*n*4);for(let i=0;i<n*n;i++)[2,1,0,3].forEach((k,j)=>b[i*4+j]=Math.round(cl(c[i*4+k])*255));mips.push(b);if(n===1)break;const h=n>>1,d=new Float32Array(h*h*4);for(let y=0;y<h;y++)for(let x=0;x<h;x++)for(let k=0;k<4;k++)d[(y*h+x)*4+k]=(c[(2*y*n+2*x)*4+k]+c[(2*y*n+2*x+1)*4+k]+c[((2*y+1)*n+2*x)*4+k]+c[((2*y+1)*n+2*x+1)*4+k])/4;c=d;n=h}
const H=Buffer.alloc(128);H.write('DDS ',0);[124,0x2100f,Z,Z,Z*4,0,mips.length].forEach((v,i)=>H.writeUInt32LE(v,4+i*4));H.writeUInt32LE(32,76);H.writeUInt32LE(0x41,80);H.writeUInt32LE(32,88);H.writeUInt32LE(0xff0000,92);H.writeUInt32LE(0xff00,96);H.writeUInt32LE(0xff,100);H.writeUInt32LE(0xff000000,104);H.writeUInt32LE(0x401008,108);fs.writeFileSync(f,Buffer.concat([H,...mips]))};
dds(C,TEX+'/LVX_Fly.dds');dds(M,TEX+'/LVX_Fly_n.dds');

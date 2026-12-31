// Eight crows in one mesh, seen from below as they circle. Each has a bone for the body, and two for each wing: the arm and the hand.
// The plugin moves them. Made like flies.js: node crows.js out.nif texture-folder
const fs=require('fs');const [,,OUT,TEX]=process.argv,COUNT=8,SPREAD=100,EACH=5;
class W{constructor(){this.p=[]}raw(b){this.p.push(b);return this}n(s,f,v){const b=Buffer.alloc(s);b[f](v);return this.raw(b)}u4(...v){v.forEach(x=>this.n(4,'writeUInt32LE',x>>>0));return this}u2(...v){v.forEach(x=>this.n(2,'writeUInt16LE',x));return this}u1(...v){return this.raw(Buffer.from(v))}f(...v){v.forEach(x=>this.n(4,'writeFloatLE',x));return this}str(s){return this.u4(s.length).raw(Buffer.from(s,'latin1'))}get b(){return Buffer.concat(this.p)}}
const half=v=>{if(!v)return 0;if(v<0)return 0x8000|half(-v);const e=Math.floor(Math.log2(v));if(e<-14)return Math.round(v*2**24);let m=Math.round((v/2**e-1)*1024),x=e+15;if(m===1024){m=0;x++}return x<<10|m};
const unit=v=>{const l=Math.hypot(...v)||1;return v.map(x=>x/l)},cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
// One crow, as large as a raven: y is ahead, z is up, a person is about 128 tall. Bones: 0 body, 1 2 right arm and hand, 3 4 left
const ARM=3.5,HAND=19,P=[],T=[];
const point=(p,n,uv,w=[[0,1]])=>P.push({p,n,t:[0,1,0],uv,w})-1;
const SIDES=8,rings=[[-19,.6,.5],[-14,2.2,1.6],[-7,4.2,3.8],[1,5,4.7],[8,4.3,4.1],[12,3.2,3.2],[15,3.1,3.2],[17.6,2.5,2.5],[19,1.2,1.3],[21.5,.75,.8],[24.5,.1,.1]],at0=y=>y>10?1.2:0;
rings.forEach(([y,rx,rz],i)=>{const a0=rings[Math.max(0,i-1)],a1=rings[Math.min(rings.length-1,i+1)],slope=-(a1[1]-a0[1])/(a1[0]-a0[0]);for(let s=0;s<=SIDES;s++){const a=2*Math.PI*s/SIDES,c=Math.cos(a),z=Math.sin(a);point([c*rx,y,z*rz+at0(y)],unit([c,slope,z]),[s/SIDES*.4+.03,.03+.94*(y+19)/43.5])}});
for(let r=0;r+1<rings.length;r++)for(let s=0;s<SIDES;s++){const a=r*(SIDES+1)+s,b=a+1,c=a+SIDES+1,d=c+1;T.push([a,c,b],[b,c,d])}
// flat parts: the feathers run along v
const fuv=(u,v)=>[.53+u*.44,.03+v*.94];
{const tail=[[-1,-26],[-.72,-29],[-.36,-31],[0,-31.8],[.36,-31],[.72,-29],[1,-26]],l=tail.map(([u])=>point([u*2,-13,.3],[0,0,1],fuv(u*.5+.5,.1))),e=tail.map(([u,y])=>point([u*8.5,y,.2-Math.abs(u)*.5],[0,0,1],fuv(u*.5+.5,1)));for(let i=0;i<6;i++)T.push([l[i],l[i+1],e[i]],[l[i+1],e[i+1],e[i]])}
for(const q of [1,-1]){const A=q>0?1:3,HB=A+1,blend=x=>x<=2?[[0,1]]:x<ARM+3?[[A,(x-2)/(ARM+1)],[0,1-(x-2)/(ARM+1)]]:x<HAND-3?[[A,1]]:x<HAND+3?[[HB,(x-HAND+3)/6],[A,1-(x-HAND+3)/6]]:[[HB,1]];
const arch=x=>1.6+1.4*Math.sin(Math.min(1,x/38)*Math.PI),put=(x,y,u,v)=>{const n=unit([q*(x-19)*.012,0,1]);return point([q*x,y,arch(x)],n,fuv(u,v),blend(x).filter(k=>k[1]>.001))};
const span=[[1.5,8,-8],[5,9.6,-10.5],[10,11,-11.4],[15,12.6,-11.2],[19,13.6,-10.6],[23,13.4,-9.6],[27,12.2,-7.6],[30,10.6,-4.6]],row=span.map(([x,l,t],i)=>[0,.22,.6,1].map(v=>put(x,l+(t-l)*v,i/12,v)));
for(let i=0;i+1<row.length;i++)for(let k=0;k<3;k++)T.push([row[i][k],row[i][k+1],row[i+1][k]],[row[i+1][k],row[i][k+1],row[i+1][k+1]]);
// the long feathers at the tip stand apart like fingers
[[29,10.4,4,14.5],[29.4,7.6,-9,15.8],[29.4,4.4,-22,15.4],[28.6,1.2,-37,14],[27,-2,-52,12.6],[24.6,-4.6,-66,10.8]].forEach(([x,y,a,len],i)=>{const c=Math.cos(a*Math.PI/180),s=Math.sin(a*Math.PI/180),m=[[-3.5,1.7],[len*.45,2.05],[len*.85,1.5],[len,.3]].map(([d,w],k)=>[-1,1].map(e=>put(x+d*c-e*w*s,y+d*s+e*w*c,.62+i*.06+e*.02,.05+k*.31)));for(let k=0;k<3;k++)T.push([m[k][0],m[k+1][0],m[k][1]],[m[k][1],m[k+1][0],m[k+1][1]])})}
const ID=[1,0,0,0,1,0,0,0,1],S=[],si=s=>{let i=S.indexOf(s);if(i<0)i=S.push(s)-1;return i},blocks=[],add=(t,w)=>blocks.push([t,w.b])-1,av=(n,f,t)=>new W().u4(si(n),0,-1,f).f(...t,...ID,1).u4(-1);
const at=i=>[(i%4-1.5)*SPREAD,(Math.floor(i/4)-.5)*SPREAD,0],nB=COUNT*EACH,SHAPE=1+nB,JOINT=[[0,0,0],[ARM,2,1.6],[HAND-ARM,0,0],[-ARM,2,1.6],[ARM-HAND,0,0]],FAR=[0,0,0,0,0].map((_,b)=>b===2||b===4?JOINT[b].map((v,i)=>v+JOINT[b-1][i]):JOINT[b]),NAME=['','R','RR','L','LL'],KIDS=[[1,3],[2],[],[4],[]];
{const w=av('LVX_Crows',14,[0,0,0]);w.u4(COUNT+1);for(let i=0;i<COUNT;i++)w.u4(1+i*EACH);w.u4(SHAPE).u4(0);add('BSFadeNode',w)}
for(let i=0;i<COUNT;i++)for(let b=0;b<EACH;b++){const w=av('LVX_Crow'+i+NAME[b],14,b?JOINT[b]:at(i));w.u4(KIDS[b].length,...KIDS[b].map(k=>1+i*EACH+k),0);add('NiNode',w)}
const DESC=0x7b0008765040bn,desc=()=>{const b=Buffer.alloc(8);b.writeBigUInt64LE(DESC);return b};
add('BSTriShape',av('LVX_CrowsShape',14,[0,0,0]).f(0,0,0,SPREAD*3).u4(SHAPE+1,SHAPE+4,-1).raw(desc()).u2(0,0).u4(0,0));
{const w=new W().u4(SHAPE+2,SHAPE+3,0,nB);for(let i=0;i<nB;i++)w.u4(1+i);w.u4(1).u2(0x101,32);add('BSDismemberSkinInstance',w)}
const N=P.length;{const w=new W().f(...ID,0,0,0,1).u4(nB).u1(1);for(let k=0;k<COUNT;k++)for(let b=0;b<EACH;b++){const on=P.map((q,i)=>[i,(q.w.find(x=>x[0]===b)||[0,0])[1]]).filter(x=>x[1]>0);w.f(...ID,...at(k).map((v,i)=>-v-FAR[b][i]),1).f(0,0,0,40).u2(on.length);on.forEach(([i,v])=>w.u2(k*N+i).f(v))}add('NiSkinData',w)}
const tris=[];for(let k=0;k<COUNT;k++)for(const t of T)tris.push(t.map(i=>i+k*N));const by=x=>Math.round(Math.min(1,Math.max(0,x*.5+.5))*255),two=q=>[q.w[0],q.w[1]||[q.w[0][0],0]];
{const vd=new W();for(let k=0;k<COUNT;k++)for(const q of P){const{p,n,t,uv}=q,c=at(k),x=unit(cross(t,n)),al=unit(cross(n,x)),[a,b]=two(q);vd.f(...p.map((v,i)=>v+c[i]),x[0]).u2(...uv.map(half)).u1(...n.map(by),by(x[1]),...al.map(by),by(x[2]),255,255,255,255).u2(half(a[1]),half(b[1]),0,0).u1(k*EACH+a[0],k*EACH+b[0],0,0)}
const nv=N*COUNT,w=new W().u4(1,vd.b.length,44).raw(desc()).raw(vd.b).u2(nv,tris.length,nB,0,4);for(let i=0;i<nB;i++)w.u2(i);
w.u1(1);for(let i=0;i<nv;i++)w.u2(i);w.u1(1);for(let i=0;i<nv;i++){const[a,b]=two(P[i%N]);w.f(a[1],b[1],0,0)}w.u1(1);tris.forEach(t=>w.u2(...t));w.u1(1);for(let i=0;i<nv;i++){const[a,b]=two(P[i%N]),k=Math.floor(i/N)*EACH;w.u1(k+a[0],k+b[0],0,0)}w.u1(0,0).raw(desc());tris.forEach(t=>w.u2(...t));add('NiSkinPartition',w)}
// specular, skinned, no shadow, seen from both sides
add('BSLightingShaderProperty',new W().u4(0,-1,0,-1,0x82400103,0x8031).f(0,0,1,1).u4(SHAPE+5).f(0,0,0,1).u4(3).f(1,0,30,.36,.41,.50,.9,.3,2));
add('BSShaderTextureSet',(()=>{const w=new W().u4(9).str('textures\\effects\\LVX_Crow.dds').str('textures\\effects\\LVX_Crow_n.dds');for(let i=0;i<7;i++)w.u4(0);return w})());
const types=[...new Set(blocks.map(b=>b[0]))],h=new W().raw(Buffer.from('Gamebryo File Format, Version 20.2.0.7\n')).u4(0x14020007).u1(1).u4(12,blocks.length,100);for(let i=0;i<3;i++)h.u1(1,0);
h.u2(types.length);types.forEach(t=>h.str(t));blocks.forEach(b=>h.u2(types.indexOf(b[0])));blocks.forEach(b=>h.u4(b[1].length));h.u4(S.length,Math.max(...S.map(s=>s.length)));S.forEach(s=>h.str(s));h.u4(0);
fs.writeFileSync(OUT,Buffer.concat([h.b,...blocks.map(b=>b[1]),new W().u4(1,0).b]));
{const n=require('./nif.js')(OUT),b=n.b,last=n.B.at(-1);if(last.o+last.s+8!==b.length)throw Error('length');const q=n.B.find(x=>x.t==='NiSkinPartition');let o=q.o+20+b.readUInt32LE(q.o+4);const nv=b.readUInt16LE(o),nt=b.readUInt16LE(o+2),nb=b.readUInt16LE(o+4);o+=10+2*nb+1+2*nv+1+16*nv+1+6*nt+1+4*nv+2+8+6*nt;if(o!==q.o+q.s)throw Error('partition');if(P.some(p=>Math.abs(p.w.reduce((a,x)=>a+x[1],0)-1)>1e-6))throw Error('weights');console.log('mesh ok:',nv,'points,',nt,'triangles,',nb,'bones')}
// Black with a cold shine. The body on the left half of the texture, with a grey beak and the eyes, the feathers on the right
const Z=128,cl=x=>Math.min(1,Math.max(0,x)),C=new Float32Array(Z*Z*4),M=new Float32Array(Z*Z*4);let r=7;const rnd=()=>(r=r*48271%2147483647)/2147483647,grain=Array.from({length:Z*Z},rnd);
for(let y=0;y<Z;y++)for(let x=0;x<Z;x++){const u=x/Z,v=y/Z,i=(y*Z+x)*4,g=grain[y*Z+x]*.25+.88;if(u<.5){const beak=v>.885,s=((u-.03)/.4%1+1)%1,eye=!beak&&v>.80&&v<.835&&(Math.abs(s-.08)<.035||Math.abs(s-.42)<.035);C.set(eye?[.16,.13,.10,1]:beak?[.10,.097,.095,1]:[.055*g,.057*g,.068*g,1],i);M.set([.5,.5,1,eye?.9:beak?.35:.22*g],i)}else{const w=(u-.5)*2,q=Math.abs(w*26%1-.5)*2,line=q<.14,edge=v<.25?.8:1;C.set([.050*g*edge,.052*g*edge,.063*g*edge,1].map((c,k)=>k<3&&line?c*.45:c),i);M.set([.5+(w*26%1-.5)*.16,.5,1,line?.05:.26*g],i)}}
const dds=(im,f)=>{const mips=[];let n=Z,c=im;for(;;){const b=Buffer.alloc(n*n*4);for(let i=0;i<n*n;i++)[2,1,0,3].forEach((k,j)=>b[i*4+j]=Math.round(cl(c[i*4+k])*255));mips.push(b);if(n===1)break;const h=n>>1,d=new Float32Array(h*h*4);for(let y=0;y<h;y++)for(let x=0;x<h;x++)for(let k=0;k<4;k++)d[(y*h+x)*4+k]=(c[(2*y*n+2*x)*4+k]+c[(2*y*n+2*x+1)*4+k]+c[((2*y+1)*n+2*x)*4+k]+c[((2*y+1)*n+2*x+1)*4+k])/4;c=d;n=h}
const H=Buffer.alloc(128);H.write('DDS ',0);[124,0x2100f,Z,Z,Z*4,0,mips.length].forEach((v,i)=>H.writeUInt32LE(v,4+i*4));H.writeUInt32LE(32,76);H.writeUInt32LE(0x41,80);H.writeUInt32LE(32,88);H.writeUInt32LE(0xff0000,92);H.writeUInt32LE(0xff00,96);H.writeUInt32LE(0xff,100);H.writeUInt32LE(0xff000000,104);H.writeUInt32LE(0x401008,108);fs.writeFileSync(f,Buffer.concat([H,...mips]))};
dds(C,TEX+'/LVX_Crow.dds');dds(M,TEX+'/LVX_Crow_n.dds');
module.exports={P,T,FAR};

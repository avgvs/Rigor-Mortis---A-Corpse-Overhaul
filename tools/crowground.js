// Eight crows that stand on the ground with folded wings, in one mesh. Each has four bones: the feet, the body, the neck and the head.
// The plugin moves them. node crowground.js out.nif texture-folder
const fs=require('fs');const [,,OUT,TEX]=process.argv,COUNT=8,SPREAD=100,EACH=4;
class W{constructor(){this.p=[]}raw(b){this.p.push(b);return this}n(s,f,v){const b=Buffer.alloc(s);b[f](v);return this.raw(b)}u4(...v){v.forEach(x=>this.n(4,'writeUInt32LE',x>>>0));return this}u2(...v){v.forEach(x=>this.n(2,'writeUInt16LE',x));return this}u1(...v){return this.raw(Buffer.from(v))}f(...v){v.forEach(x=>this.n(4,'writeFloatLE',x));return this}str(s){return this.u4(s.length).raw(Buffer.from(s,'latin1'))}get b(){return Buffer.concat(this.p)}}
const half=v=>{if(!v)return 0;if(v<0)return 0x8000|half(-v);const e=Math.floor(Math.log2(v));if(e<-14)return Math.round(v*2**24);let m=Math.round((v/2**e-1)*1024),x=e+15;if(m===1024){m=0;x++}return x<<10|m};
const unit=v=>{const l=Math.hypot(...v)||1;return v.map(x=>x/l)},cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
// One crow: y is ahead, z is up, it stands at 0. Bones: 0 feet, 1 body, turns at the hips, 2 neck, 3 head
const HIP=[0,-1,10],NECK=[0,6,16.5],HEAD=[0,11,21.2],P=[],T=[],B=[[1,1]],F=[[0,1]];
const add3=(a,b,k=1)=>a.map((v,i)=>v+b[i]*k),sub=(a,b)=>add3(a,b,-1),len=v=>Math.hypot(...v),clamp=(x,a=0,b=1)=>Math.min(b,Math.max(a,x)),ramp=(x,a,b)=>{const t=clamp((x-a)/(b-a));return t*t*(3-2*t)};
let seed=11;const rnd=()=>(seed=seed*48271%2147483647)/2147483647,vary=k=>1+(rnd()-.5)*2*k;
const point=(p,n,t,uv,w,c=1)=>P.push({p,n:unit(n),t:unit(t),uv,w,c})-1;
// Places in the texture
const SKIN=(u,v)=>[.015+u*.47,.01+v*.76],VANE=(u,v,k)=>[.515+k*.245+u*.225,.012+v*.75],BEAK=(u,v)=>[.02+u*.26,.80+v*.18],LEG=(u,v)=>[.32+u*.26,.80+v*.18],EYE=(u,v)=>[.62+u*.08,.82+v*.12];
const curve=(rows,s)=>{const n=rows.length-1,i=Math.min(n-1,Math.floor(clamp(s,0,n))),t=clamp(s,0,n)-i,a=rows[Math.max(0,i-1)],b=rows[i],c=rows[i+1],d=rows[Math.min(n,i+2)];return b.map((_,k)=>.5*(2*b[k]+(c[k]-a[k])*t+(2*a[k]-5*b[k]+4*c[k]-d[k])*t*t+(3*b[k]-a[k]-3*c[k]+d[k])*t*t*t))};
// The body, from the tail to the face: y, z, half its width, half its height
const RINGS=[[-15.5,9.3,.9,.7],[-12.5,10.2,2.3,1.9],[-8,11.3,3.9,3.6],[-2,12.7,4.9,4.95],[3.2,14.4,5.05,5.3],[6.9,16.9,4.2,4.5],[9.4,19.6,3.15,3.35],[11.2,21.7,2.65,2.75],[13,23.1,2.6,2.55],[14.8,23.45,2.25,2.2],[16.1,23.2,1.45,1.5],[16.7,23.0,.5,.6]];
const bodyAt=(s,a,off=0)=>{const r=curve(RINGS,s),e=.04,x0=curve(RINGS,s-e),x1=curve(RINGS,s+e),d=unit([0,x1[0]-x0[0],x1[1]-x0[1]]),up=[0,-d[2],d[1]],c=Math.cos(a),q=Math.sin(a),n0=unit([c/r[2],up[1]*q/r[3],up[2]*q/r[3]]),l=Math.hypot(x1[0]-x0[0],x1[1]-x0[1])||1,n=unit(add3(n0,d,-((x1[2]-x0[2])*c*c+(x1[3]-x0[3])*q*q)/l));
return{p:add3([c*r[2],r[0]+up[1]*q*r[3],r[1]+up[2]*q*r[3]],n,off),n}};
const bodyW=s=>s<6?(k=>k<.01?B:k>.99?[[2,1]]:[[1,1-k],[2,k]])(ramp(s,4.1,6)):(k=>k<.01?[[2,1]]:k>.99?[[3,1]]:[[2,1-k],[3,k]])(ramp(s,6.1,7.9));
const grid=(rows)=>{for(let i=0;i+1<rows.length;i++)for(let k=0;k+1<rows[i].length;k++)T.push([rows[i][k],rows[i][k+1],rows[i+1][k]],[rows[i+1][k],rows[i][k+1],rows[i+1][k+1]])};
{const SIDES=18,rows=[];for(let s=0;s<=11.001;s+=.5)rows.push(Array.from({length:SIDES+1},(_,k)=>{const a=2*Math.PI*k/SIDES-Math.PI/2,{p,n}=bodyAt(s,a),d=sub(bodyAt(s+.05,a).p,bodyAt(s-.05,a).p);return point(p,n,d,SKIN(1-k/SIDES,s/11),bodyW(s),.8+.2*ramp(p[2],8,15))}));grid(rows)}
// A feather that lies on a surface. at(a, b, off) gives a place on it; it goes from [a0, b0] to [a1, b1], wide in the b direction
const SHAPE1=[[0,.5],[.3,.95],[.62,1],[.86,.74],[.96,.4],[1,.1]],SMALL=[[0,.6],[.5,1],[.84,.66],[1,.08]];
const feather=(at,a0,b0,a1,b1,wide,off,lift,weight,{shape=SHAPE1,tone=1,bend=0}={})=>{const kind=rnd()<.5?0:1,rows=[];
const mid=t=>[a0+(a1-a0)*t,b0+(b1-b0)*t+bend*t*t];
for(const[t,w]of shape){const[a,b]=mid(t),o=off+lift*t*t,m=at(a,b,o),e=.02,q1=at(a,b+e,o).p,q0=at(a,b-e,o).p,per=len(sub(q1,q0))/(2*e)||1;
const[c1,d1]=mid(Math.min(1,t+.02)),[c0,d0]=mid(Math.max(0,t-.02)),along=unit(sub(at(c1,d1,o).p,at(c0,d0,o).p)),side=unit(cross(along,m.n));
const right=len(sub(q1,q0))&&(q1[0]-q0[0])*side[0]+(q1[1]-q0[1])*side[1]+(q1[2]-q0[2])*side[2]>0?1:-1;
rows.push([-1,0,1].map(k=>{const g=at(a,b+right*k*wide*w/per,o-(k?.09*wide:0)),n=add3(add3(g.n,side,k*.22),along,.10);return point(g.p,n,along,VANE(.5+k*.5*(.25+.75*w),t,kind),weight(a,b),tone*(.62+.38*Math.min(1,t*1.8))*(k?.94:1))}))}grid(rows)};
// Small feathers over the head, the neck, the breast and the belly
for(let s=10.3,row=0;s>.9;s-=s>7?.52:.5,row++){const big=clamp((9.4-s)/5),n=s>9.5?8:s>7.4?11:s>5?13:12,size=s>7.4?1.15:1.5+big*.7,back=s>7.4?.85:.95;
for(let k=0;k<n;k++){const a=(k+(row%2)*.5)/n*2*Math.PI-Math.PI/2+(rnd()-.5)*.12,side=Math.abs(Math.cos(a)),top=Math.sin(a);if(s<4.6&&top>-.35)continue;if(s<1.6&&side>.9)continue;
const r=curve(RINGS,s),wide=Math.PI*(r[2]+r[3])/n*.62;feather(bodyAt,s+.1,a,Math.max(.02,s-back*vary(.12)),a+(rnd()-.5)*.08,wide,.02,s>5&&s<7.6&&top<0?.42:.2,q=>bodyW(q),{shape:SMALL,tone:vary(.10)*(.86+.14*ramp(top,-1,.3))})}}
// The folded wing: y, height of its middle, how far out, half its height
const WING=[[8,17.0,3.5,1.6],[5.4,16.7,5.0,3.4],[1.5,15.6,5.75,4.4],[-4,13.9,5.65,4.4],[-9,12.3,4.75,3.6],[-14,10.8,3.5,2.6],[-19,9.2,2.35,1.7],[-24,7.7,1.45,1.0],[-28,6.6,.8,.5]];
const wingRow=y=>{let i=0;while(i<WING.length-2&&WING[i+1][0]>y)i++;const s=i+clamp((WING[i][0]-y)/(WING[i][0]-WING[i+1][0]));return curve(WING,s)};
const wingAt=q=>{const at=(y,e)=>{const r=wingRow(y),c=clamp(e,-1.25,1.25);return[q*r[2]*(1.02-(c>0?.74*c**2.6:.46*(-c)**2.4)),y,r[1]+c*r[3]]};return(y,e,off=0)=>{const p=at(y,e),n=unit(cross(sub(at(y+.1,e),at(y-.1,e)),sub(at(y,e+.04),at(y,e-.04)))),m=n[0]*q<0?n.map(v=>-v):n;return{p:add3(p,m,off),n:m}}};
for(const q of[1,-1]){const at=wingAt(q),b=()=>B;
{const rows=[];for(const y of[8,6,3.5,.5,-3,-7,-11,-15,-19,-22])rows.push([-1.1,-.65,-.2,.25,.7,1.1].map((e,k)=>{const g=at(y,e,-.12);return point(g.p,g.n,[0,-1,0],VANE(k/5,(8-y)/30,0),B,.55)}));grid(rows)}
const row=(n,y0,e0,e1,y1,wide,off,lift,o={})=>{for(let k=0;k<n;k++){const f=n>1?k/(n-1):0,e=e0+(e1-e0)*f;feather(at,y0(f),e,y1(f)*vary(.03),e+(o.drop||0)*(1-f*.5),wide*vary(.07),off+(o.up?f:1-f)*.16,lift,b,{tone:vary(.09),...o})}};
row(7,f=>-7,-.55,.35,f=>-28+f*7.5,.95,.0,.12,{up:1});                 // the long ones
row(8,f=>-1.5+f*1,-.88,.75,f=>-14.5-f*4.5,1.25,.16,.14,{up:1});       // behind the arm
row(9,f=>3-f*.5,-.98,.9,f=>-6.5-f*1,1.12,.34,.17,{up:1});             // large coverts
row(9,f=>5-f*.2,-.95,.95,f=>-1.6,1.0,.50,.18,{shape:SMALL,up:1});
row(8,f=>6.6,-.9,.95,f=>1.8,.95,.60,.18,{shape:SMALL,up:1});
row(6,f=>8,-.8,1.0,f=>4.4,.85,.62,.16,{shape:SMALL,up:1});}
// The back, between the wings
for(let k=0;k<5;k++)for(let m=0;m<7;m++){const s=5.8-k*.75,a=Math.PI/2+(m-3+(k%2)*.4)*.25;feather(bodyAt,s,a,s-1.35,a,1.15,.42-k*.03,.3,q=>bodyW(q),{shape:SMALL,tone:vary(.08)})}
// The tail, closed: the middle feather lies on top
{const at=(y,x,off=0)=>{const t=(-11-y)/17.5;return{p:[x,y,10.3-t*5.0-x*x*.05+off],n:unit([x*.22,.28,1])}};for(let k=3;k>=0;k--)for(const q of k?[1,-1]:[1])feather(at,-11,q*k*.35,-28.4+k*k*.22,q*k*.98,1.02,.22-k*.13,.05,()=>B,{tone:vary(.06)})}
// Round things along a line: legs, toes, thighs
const tube=(line,radii,uv,weight,n=7,flat=1)=>{const rows=line.map((c,i)=>{const d=unit(sub(line[Math.min(line.length-1,i+1)],line[Math.max(0,i-1)])),x=unit(cross(d,Math.abs(d[0])>.8?[0,0,1]:[1,0,0])),y=cross(d,x),v=i/(line.length-1);return Array.from({length:n+1},(_,k)=>{const t=-2*Math.PI*k/n,m=add3(x.map(v=>v*Math.cos(t)),y,Math.sin(t)*flat);return point(add3(c,m,radii[i]),m,d,uv(k/n,v),weight(v),1)})});grid(rows)};
for(const q of[1,-1]){const thigh=[[1.3,.8,12.6],[1.75,.2,10.6],[2.25,-.7,8.8],[2.55,-1.8,7.1],[2.65,-2.7,5.9],[2.65,-3.05,5.2]].map(p=>[p[0]*q,p[1],p[2]]),rad=[2.3,2.5,2.2,1.65,1.05,.5],knee=v=>(k=>[[1,1-k],[0,k]])(ramp(v,.45,1)*.75);
tube(thigh,rad,(u,v)=>SKIN(u*.5,.9-v*.4),knee,10);
const at=(v,a,off=0)=>{const c=curve(thigh.map((p,i)=>[...p,rad[i]]),v),d=unit(sub(curve(thigh,v+.05),curve(thigh,v-.05))),x=unit(cross(d,[1,0,0])),y=cross(d,x),m=add3(x.map(k=>k*Math.cos(a)),y,Math.sin(a));return{p:add3([c[0],c[1],c[2]],m,c[3]+off),n:unit(add3(m,d,.35))}};
for(let r=0;r<5;r++)for(let k=0;k<8;k++){const v=1.05+r*.64;feather(at,v,(k+r%2*.5)/8*6.283,Math.min(4.95,v+1.35),(k+r%2*.5)/8*6.283,.92-r*.12,.03,r>2?.22:.16,x=>knee(clamp(x/5)),{shape:SMALL,tone:vary(.1)*.92})}
const foot=[q*2.65,.05,.62],feet=()=>F;tube([[q*2.65,-3.05,5.35],[q*2.65,-2.75,4.7],[q*2.65,-1.5,2.75],[q*2.65,-.25,1.0],[q*2.65,.1,.55]],[.55,.44,.37,.42,.5],LEG,feet);
for(const[g,l]of[[0,5],[30,4.1],[-27,4.2],[180,3.0]]){const r=g*Math.PI/180,o=[Math.sin(r),Math.cos(r),0],w=(d,z)=>add3([foot[0],foot[1],0],o,d).map((v,i)=>i===2?z:v);tube([w(0,.55),w(l*.22,.52),w(l*.4,.34),w(l*.6,.42),w(l*.78,.3)],[.42,.34,.27,.31,.24],LEG,feet,6);tube([w(l*.74,.34),w(l*.88,.46),w(l,.28),w(l*1.07,.03)],[.2,.17,.10,.02],BEAK,feet,5)}}
// The beak: two halves, the upper one longer and bent down at the tip
{const half=(rows,from,to,n)=>{const g=rows.map(([y,z,x,h],i)=>{const a=rows[Math.max(0,i-1)],b=rows[Math.min(rows.length-1,i+1)],d=unit([0,b[0]-a[0],b[1]-a[1]]);return Array.from({length:n+1},(_,k)=>{const t=from+(to-from)*k/n,c=Math.cos(t),s=Math.sin(t);return point([c*x*(1-.15*Math.abs(s)),y,z+s*h],[c/x*h,.12,s],d,BEAK(1-k/n,i/(rows.length-1)),[[3,1]],k===0||k===n?.12:k===1||k===n-1?.8:1)})});grid(g)};
half([[15.2,22.75,1.25,1.35],[16.4,22.7,1.12,1.28],[17.8,22.6,.93,1.17],[19.2,22.42,.72,1.04],[20.5,22.15,.5,.84],[21.6,21.8,.28,.52],[22.3,21.5,.06,.2]],-.05,Math.PI+.05,10);
half([[15.2,22.72,1.16,.95],[16.6,22.64,1.03,.92],[18.2,22.5,.80,.82],[19.8,22.27,.54,.66],[21.1,21.97,.28,.4],[21.8,21.8,.07,.12]],Math.PI-.05,2*Math.PI+.05,8);
// bristles over its base
const at=(y,a,off=0)=>{const t=(y-14.6)/3,n=unit([Math.cos(a),0,Math.sin(a)]);return{p:add3([Math.cos(a)*(1.75-t*.62),y,22.75+Math.sin(a)*(1.95-t*.62)],n,off),n}};for(let k=0;k<9;k++){const a=.1+k/8*(Math.PI-.2);feather(at,14.5,a,17.2+(rnd()-.5)*.6,a,.42,.0,.1,()=>[[3,1]],{shape:SMALL,tone:.85})}}
// The eyes
for(const q of[1,-1]){const c=[q*2.22,14.45,23.7],n0=unit([q,.28,.16]),x=unit(cross([0,0,1],n0)),y=cross(n0,x);const rows=[0,.45,.95,1.45].map(t=>Array.from({length:11},(_,k)=>{const a=(q>0?1:-1)*2*Math.PI*k/10,m=add3(add3(n0.map(v=>v*Math.cos(t)),x,Math.sin(t)*Math.cos(a)),y,Math.sin(t)*Math.sin(a));return point(add3(c,m,.37),m,y,EYE(.5+Math.sin(t)*Math.cos(a)*.5,.5+Math.sin(t)*Math.sin(a)*.5),[[3,1]],1)}));grid(rows)}
if(P.length*COUNT>65000)throw Error('too many points: '+P.length);
const ID=[1,0,0,0,1,0,0,0,1],S=[],si=s=>{let i=S.indexOf(s);if(i<0)i=S.push(s)-1;return i},blocks=[],add=(t,w)=>blocks.push([t,w.b])-1,av=(n,f,t)=>new W().u4(si(n),0,-1,f).f(...t,...ID,1).u4(-1);
const at=i=>[(i%4-1.5)*SPREAD,(Math.floor(i/4)-.5)*SPREAD,0],nB=COUNT*EACH,SHAPE=1+nB,FAR=[[0,0,0],HIP,NECK,HEAD],JOINT=FAR.map((v,b)=>b?v.map((x,i)=>x-FAR[b-1][i]):v),NAME=['','B','N','H'],KIDS=[[1],[2],[3],[]];
{const w=av('LVX_CrowsDown',14,[0,0,0]);w.u4(COUNT+1);for(let i=0;i<COUNT;i++)w.u4(1+i*EACH);w.u4(SHAPE).u4(0);add('BSFadeNode',w)}
for(let i=0;i<COUNT;i++)for(let b=0;b<EACH;b++){const w=av('LVX_Down'+i+NAME[b],14,b?JOINT[b]:at(i));w.u4(KIDS[b].length,...KIDS[b].map(k=>1+i*EACH+k),0);add('NiNode',w)}
const DESC=0x7b0008765040bn,desc=()=>{const b=Buffer.alloc(8);b.writeBigUInt64LE(DESC);return b};
add('BSTriShape',av('LVX_CrowsDownShape',14,[0,0,0]).f(0,0,0,SPREAD*3).u4(SHAPE+1,SHAPE+4,-1).raw(desc()).u2(0,0).u4(0,0));
{const w=new W().u4(SHAPE+2,SHAPE+3,0,nB);for(let i=0;i<nB;i++)w.u4(1+i);w.u4(1).u2(0x101,32);add('BSDismemberSkinInstance',w)}
const N=P.length;{const w=new W().f(...ID,0,0,0,1).u4(nB).u1(1);for(let k=0;k<COUNT;k++)for(let b=0;b<EACH;b++){const on=P.map((q,i)=>[i,(q.w.find(x=>x[0]===b)||[0,0])[1]]).filter(x=>x[1]>0);w.f(...ID,...at(k).map((v,i)=>-v-FAR[b][i]),1).f(0,0,0,40).u2(on.length);on.forEach(([i,v])=>w.u2(k*N+i).f(v))}add('NiSkinData',w)}
const tris=[];for(let k=0;k<COUNT;k++)for(const t of T)tris.push(t.map(i=>i+k*N));const by=x=>Math.round(Math.min(1,Math.max(0,x*.5+.5))*255),two=q=>[q.w[0],q.w[1]||[q.w[0][0],0]];
{const vd=new W();for(let k=0;k<COUNT;k++)for(const q of P){const{p,n,t,uv}=q,c=at(k),x=unit(cross(t,n)),al=unit(cross(n,x)),[a,b]=two(q);vd.f(...p.map((v,i)=>v+c[i]),x[0]).u2(...uv.map(half)).u1(...n.map(by),by(x[1]),...al.map(by),by(x[2]),...[0,0,0].map(()=>Math.round(clamp(q.c)*255)),255).u2(half(a[1]),half(b[1]),0,0).u1(k*EACH+a[0],k*EACH+b[0],0,0)}
const nv=N*COUNT,w=new W().u4(1,vd.b.length,44).raw(desc()).raw(vd.b).u2(nv,tris.length,nB,0,4);for(let i=0;i<nB;i++)w.u2(i);
w.u1(1);for(let i=0;i<nv;i++)w.u2(i);w.u1(1);for(let i=0;i<nv;i++){const[a,b]=two(P[i%N]);w.f(a[1],b[1],0,0)}w.u1(1);tris.forEach(t=>w.u2(...t));w.u1(1);for(let i=0;i<nv;i++){const[a,b]=two(P[i%N]),k=Math.floor(i/N)*EACH;w.u1(k+a[0],k+b[0],0,0)}w.u1(0,0).raw(desc());tris.forEach(t=>w.u2(...t));add('NiSkinPartition',w)}
// specular, skinned, with a shadow, seen from both sides
add('BSLightingShaderProperty',new W().u4(0,-1,0,-1,0x82400303,0x8031).f(0,0,1,1).u4(SHAPE+5).f(0,0,0,1).u4(3).f(1,0,30,.36,.41,.50,.9,.3,2));
add('BSShaderTextureSet',(()=>{const w=new W().u4(9).str('textures\\effects\\LVX_CrowDown.dds').str('textures\\effects\\LVX_CrowDown_n.dds');for(let i=0;i<7;i++)w.u4(0);return w})());
const types=[...new Set(blocks.map(b=>b[0]))],h=new W().raw(Buffer.from('Gamebryo File Format, Version 20.2.0.7\n')).u4(0x14020007).u1(1).u4(12,blocks.length,100);for(let i=0;i<3;i++)h.u1(1,0);
h.u2(types.length);types.forEach(t=>h.str(t));blocks.forEach(b=>h.u2(types.indexOf(b[0])));blocks.forEach(b=>h.u4(b[1].length));h.u4(S.length,Math.max(...S.map(s=>s.length)));S.forEach(s=>h.str(s));h.u4(0);
fs.writeFileSync(OUT,Buffer.concat([h.b,...blocks.map(b=>b[1]),new W().u4(1,0).b]));
{const n=require('./nif.js')(OUT),b=n.b,last=n.B.at(-1);if(last.o+last.s+8!==b.length)throw Error('length');const q=n.B.find(x=>x.t==='NiSkinPartition');let o=q.o+20+b.readUInt32LE(q.o+4);const nv=b.readUInt16LE(o),nt=b.readUInt16LE(o+2),nb=b.readUInt16LE(o+4);o+=10+2*nb+1+2*nv+1+16*nv+1+6*nt+1+4*nv+2+8+6*nt;if(o!==q.o+q.s)throw Error('partition');if(P.some(p=>Math.abs(p.w.reduce((a,x)=>a+x[1],0)-1)>1e-6))throw Error('weights');console.log('mesh ok:',nv,'points,',nt,'triangles,',nb,'bones')}
module.exports={P,T,FAR};
// The texture: small feathers on the left, two long ones on the right, below them the beak, the legs and the eye
if(TEX){const Z=512,cl=x=>clamp(x),C=new Float32Array(Z*Z*4),M=new Float32Array(Z*Z*4),H=new Float32Array(Z*Z),G=new Float32Array(Z*Z);let r=7;const rn=()=>(r=r*48271%2147483647)/2147483647,grain=Array.from({length:Z*Z},rn),
soft=(x,y,n)=>{const X=x*n,Y=y*n,i=Math.floor(X),j=Math.floor(Y),f=X-i,g=Y-j,a=(p,q)=>grain[((j+q)%Z*Z+(i+p)%Z+Z*Z)%(Z*Z)],u=f*f*(3-2*f),v=g*g*(3-2*g);return(a(0,0)*(1-u)+a(1,0)*u)*(1-v)+(a(0,1)*(1-u)+a(1,1)*u)*v};
const vane=(x,y,cut)=>{const d=Math.abs(x),slope=(y-d*.16)*92+Math.sin(y*9+cut*4)*.6,barb=Math.sin(slope*2*Math.PI)*.5+.5,rib=d<.045;return{h:rib?.9:.42-d*d*.32+barb*.12,c:rib?.62:(.92+barb*.13)*(1-.22*ramp(d,.75,1)),g:rib?.35:.62+barb*.4}};
for(let y=0;y<Z;y++)for(let x=0;x<Z;x++){const u=(x+.5)/Z,v=(y+.5)/Z,i=y*Z+x,g=soft(u,v,38)*.25+.87;let c=[.050,.052,.064],k=1,h=0,s=.3;
if(v<.785&&u<.5){const R=26,N=13;let best=-1,o=null;for(let q=0;q<3;q++){const row=Math.floor(v/.77*R)+q,cy=(row+.5)/R*.77,col=Math.round((u/.5)*N-(row%2)*.5),cx=(col+(row%2)*.5)/N*.5,dx=(u-cx)/(.5/N)*1.05,dy=(cy-v)/(.77/R)+.55;if(dy<-.2||dy>1.9)continue;const reach=1.85-dx*dx*1.5;if(dy<reach&&Math.abs(dx)<.86&&(best<0||row<best)){best=row;o=[dx,dy,reach]}}
if(o){const[dx,dy,reach]=o,e=clamp((reach-dy)/.5),f=Math.sin((dy*2.4+Math.abs(dx)*2.2)*9)*.5+.5;h=.25+.5*ramp(dy,0,1.5)+f*.07;k=(.74+.30*(1-ramp(e,0,.6))+f*.08);s=.2+.22*(1-e)+f*.08}else{k=.6;s=.1}}
else if(v<.785){const n=u<.7575?0:1,X=((u-(.515+n*.245))/.225-.5)*2,o=vane(clamp(X,-1,1),(v-.012)/.75,n);h=o.h;k=o.c;s=.42*o.g;c=[.047,.050,.066]}
else if(u<.3){const w=soft(u,v,120);c=[.058,.057,.059];k=.85+w*.35;h=.5+soft(u,v*.3,90)*.18;s=.55}
else if(u<.6){const q=(v-.8)/.18*13,m=q%1;c=[.050,.048,.048];k=m<.14?.55:1;h=m<.14?.1:.5+.2*Math.sin(m*Math.PI);s=m<.14?.1:.42}
else{const d=Math.hypot((u-.66)/.04,(v-.88)/.06);c=d<.62?[.005,.005,.006]:d<.95?[.030,.020,.013]:[.02,.02,.022];h=.5;s=1;k=1}
H[i]=h;G[i]=s;C.set([c[0]*k*g,c[1]*k*g,c[2]*k*g,1],i*4)}
for(let y=0;y<Z;y++)for(let x=0;x<Z;x++){const i=y*Z+x,at=(p,q)=>H[Math.min(Z-1,Math.max(0,y+q))*Z+Math.min(Z-1,Math.max(0,x+p))],n=unit([-(at(1,0)-at(-1,0))*1.6,-(at(0,1)-at(0,-1))*1.6,1]);M.set([n[0]*.5+.5,n[1]*.5+.5,n[2]*.5+.5,G[i]],i*4)}
const dds=(im,f)=>{const mips=[];let n=Z,c=im;for(;;){const b=Buffer.alloc(n*n*4);for(let i=0;i<n*n;i++)[2,1,0,3].forEach((k,j)=>b[i*4+j]=Math.round(cl(c[i*4+k])*255));mips.push(b);if(n===1)break;const h=n>>1,d=new Float32Array(h*h*4);for(let y=0;y<h;y++)for(let x=0;x<h;x++)for(let k=0;k<4;k++)d[(y*h+x)*4+k]=(c[(2*y*n+2*x)*4+k]+c[(2*y*n+2*x+1)*4+k]+c[((2*y+1)*n+2*x)*4+k]+c[((2*y+1)*n+2*x+1)*4+k])/4;c=d;n=h}
const W0=Buffer.alloc(128);W0.write('DDS ',0);[124,0x2100f,Z,Z,Z*4,0,mips.length].forEach((v,i)=>W0.writeUInt32LE(v,4+i*4));W0.writeUInt32LE(32,76);W0.writeUInt32LE(0x41,80);W0.writeUInt32LE(32,88);W0.writeUInt32LE(0xff0000,92);W0.writeUInt32LE(0xff00,96);W0.writeUInt32LE(0xff,100);W0.writeUInt32LE(0xff000000,104);W0.writeUInt32LE(0x401008,108);fs.writeFileSync(f,Buffer.concat([W0,...mips]))};
dds(C,TEX+'/LVX_CrowDown.dds');dds(M,TEX+'/LVX_CrowDown_n.dds');module.exports.C=C;module.exports.M=M}


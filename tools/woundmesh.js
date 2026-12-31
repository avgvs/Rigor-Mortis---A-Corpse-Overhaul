// A small square that lends its material to the flesh in the wounds: the plugin gives it other points and bones. Made from fluidmesh.js: node woundmesh.js out.nif [color.dds normal.dds]
const fs=require('fs');const B=2,V=2,HALF=4,OUT=process.argv[2],[,,,COLOR='textures\\clutter\\bones\\bloodybones.dds',NORMAL='textures\\clutter\\bones\\bloodybones_n.dds']=process.argv;
class W{constructor(){this.p=[]}raw(b){this.p.push(b);return this}n(s,f,v){const b=Buffer.alloc(s);b[f](v);return this.raw(b)}u4(...v){v.forEach(x=>this.n(4,'writeUInt32LE',x>>>0));return this}u2(...v){v.forEach(x=>this.n(2,'writeUInt16LE',x));return this}u1(...v){return this.raw(Buffer.from(v))}f(...v){v.forEach(x=>this.n(4,'writeFloatLE',x));return this}str(s){return this.u4(s.length).raw(Buffer.from(s,'latin1'))}get b(){return Buffer.concat(this.p)}}
const half=v=>{if(!v)return 0;const e=Math.floor(Math.log2(v));if(e<-14)return Math.round(v*2**24);let m=Math.round((v/2**e-1)*1024),x=e+15;if(m===1024){m=0;x++}return x<<10|m};
const ID=[1,0,0,0,1,0,0,0,1],S=[],si=s=>{let i=S.indexOf(s);if(i<0)i=S.push(s)-1;return i},blocks=[],add=(t,w)=>blocks.push([t,w.b])-1;
const av=(name,flags,t)=>new W().u4(si(name),0,-1,flags).f(...t,...ID,1).u4(-1);
const bones=[];for(let j=0;j<B;j++)for(let i=0;i<B;i++)bones.push([i,j,(i/(B-1)*2-1)*HALF,(j/(B-1)*2-1)*HALF]);
const nB=bones.length,SHAPE=1+nB;
{const w=av('LVX_WoundRoot',14,[0,0,0]);w.u4(nB+1);for(let i=0;i<=nB;i++)w.u4(1+i);w.u4(0);add('BSFadeNode',w)}
for(const[i,j,x,y]of bones){const w=av('LVX_W'+i+j,14,[x,y,0]);w.u4(0,0);add('NiNode',w)}
const DESC=0x7b0008765040bn,desc=()=>{const b=Buffer.alloc(8);b.writeBigUInt64LE(DESC);return b};
add('BSTriShape',av('LVX_Wound',14,[0,0,0]).f(0,0,0,HALF*1.5).u4(SHAPE+1,SHAPE+4,-1).raw(desc()).u2(0,0).u4(0,0));
{const w=new W().u4(SHAPE+2,SHAPE+3,0,nB);for(let i=0;i<nB;i++)w.u4(1+i);w.u4(1).u2(0x101,32);add('BSDismemberSkinInstance',w)}
const verts=[],per=bones.map(()=>[]);
for(let j=0;j<V;j++)for(let i=0;i<V;i++){const gx=i/(V-1)*(B-1),gy=j/(V-1)*(B-1),x0=Math.min(B-2,Math.floor(gx)),y0=Math.min(B-2,Math.floor(gy)),u=gx-x0,v=gy-y0;
const w=[[y0*B+x0,(1-u)*(1-v)],[y0*B+x0+1,u*(1-v)],[(y0+1)*B+x0,(1-u)*v],[(y0+1)*B+x0+1,u*v]].sort((a,b)=>b[1]-a[1]).map(([b,k])=>k>0?[b,k]:[0,0]);
w.forEach(([b,k])=>k&&per[b].push([verts.length,k]));verts.push({x:(i/(V-1)*2-1)*HALF,y:(j/(V-1)*2-1)*HALF,u:i/(V-1),v:1-j/(V-1),w})}
{const w=new W().f(...ID,0,0,0,1).u4(nB).u1(1);bones.forEach(([,,x,y],k)=>{w.f(...ID,-x,-y,0,1).f(0,0,0,40).u2(per[k].length);for(const[i,q]of per[k])w.u2(i).f(q)});add('NiSkinData',w)}
const tris=[];for(let j=0;j<V-1;j++)for(let i=0;i<V-1;i++){const a=j*V+i;tris.push([a,a+1,a+V+1],[a,a+V+1,a+V])}
{const vd=new W();for(const v of verts){vd.f(v.x,v.y,0,0).u2(half(v.u),half(v.v)).u1(128,128,255,0).u1(255,128,128,128).u1(255,255,255,255);v.w.forEach(([,k])=>vd.u2(half(k)));vd.u1(...v.w.map(([b])=>b))}
const w=new W().u4(1,vd.b.length,44).raw(desc()).raw(vd.b).u2(verts.length,tris.length,nB,0,4);for(let i=0;i<nB;i++)w.u2(i);
w.u1(1);verts.forEach((_,i)=>w.u2(i));w.u1(1);verts.forEach(v=>w.f(...v.w.map(x=>x[1])));w.u1(1);tris.forEach(t=>w.u2(...t));w.u1(1);verts.forEach(v=>w.u1(...v.w.map(x=>x[0])));w.u1(0,0).raw(desc());tris.forEach(t=>w.u2(...t));add('NiSkinPartition',w)}
// specular, skinned, shadows (maggots throw none), colors of its points
add('BSLightingShaderProperty',new W().u4(0,-1,0,-1,process.argv[3]?0x82400103:0x82400303,0x8021).f(0,0,1,1).u4(SHAPE+5).f(0,0,0,1).u4(3).f(1,0,70,.8,.66,.6,1.1,.3,2));
add('BSShaderTextureSet',(()=>{const w=new W().u4(9).str(COLOR).str(NORMAL);for(let i=0;i<7;i++)w.u4(0);return w})());
const types=[...new Set(blocks.map(b=>b[0]))],h=new W().raw(Buffer.from('Gamebryo File Format, Version 20.2.0.7\n')).u4(0x14020007).u1(1).u4(12,blocks.length,100);for(let i=0;i<3;i++)h.u1(1,0);
h.u2(types.length);types.forEach(t=>h.str(t));blocks.forEach(b=>h.u2(types.indexOf(b[0])));blocks.forEach(b=>h.u4(b[1].length));h.u4(S.length,Math.max(...S.map(s=>s.length)));S.forEach(s=>h.str(s));h.u4(0);
fs.writeFileSync(OUT,Buffer.concat([h.b,...blocks.map(b=>b[1]),new W().u4(1,0).b]));
// read it back with the reader that knows the game's own files
const n=require('./nif.js')(OUT),b=n.b,last=n.B.at(-1);if(last.o+last.s+8!==b.length)throw Error('length');const q=n.B.find(x=>x.t==='NiSkinPartition');let o=q.o+20+b.readUInt32LE(q.o+4);const nv=b.readUInt16LE(o),nt=b.readUInt16LE(o+2),nb=b.readUInt16LE(o+4);o+=10+2*nb+1+2*nv+1+16*nv+1+6*nt+1+4*nv+2+8+6*nt;if(o!==q.o+q.s)throw Error('partition');
const s=n.B.find(x=>x.sh!==undefined);for(const v of verts){const x=v.w.reduce((a,[k,w])=>a+w*bones[k][2],0),y=v.w.reduce((a,[k,w])=>a+w*bones[k][3],0);if(Math.hypot(x-v.x,y-v.y)>1e-4)throw Error('weights')}
console.log('mesh ok:',n.B.length,'blocks,',nv,'vertices,',nt,'triangles,',nb,'bones; shape ->',n.B[s.skin].t,n.B[s.sh].t,s.sh&&n.B[s.sh].s,n.B[SHAPE+5].tex.slice(0,2).join(' | '));

// The stain's mesh: a flat square, bent to the ground by 13 x 13 bones that the plugin moves. In four quarters of 7 x 7, as a
// mesh can only hang on 80 bones. node fluidmesh.js out.nif texture alpha shine
const fs=require('fs');const A=13,B=7,V=13,HALF=64,OUT=process.argv[2],TEX=process.argv[3],ALPHA=+process.argv[4],SHINE=+process.argv[5];const two=n=>String(n).padStart(2,'0');
class W{constructor(){this.p=[]}raw(b){this.p.push(b);return this}n(s,f,v){const b=Buffer.alloc(s);b[f](v);return this.raw(b)}u4(...v){v.forEach(x=>this.n(4,'writeUInt32LE',x>>>0));return this}u2(...v){v.forEach(x=>this.n(2,'writeUInt16LE',x));return this}u1(...v){return this.raw(Buffer.from(v))}f(...v){v.forEach(x=>this.n(4,'writeFloatLE',x));return this}str(s){return this.u4(s.length).raw(Buffer.from(s,'latin1'))}get b(){return Buffer.concat(this.p)}}
const half=v=>{if(!v)return 0;const e=Math.floor(Math.log2(v));if(e<-14)return Math.round(v*2**24);let m=Math.round((v/2**e-1)*1024),x=e+15;if(m===1024){m=0;x++}return x<<10|m};
const ID=[1,0,0,0,1,0,0,0,1],S=[],si=s=>{let i=S.indexOf(s);if(i<0)i=S.push(s)-1;return i},blocks=[],add=(t,w)=>blocks.push([t,w.b])-1;
const av=(name,flags,t)=>new W().u4(si(name),0,-1,flags).f(...t,...ID,1).u4(-1);
const all=[];for(let j=0;j<A;j++)for(let i=0;i<A;i++)all.push([i,j,(i/(A-1)*2-1)*HALF,(j/(A-1)*2-1)*HALF]);
const nA=all.length,nB=B*B,Q=[[0,0],[1,0],[0,1],[1,1]],SHAPE=q=>1+nA+q*4,SHADER=q=>1+nA+16+q*3,checks=[];
{const w=av('LVX_Fluid',14,[0,0,0]);w.u4(nA+4);for(let i=0;i<nA;i++)w.u4(1+i);Q.forEach((_,q)=>w.u4(SHAPE(q)));w.u4(0);add('BSFadeNode',w)}
for(const[i,j,x,y]of all){const w=av('LVX_P'+two(i)+two(j),14,[x,y,0]);w.u4(0,0);add('NiNode',w)}
const DESC=0x5b0007065040an,desc=()=>{const b=Buffer.alloc(8);b.writeBigUInt64LE(DESC);return b};
Q.forEach(([qx,qy],q)=>{
const S0=SHAPE(q),bones=[],ids=[];for(let j=0;j<B;j++)for(let i=0;i<B;i++){const k=(qy*(B-1)+j)*A+qx*(B-1)+i;ids.push(1+k);bones.push(all[k])}
add('BSTriShape',av('LVX_FluidShape'+q,14,[0,0,0]).f((qx-.5)*HALF,(qy-.5)*HALF,0,HALF*.8).u4(S0+1,SHADER(q),SHADER(q)+2).raw(desc()).u2(0,0).u4(0,0));
{const w=new W().u4(S0+2,S0+3,0,nB);ids.forEach(k=>w.u4(k));w.u4(1).u2(0x101,32);add('BSDismemberSkinInstance',w)}
const verts=[],per=bones.map(()=>[]);
for(let j=0;j<V;j++)for(let i=0;i<V;i++){const gx=i/(V-1)*(B-1),gy=j/(V-1)*(B-1),x0=Math.min(B-2,Math.floor(gx)),y0=Math.min(B-2,Math.floor(gy)),u=gx-x0,v=gy-y0,fx=(qx+i/(V-1))/2,fy=(qy+j/(V-1))/2;
const w=[[y0*B+x0,(1-u)*(1-v)],[y0*B+x0+1,u*(1-v)],[(y0+1)*B+x0,(1-u)*v],[(y0+1)*B+x0+1,u*v]].sort((a,b)=>b[1]-a[1]).map(([b,k])=>k>0?[b,k]:[0,0]);
w.forEach(([b,k])=>k&&per[b].push([verts.length,k]));verts.push({x:(fx*2-1)*HALF,y:(fy*2-1)*HALF,u:fx,v:1-fy,w})}
{const w=new W().f(...ID,0,0,0,1).u4(nB).u1(1);bones.forEach(([,,x,y],k)=>{w.f(...ID,-x,-y,0,1).f(0,0,0,24).u2(per[k].length);for(const[i,q]of per[k])w.u2(i).f(q)});add('NiSkinData',w)}
const tris=[];for(let j=0;j<V-1;j++)for(let i=0;i<V-1;i++){const a=j*V+i;tris.push([a,a+1,a+V+1],[a,a+V+1,a+V])}
{const vd=new W();for(const v of verts){vd.f(v.x,v.y,0,0).u2(half(v.u),half(v.v)).u1(128,128,255,0).u1(255,128,128,128);v.w.forEach(([,k])=>vd.u2(half(k)));vd.u1(...v.w.map(([b])=>b))}
const w=new W().u4(1,vd.b.length,40).raw(desc()).raw(vd.b).u2(verts.length,tris.length,nB,0,4);for(let i=0;i<nB;i++)w.u2(i);
w.u1(1);verts.forEach((_,i)=>w.u2(i));w.u1(1);verts.forEach(v=>w.f(...v.w.map(x=>x[1])));w.u1(1);tris.forEach(t=>w.u2(...t));w.u1(1);verts.forEach(v=>w.u1(...v.w.map(x=>x[0])));w.u1(0,0).raw(desc());tris.forEach(t=>w.u2(...t));add('NiSkinPartition',w)}
checks.push([bones,verts,ids])});
// specular, skinned, shadows, decal, tested against depth but not written to it
// one for each quarter: the game keeps what it is drawing in the shader, so two meshes must never share one
Q.forEach((_,q)=>{add('BSLightingShaderProperty',new W().u4(0,-1,0,-1,0x8e000103,0x8000).f(0,0,1,1).u4(SHADER(q)+1).f(0,0,0,1).u4(3).f(ALPHA,0,90,.62,.60,.55,SHINE,.3,2));
add('BSShaderTextureSet',(()=>{const w=new W().u4(9).str('textures\\effects\\'+TEX+'.dds').str('textures\\effects\\LVX_Fluid_n.dds');for(let i=0;i<7;i++)w.u4(0);return w})());
add('NiAlphaProperty',new W().u4(-1,0,-1).u2(0x12ed).u1(3));});
const types=[...new Set(blocks.map(b=>b[0]))],h=new W().raw(Buffer.from('Gamebryo File Format, Version 20.2.0.7\n')).u4(0x14020007).u1(1).u4(12,blocks.length,100);for(let i=0;i<3;i++)h.u1(1,0);
h.u2(types.length);types.forEach(t=>h.str(t));blocks.forEach(b=>h.u2(types.indexOf(b[0])));blocks.forEach(b=>h.u4(b[1].length));h.u4(S.length,Math.max(...S.map(s=>s.length)));S.forEach(s=>h.str(s));h.u4(0);
fs.writeFileSync(OUT,Buffer.concat([h.b,...blocks.map(b=>b[1]),new W().u4(1,0).b]));
// read it back with the reader that knows the game's own files
const n=require('./nif.js')(OUT),b=n.b,last=n.B.at(-1);if(last.o+last.s+8!==b.length)throw Error('length');
const parts=n.B.filter(x=>x.t==='NiSkinPartition');if(parts.length!==4)throw Error('quarters');for(const q of parts){let o=q.o+20+b.readUInt32LE(q.o+4);const nv=b.readUInt16LE(o),nt=b.readUInt16LE(o+2),nb=b.readUInt16LE(o+4);o+=10+2*nb+1+2*nv+1+16*nv+1+6*nt+1+4*nv+2+8+6*nt;if(o!==q.o+q.s)throw Error('partition')}
const shapes=n.B.filter(x=>x.sh!==undefined);if(shapes.length!==4)throw Error('shapes');
// where the quarters touch, both have to hang on the same points with the same weights
const seam=new Map;let shared=0;checks.forEach(([bones,verts,ids],q)=>{const s=shapes[q],K=n.B[s.skin];if(K.bones.join()!==ids.join())throw Error('bones');for(const v of verts){const x=v.w.reduce((a,[k,w])=>a+w*bones[k][2],0),y=v.w.reduce((a,[k,w])=>a+w*bones[k][3],0);if(Math.hypot(x-v.x,y-v.y)>1e-4)throw Error('weights');const key=v.x.toFixed(3)+','+v.y.toFixed(3),val=v.w.filter(x=>x[1]).map(([k,w])=>ids[k]+':'+w.toFixed(4)).sort().join()+'|'+v.u.toFixed(5)+','+v.v.toFixed(5);if(seam.has(key)){shared++;if(seam.get(key)!==val)throw Error('seam '+key)}else seam.set(key,val)}});
for(const k of ['sh','al','skin'])if(new Set(shapes.map(s=>s[k])).size!==4)throw Error('two quarters share a '+k);if(new Set(shapes.map(s=>n.B[s.skin].part)).size!==4||new Set(shapes.map(s=>n.B[s.skin].data)).size!==4)throw Error('shared skin data');shapes.forEach((s,q)=>{if(n.B[s.sh].t!=='BSLightingShaderProperty'||n.B[s.al].t!=='NiAlphaProperty'||n.B[SHADER(q)+1].t!=='BSShaderTextureSet')throw Error('order')});console.log('mesh ok:',OUT.split(/[\\/]/).pop(),n.B.length,'blocks, 4 quarters,',seam.size,'points,',shared,'shared at the seams, texture',n.B[SHADER(0)+1].tex[0]);

// Dried and skeleton bodies for Khajiit and Argonians. The body is our own without its head, which bends at the neck and has better feet.
// Heads and tails are made from the ones in Undead FX by WDog367 (skeletons by Prometheus):
// node beasts.js <dir with its unpacked files> <dist> <skeletonbeast.nif>
// Textures get names of our own, everything on the head goes to slot 60, and the tail of flesh is left out
const fs=require('fs'),nif=require('./nif.js');const [,,SRC,OUT,SK]=process.argv;
const TEX={'textures\\undeadfx\\draugr_beast_':'textures\\actors\\draugr\\LVX_DraugrBeast_','textures\\issgard\\actors\\beastskeletons\\isgard_beastskeletons':'textures\\actors\\skeleton\\LVX_SkeletonBeast'};
const retex=t=>{for(const k in TEX)if(t.toLowerCase().startsWith(k))return (TEX[k]+t.slice(k.length)).replace('Beast_d.dds','Beast.dds');return t};
const have=new Set(nif(SK).B.filter(x=>x.tr).map(x=>x.n));
const u4=v=>{const b=Buffer.alloc(4);b.writeUInt32LE(v);return b};
function sizesAt(b){let o=b.indexOf(10)+1+4+1+4;const nb=b.readUInt32LE(o);o+=8;for(let i=0;i<3;i++)o+=1+b[o];const nt=b.readUInt16LE(o);o+=2;for(let i=0;i<nt;i++)o+=4+b.readUInt32LE(o);return o+2*nb}
function convert(from,to){const n=nif(from),b=Buffer.from(n.b),cut=[],lacks=new Set,slots=new Set;
 const shapes=n.B.filter(x=>x.t==='NiTriShape');for(const x of shapes){let p=x.o+4;p+=4+4*b.readUInt32LE(p)+4+4+52+4;const s=n.B[b.readInt32LE(p+4)];x.gone=/tailout|^(female)?argoniantail$/i.test(x.n);if(x.gone)continue;
  s.bones.forEach(k=>{if(!have.has(n.B[k].n))lacks.add(n.B[k].n)});
  let o=s.o+16+4*s.bones.length;const c=b.readUInt32LE(o);for(let i=0;i<c;i++){const at=o+4+4*i+2;if(b.readUInt16LE(at)!==61)b.writeUInt16LE(60,at);slots.add(b.readUInt16LE(at))}}
 for(const x of n.B)if(x.ch){const p=x.o+4+4+4*b.readUInt32LE(x.o+4)+4+4+52+4+4;x.ch.forEach((c,i)=>{if(c>=0&&n.B[c].gone){if(b.readInt32LE(p+4*i)!==c)throw Error('child');b.writeInt32LE(-1,p+4*i);cut.push(n.B[c].n)}})}
 if(/Skeleton/.test(to))for(const x of shapes)if(!x.gone&&/skull/i.test(x.n))console.log(to.split('/').pop(),'spine points folded away',fold(n,b,x));
 const at=sizesAt(b);n.B.forEach((x,i)=>{if(b.readUInt32LE(at+4*i)!==x.s)throw Error('sizes')});
 const parts=[],left=new Set;for(const x of n.B){let d=b.subarray(x.o,x.o+x.s);if(x.tex){d=Buffer.concat([u4(x.tex.length),...x.tex.flatMap(t=>{const v=Buffer.from(retex(t),'latin1');return[u4(v.length),v]})]);b.writeUInt32LE(d.length,at+4*x.i)}parts.push(d)}
 const last=n.B[n.B.length-1];fs.writeFileSync(to,Buffer.concat([b.subarray(0,n.B[0].o),...parts,b.subarray(last.o+last.s)]));
 const c=nif(to);console.log(to.split('/').pop(),'shapes',shapes.length-cut.length,'cut',cut.join()||'-','slots',[...slots].join(),'bones a beast lacks:',[...lacks].join()||'none');return [...new Set(c.B.flatMap(x=>x.tex||[]).filter(Boolean))]}
function fold(n,b,x){let p=x.o+4;p+=4+4*b.readUInt32LE(p)+4+4+52+4;const D=n.B[b.readInt32LE(p)],s=n.B[b.readInt32LE(p+4)],P=n.B[s.part],names=s.bones.map(k=>n.B[k].n);let q=P.o;const u2=()=>{q+=2;return b.readUInt16LE(q-2)};let np=b.readUInt32LE(q);q+=4;const spine=new Set,T=[];
 for(;np--;){const nv=u2(),nt=u2(),nb=u2(),ns=u2(),nw=u2(),B=Array.from({length:nb},u2);let m=null;if(b[q++])m=Array.from({length:nv},u2);const w=q+1;if(b[q++])q+=4*nv*nw;const sl=Array.from({length:ns},u2);if(ns)throw Error('strips');if(b[q++])for(let i=0;i<nt;i++)T.push([u2(),u2(),u2()].map(i=>m?m[i]:i));const ix=q+1;if(b[q++])q+=nv*nw;q+=2;
 for(let v=0;v<nv;v++){let best=0,name;for(let k=0;k<nw;k++){const a=b.readFloatLE(w+4*(v*nw+k));if(a>best){best=a;name=names[B[b[ix+v*nw+k]]]}}if(/Spine/.test(name))spine.add(m?m[v]:v)}}
 // whole pieces only: the small ones that have a point on the spine go, the skull itself never does
 const at=i=>D.o+9+12*i,key=i=>[0,4,8].map(k=>b.readFloatLE(at(i)+k).toFixed(3)).join(),id={},up=[];const find=i=>{while(up[i]!==i)i=up[i];return i};const nv=b.readUInt16LE(D.o+4);for(let i=0;i<nv;i++){const k=key(i);id[k]??=i;up[i]=id[k]===i?i:id[k]}for(const t of T)for(const j of [1,2])up[find(t[j])]=find(t[0]);
 const all={},on={};for(let i=0;i<nv;i++){const g=find(i);all[g]=(all[g]||0)+1;if(spine.has(i))on[g]=(on[g]||0)+1}const go=new Set(Object.keys(all).filter(g=>on[g]&&all[g]<nv*.15));let c=0,first=-1;for(let i=0;i<nv;i++)if(go.has(String(find(i)))){if(first<0)first=i;else b.copy(b,at(i),at(first),at(first)+12);c++}return c+' of '+spine.size+' on the spine, '+nv+' in all, '+Object.keys(all).length+' pieces, those on the spine have '+Object.keys(on).map(g=>all[g]).join()}
// our own body without its head: triangles that touch the head become nothing, the skull's own shapes are left out
function headless(from,to){const n=nif(from),b=Buffer.from(n.b);let cut=0,kept=0;const gone=[];for(const x of n.B)if(x.ch){const p=x.o+4+4+4*b.readUInt32LE(x.o+4)+4+4+52+4+4;x.ch.forEach((c,i)=>{if(c>=0&&/^(Skull|Jaw)$/.test(n.B[c].n)){if(b.readInt32LE(p+4*i)!==c)throw Error('child');b.writeInt32LE(-1,p+4*i);gone.push(n.B[c].n);n.B[c].gone=1}})}
 const half=u=>{const e=u>>10&31,m=u&1023;return e?2**(e-15)*(1+m/1024):m*2**-24};
 for(const x of n.B)if(x.t==='BSTriShape'&&!x.gone&&n.B[x.skin]?.bones){const s=n.B[x.skin],P=n.B[s.part],names=s.bones.map(k=>n.B[k].n);{let o=s.o+16+4*s.bones.length;const c=b.readUInt32LE(o);for(let i=0;i<c;i++)b.writeUInt16LE(61,o+4+4*i+2)}
  const np=b.readUInt32LE(P.o),ds=b.readUInt32LE(P.o+4),vs=b.readUInt32LE(P.o+8),so=Number(b.readBigUInt64LE(P.o+12)>>28n&15n)*4,head=[];for(let q=P.o+20;q<P.o+20+ds;q+=vs){let best=0,m='';for(let k=0;k<4;k++){const w=half(b.readUInt16LE(q+so+2*k));if(w>best){best=w;m=names[b[q+so+8+k]]}}head.push(/Head/.test(m))}
  let q=P.o+20+ds;const u2=()=>{q+=2;return b.readUInt16LE(q-2)};for(let i=0;i<np;i++){const nv=u2(),nt=u2(),nb=u2(),ns=u2(),nw=u2();q+=2*nb;let m=null;if(b[q++])m=Array.from({length:nv},u2);if(b[q++])q+=4*nv*nw;if(ns)throw Error('strips');const lists=[];const faces=b[q++];if(faces){lists.push([q,m]);q+=6*nt}if(b[q++])q+=nv*nw;q+=2+8;lists.push([q,null]);q+=6*nt;
   lists.forEach(([at,map],j)=>{for(let t=0;t<nt;t++){const o=at+6*t,v=[0,2,4].map(k=>b.readUInt16LE(o+k));if(v.some(i=>head[map?map[i]:i])){b.writeUInt16LE(v[0],o+2);b.writeUInt16LE(v[0],o+4);if(j===lists.length-1)cut++}else if(j===lists.length-1)kept++}})}if(q!==P.o+P.s)throw Error('partition '+x.n+' '+(P.o+P.s-q))}
 fs.writeFileSync(to,b);nif(to);console.log(to.split('/').pop(),'triangles cut',cut,'kept',kept,'shapes out',gone.join()||'-')}
const C=OUT+'/meshes/actors/character/LVX_';headless(C+'DraugrM.nif',C+'DraugrBodyM.nif');headless(C+'DraugrF.nif',C+'DraugrBodyF.nif');headless(C+'Skeleton.nif',C+'SkeletonBodyM.nif');headless(C+'SkeletonF.nif',C+'SkeletonBodyF.nif');
const all=new Set;for(const [a,x] of [['draugr_','Draugr'],['','Skeleton']])for(const [s,y] of [['male','M'],['female','F']])for(const [k,z] of [['khajiit','Khajiit'],['argonian','Argonian']])
 for(const t of convert(`${SRC}/meshes_underskin_underskin_${a}${s}_${k}.nif`,`${OUT}/meshes/actors/character/LVX_${x}${z}${y}.nif`))all.add(t);
// the normal maps are half size: the first of the smaller copies inside becomes the picture
function tex(from,to,half){let b=fs.readFileSync(from);if(half){const h=b.readUInt32LE(12),w=b.readUInt32LE(16),cc=b.toString('latin1',84,88),big=w*h/(cc==='DXT1'?2:1);const d=Buffer.from(b.subarray(0,128));d.writeUInt32LE(h/2,12);d.writeUInt32LE(w/2,16);d.writeUInt32LE(big/4,20);d.writeUInt32LE(b.readUInt32LE(28)-1,28);b=Buffer.concat([d,b.subarray(128+big)])}fs.mkdirSync(to.replace(/\/[^/]*$/,''),{recursive:true});fs.writeFileSync(to,b);console.log(to.split('/').pop(),b.readUInt32LE(16),b.length)}
tex(SRC+'/textures_undeadfx_draugr_beast_d.dds',OUT+'/textures/actors/draugr/LVX_DraugrBeast.dds');tex(SRC+'/textures_undeadfx_draugr_beast_n.dds',OUT+'/textures/actors/draugr/LVX_DraugrBeast_n.dds',1);
tex(SRC+'/textures_issgard_actors_beastskeletons_isgard_beastskeletons.dds',OUT+'/textures/actors/skeleton/LVX_SkeletonBeast.dds');tex(SRC+'/textures_issgard_actors_beastskeletons_isgard_beastskeletons_n.dds',OUT+'/textures/actors/skeleton/LVX_SkeletonBeast_n.dds',1);
console.log([...all].join('\n'));

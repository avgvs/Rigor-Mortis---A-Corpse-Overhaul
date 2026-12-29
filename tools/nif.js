const fs=require('fs');
function nif(f){const b=fs.readFileSync(f);let o=b.indexOf(10)+1;const u4=()=>{const v=b.readUInt32LE(o);o+=4;return v},u2=()=>{const v=b.readUInt16LE(o);o+=2;return v};
u4();o++;u4();const nb=u4();const bs=u4();for(let i=0;i<3;i++){const l=b[o];o+=1+l}const nt=u2();const T=[];for(let i=0;i<nt;i++){const l=u4();T.push(b.toString('latin1',o,o+l));o+=l}
const ti=[];for(let i=0;i<nb;i++)ti.push(u2()&0x7fff);const sz=[];for(let i=0;i<nb;i++)sz.push(u4());const ns=u4();u4();const S=[];for(let i=0;i<ns;i++){const l=u4();S.push(b.toString('latin1',o,o+l));o+=l}const ng=u4();o+=4*ng;
const B=[];for(let i=0;i<nb;i++){B.push({i,t:T[ti[i]],o,s:sz[i]});o+=sz[i]}
const f3=(p,n)=>Array.from({length:n},(_,i)=>b.readFloatLE(p+4*i));
const av=x=>{let p=x.o;const nm=b.readInt32LE(p);p+=4;const ne=b.readUInt32LE(p);p+=4+4*ne+4;x.flags=b.readUInt32LE(p);p+=4;x.n=S[nm]||'';x.tr=f3(p,3);x.r=f3(p+12,9);x.sc=b.readFloatLE(p+48);p+=52+4;return p};
for(const x of B){if(/Node$/.test(x.t)){let p=av(x);const n=b.readUInt32LE(p);x.ch=Array.from({length:n},(_,i)=>b.readInt32LE(p+4+4*i))}
if(/Skin(Instance)$/.test(x.t)){x.data=b.readInt32LE(x.o);x.part=b.readInt32LE(x.o+4);const n=b.readUInt32LE(x.o+12);x.bones=Array.from({length:n},(_,i)=>b.readInt32LE(x.o+16+4*i))}
if(x.t==='NiSkinData'){let p=x.o+52;const n=b.readUInt32LE(p);const has=b[p+4];p+=5;x.b=[];for(let i=0;i<n;i++){const r=f3(p,9),t=f3(p+36,3),s=b.readFloatLE(p+48);p+=52+16;const k=b.readUInt16LE(p);p+=2;if(has)p+=6*k;x.b.push({r,t,s})}}
if(/Shape$/.test(x.t)&&!/^bhk/.test(x.t)){let p=av(x);x.bound=f3(p,4);x.skin=b.readInt32LE(p+16);x.sh=b.readInt32LE(p+20);x.al=b.readInt32LE(p+24);x.vd=b.readBigUInt64LE(p+28);x.tris=b.readUInt16LE(p+36);x.verts=b.readUInt16LE(p+38)}
if(x.t==='BSShaderTextureSet'){let p=x.o+4,n=b.readUInt32LE(x.o);x.tex=[];for(let i=0;i<n;i++){const l=b.readUInt32LE(p);x.tex.push(b.toString('latin1',p+4,p+4+l));p+=4+l}}}
return {B,S,b,bs}}
module.exports=nif;

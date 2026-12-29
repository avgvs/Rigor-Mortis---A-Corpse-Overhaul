// Fits a draugr or skeleton body to a person's bones: node fit.js skeleton.nif in.nif out.nif
const fs=require('fs'),nif=require('./nif.js');const [,,SK,IN,OUT]=process.argv;
const mul=(a,b)=>{const r=Array(9);for(let i=0;i<3;i++)for(let j=0;j<3;j++)r[i*3+j]=a[i*3]*b[j]+a[i*3+1]*b[3+j]+a[i*3+2]*b[6+j];return r},mv=(a,v)=>[0,1,2].map(i=>a[i*3]*v[0]+a[i*3+1]*v[1]+a[i*3+2]*v[2]),tp=a=>[a[0],a[3],a[6],a[1],a[4],a[7],a[2],a[5],a[8]];
const comb=(p,c)=>({r:mul(p.r,c.r),t:mv(p.r,c.t).map((v,i)=>v*p.s+p.t[i]),s:p.s*c.s}),inv=x=>{const r=tp(x.r);return{r,t:mv(r,x.t).map(v=>-v/x.s),s:1/x.s}};
const sk=nif(SK),W={};(function go(i,p){const x=sk.B[i];if(!x||!x.tr)return;const w=comb(p,{r:x.r,t:x.tr,s:x.sc});W[x.n]=w;for(const c of x.ch||[])go(c,w)})(0,{r:[1,0,0,0,1,0,0,0,1],t:[0,0,0],s:1});
const n=nif(IN),b=n.b;const to={'NPC Head [Jaw]':'NPC Head [Head]','NPC Head [Brow]':'NPC Head [Head]','NPC Head [Beard]':'NPC Head [Head]','NPC Pelvis [Tail]':'NPC Pelvis [Pelv]'};
let moved=0,worst=0;for(const s of n.B)if(s.bones){const q=n.B[s.data];let p=q.o+57;const at=q.b.map((x,i)=>{const o=p;p+=68;const k=b.readUInt16LE(p);p+=2+(b[q.o+56]?6*k:0);return o});
s.bones.forEach((k,i)=>{const name=n.B[k].n,t=to[name];if(!t)return;const head=n.B.find(x=>x.n===t);if(!head)throw Error('no '+t+' in '+IN);const now=comb(comb(inv(W[t]),W[name]),q.b[i]);
b.writeInt32LE(head.i,s.o+16+4*i);[...now.r,...now.t,now.s].forEach((v,j)=>b.writeFloatLE(v,at[i]+4*j));moved++;const hi=s.bones.indexOf(head.i);if(hi>=0)worst=Math.max(worst,...now.t.map((v,j)=>Math.abs(v-q.b[hi].t[j])))})}
// parts of the draugr that go: eyes and old gear. They stay in the file, but nothing points at them
const gone=/^(Eye_|Armor|Armband|Rags)/;let cut=[];for(const x of n.B)if(x.ch){const p=x.o+4+4+4*b.readUInt32LE(x.o+4)+4+4+52+4+4;x.ch.forEach((c,i)=>{if(c>=0&&n.B[c].sh!==undefined&&gone.test(n.B[c].n)){if(b.readInt32LE(p+4*i)!==c)throw Error('child');b.writeInt32LE(-1,p+4*i);cut.push(n.B[c].n)}})}
// slot 60, which clothes don't use, so both can be worn
for(const s of n.B)if(/Dismember/.test(s.t)){let o=s.o+16+4*s.bones.length;const c=b.readUInt32LE(o);for(let i=0;i<c;i++)b.writeUInt16LE(60,o+4+4*i+2)}
console.log('removed:',cut.join()||'nothing');
// the draugr's left foot has a name of its own; pad the shorter one inside its string and shift the rest
let r=b;const old='NPC L Foot [LLft ]',neu='NPC L Foot [Lft ]',o=b.indexOf(old,0,'latin1');if(o>0){const l=Buffer.alloc(4);l.writeUInt32LE(neu.length);r=Buffer.concat([b.subarray(0,o-4),l,Buffer.from(neu,'latin1'),b.subarray(o+old.length)])}
fs.writeFileSync(OUT,r);const c=nif(OUT),names=new Set;for(const s of c.B)if(s.bones)s.bones.forEach(k=>names.add(c.B[k].n));const H=new Set(nif(process.env.PERSON).B.filter(x=>x.tr).map(x=>x.n));
console.log(OUT.split('/').pop(),'refs moved',moved,'jaw vs head bind differs by',worst.toFixed(2),'bones a person lacks:',[...names].filter(x=>!H.has(x)).join()||'none');

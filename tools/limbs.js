// The draugr and skeleton bodies are made for longer shins and forearms and shorter thighs than a person has. This fits each
// limb to the person's joints: node limbs.js skeleton.nif in.nif out.nif
const fs=require('fs'),nif=require('./nif.js');const [,,SK,IN,OUT]=process.argv;
const mul=(a,b)=>{const r=Array(9);for(let i=0;i<3;i++)for(let j=0;j<3;j++)r[i*3+j]=a[i*3]*b[j]+a[i*3+1]*b[3+j]+a[i*3+2]*b[6+j];return r},mv=(a,v)=>[0,1,2].map(i=>a[i*3]*v[0]+a[i*3+1]*v[1]+a[i*3+2]*v[2]),tp=a=>[a[0],a[3],a[6],a[1],a[4],a[7],a[2],a[5],a[8]];
const comb=(p,c)=>({r:mul(p.r,c.r),t:mv(p.r,c.t).map((v,i)=>v*p.s+p.t[i]),s:p.s*c.s}),ap=(m,v)=>mv(m.r,v).map((x,i)=>x*m.s+m.t[i]);
const sk=nif(SK),W={},LOC={};(function go(i,p){const x=sk.B[i];if(!x||!x.tr)return;const w=comb(p,{r:x.r,t:x.tr,s:x.sc});W[x.n]=w;LOC[x.n]=x.tr;for(const c of x.ch||[])go(c,w)})(0,{r:[1,0,0,0,1,0,0,0,1],t:[0,0,0],s:1});
const next={Thigh:'Calf',Calf:'Foot',UpperArm:'Forearm',Forearm:'Hand'},part=n=>(/^NPC ([LR]) (\w+) ?\[/.exec(n)||[]).slice(1);
const n=nif(IN),b=n.b,half=u=>{const e=u>>10&31,m=u&1023;return e?2**(e-15)*(1+m/1024):m*2**-24};
const inv3=m=>{const [a,b,c,d,e,f,g,h,i]=m,D=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);return[e*i-f*h,c*h-b*i,b*f-c*e,f*g-d*i,a*i-c*g,c*d-a*f,d*h-e*g,b*g-a*h,a*e-b*d].map(x=>x/D)};
const binds={};for(const s of n.B)if(s.sh!==undefined&&s.skin>=0){const k=n.B[s.skin],d=n.B[k.data];k.bones.forEach((i,j)=>binds[n.B[i].n]??=d.b[j])}
// Part of the skin follows the twist bones instead, and has to shrink along with the limb: left long, the forearm reached over the hand
const limbOf=x=>{const[,p]=part(x),m=/^(UpperArm|Forearm)Twist\d/i.exec(p||'');if(!m)return x;const l=Object.keys(binds).find(y=>part(y)[0]===part(x)[0]&&part(y)[1].toLowerCase()===m[1].toLowerCase());if(!l)throw Error('no limb for '+x);return l};
const ratio={},end={};for(const name in binds){const[side,p]=part(name);if(!next[p])continue;const c=Object.keys(binds).find(x=>{const q=part(x);return q[0]===side&&q[1]===next[p]}),qa=binds[name];if(!c){console.log('no',next[p]);continue}const q=binds[c],pos=mv(tp(q.r),q.t).map(v=>-v/q.s),at=ap(qa,pos);ratio[name]=LOC[c][2]/at[2];end[name]=[at[2],LOC[c][2]]}
console.log(IN.split('/').pop(),Object.entries(ratio).map(([k,v])=>k.slice(4,-7)+' '+v.toFixed(3)).join(', '));
let moved=0,most=0;for(const s of n.B)if(s.sh!==undefined&&s.skin>=0){const k=n.B[s.skin],d=n.B[k.data],q=n.B[k.part],vs=b.readUInt32LE(q.o+8),ds=b.readUInt32LE(q.o+4),so=Number(b.readBigUInt64LE(q.o+12)>>28n&15n)*4;
const names=k.bones.map(i=>n.B[i].n);if(names.some(x=>ratio[x]&&!W[x]))throw Error('bone');
for(let i=0;i<ds/vs;i++){const p=q.o+20+i*vs,v=[0,4,8].map(x=>b.readFloatLE(p+x)),w=[0,1,2,3].map(j=>[b[p+so+8+j],half(b.readUInt16LE(p+so+2*j))]).filter(x=>x[1]>0);if(!w.some(([j])=>ratio[limbOf(names[j])]))continue;const arm=w.some(([j])=>limbOf(names[j])!==names[j]);
const M=Array(9).fill(0),T=[0,0,0],t=[0,0,0];let ok=true,sum=0;for(const[j,x]of w){const P=W[names[j]];if(!P){ok=false;break}sum+=x;const B=comb(P,{r:d.b[j].r,t:d.b[j].t,s:d.b[j].s});B.r.forEach((y,z)=>M[z]+=y*B.s*x);B.t.forEach((y,z)=>T[z]+=y*x);const m=limbOf(names[j]),l=ap(d.b[names.indexOf(m)],v),e=end[m];if(e)l[2]=arm&&l[2]>e[0]?l[2]-e[0]+e[1]:l[2]*ratio[m];ap(W[m],l).forEach((y,z)=>t[z]+=y*x)}
if(!ok)continue;const r=mv(inv3(M),t.map((y,z)=>y-T[z]));if(r.some(x=>!isFinite(x)))throw Error('nan');most=Math.max(most,Math.hypot(...r.map((x,z)=>x-v[z])));r.forEach((x,z)=>b.writeFloatLE(x,p+4*z));moved++}}
fs.writeFileSync(OUT,b);console.log('  points moved',moved,'farthest',most.toFixed(1));

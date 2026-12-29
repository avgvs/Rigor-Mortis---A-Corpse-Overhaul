const read=require('./rd.js'),fs=require('fs');const [,,SRC,OUT]=process.argv;let S;read(SRC,r=>{if(r.t==='EFSH'&&r.i.endsWith('0dc20d'))S=r.sub});
const sub=(t,b)=>{const h=Buffer.alloc(6);h.write(t,0,'latin1');h.writeUInt16LE(b.length,4);return Buffer.concat([h,b])},s0=x=>Buffer.from(x+'\0','latin1');
const rec=(t,id,fl,subs)=>{const b=Buffer.concat(subs.map(x=>sub(...x)));const h=Buffer.alloc(24);h.write(t,0,'latin1');h.writeUInt32LE(b.length,4);h.writeUInt32LE(fl,8);h.writeUInt32LE(id,12);h.writeUInt16LE(44,20);return Buffer.concat([h,b])};
function data(amount,edge){const d=Buffer.from(S.DATA[0]);if(d.length!==400)throw 'len';const f=(o,v)=>d.writeFloatLE(v,o),u=(o,v)=>d.writeUInt32LE(v>>>0,o);
u(4,5);u(8,1);u(0xc,3);u(0x5c,6); // ordinary transparency instead of adding light
for(const o of[0x10,0x38,0x138,0x13c])u(o,0xffffff);
f(0x14,3);f(0x18,0);f(0x1c,0);f(0x20,amount);f(0x24,0);f(0x28,1);f(0x2c,0);f(0x30,0); // fades in, then stays, still
f(0x34,2);f(0x3c,3);f(0x40,0);f(0x44,0);f(0x48,edge);f(0x4c,0);f(0x50,1);f(0x54,amount);f(0x58,edge);
f(0x7c,0);f(0x80,0);u(0xf4,0);for(const o of[0xf8,0xfc,0x100,0x104])f(o,0);u(0x134,0);
for(const o of[0x140,0x144,0x148])f(o,1);f(0x14c,0);f(0x150,.5);f(0x154,1);f(0x158,1);u(0x180,1<<3|1<<9);f(0x184,3);f(0x188,3);return d}
const E=(id,n,tex,a,e)=>rec('EFSH',0x01000000|id,0,[['EDID',s0(n)],['ICON',s0(tex)],['ICO2',s0('')],['NAM7',s0('')],['NAM8',s0('')],['NAM9',s0('')],['DATA',data(a,e)]]);
const body=Buffer.concat([E(0x800,'LVX_FrostLight','Effects\\LVX_FrostLight.dds',.8,.3),E(0x801,'LVX_FrostSolid','Effects\\LVX_FrostSolid.dds',.95,.4)]);
const g=Buffer.alloc(24);g.write('GRUP',0);g.writeUInt32LE(24+body.length,4);g.write('EFSH',8);const he=Buffer.alloc(12);he.writeFloatLE(1.7,0);he.writeUInt32LE(3,4);he.writeUInt32LE(0x802,8);
fs.writeFileSync(OUT,Buffer.concat([rec('TES4',0,0x200,[['HEDR',he],['CNAM',s0('AVGVS')],['MAST',s0('Skyrim.esm')],['DATA',Buffer.alloc(8)]]),g,body]));
console.log(Object.keys(S).join(' '));console.log(read(OUT,r=>console.log(r.t,r.i,r.own,r.sub.EDID[0].toString(),r.sub.ICON[0].toString(),r.sub.DATA[0].length)));

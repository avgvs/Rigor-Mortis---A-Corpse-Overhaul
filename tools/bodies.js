// Rigor Mortis.esp: two bodies that only the dead wear
const read=require('./rd.js'),fs=require('fs');const [,,SRC,OUT]=process.argv;let races;read(SRC,r=>{if(r.t==='ARMA'&&r.i.endsWith('018389'))races=r.sub.MODL});
const s0=x=>Buffer.from(x+'\0','latin1'),u4=(...v)=>{const b=Buffer.alloc(4*v.length);v.forEach((x,i)=>b.writeUInt32LE(x>>>0,4*i));return b};
const sub=(t,b)=>{const h=Buffer.alloc(6);h.write(t,0,'latin1');h.writeUInt16LE(b.length,4);return Buffer.concat([h,b])};
const rec=(t,id,fl,subs)=>{const b=Buffer.concat(subs.map(x=>sub(...x))),h=Buffer.alloc(24);h.write(t,0,'latin1');h.writeUInt32LE(b.length,4);h.writeUInt32LE(fl,8);h.writeUInt32LE(id,12);h.writeUInt16LE(44,20);return Buffer.concat([h,b])};
const grp=(t,l)=>{const b=Buffer.concat(l),h=Buffer.alloc(24);h.write('GRUP',0);h.writeUInt32LE(24+b.length,4);h.write(t,8,'latin1');return Buffer.concat([h,b])};
const SLOTS=0x40000000; // 60, on top of what the person wears
const arma=(id,n,m,f)=>rec('ARMA',0x01000000|id,0,[['EDID',s0(n)],['BOD2',u4(SLOTS,2)],['RNAM',u4(0x19)],['DNAM',Buffer.from('0a0a00000000000000000000','hex')],['MOD2',s0(m)],['MOD3',s0(f)],...races.map(r=>['MODL',r])]);
const armo=(id,n,a)=>rec('ARMO',0x01000000|id,4,[['EDID',s0(n)],['OBND',Buffer.alloc(12)],['BOD2',u4(SLOTS,2)],['RNAM',u4(0x19)],['DESC',Buffer.from([0])],['MODL',u4(0x01000000|a)],['DATA',Buffer.alloc(8)],['DNAM',u4(0)]]);
const P='Actors\\Character\\';const he=Buffer.alloc(12);he.writeFloatLE(1.7,0);he.writeUInt32LE(6,4);he.writeUInt32LE(0x804,8);
fs.writeFileSync(OUT,Buffer.concat([rec('TES4',0,0x200,[['HEDR',he],['CNAM',s0('A.V.G.V.S')],['MAST',s0('Skyrim.esm')],['DATA',Buffer.alloc(8)]]),
grp('ARMO',[armo(0x800,'LVX_BodyDraugr',0x802),armo(0x801,'LVX_BodySkeleton',0x803)]),grp('ARMA',[arma(0x802,'LVX_BodyDraugrAA',P+'LVX_DraugrM.nif',P+'LVX_DraugrF.nif'),arma(0x803,'LVX_BodySkeletonAA',P+'LVX_Skeleton.nif',P+'LVX_SkeletonF.nif')])]));
console.log(read(OUT,r=>console.log(r.t,r.i,r.sub.EDID[0].toString(),(r.sub.MODL||[]).length,r.sub.MOD2?r.sub.MOD2[0].toString()+r.sub.MOD3[0]:'')));

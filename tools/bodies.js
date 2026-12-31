// Rigor Mortis.esp: the bodies that only the dead wear
const read=require('./rd.js'),fs=require('fs');const [,,SRC,OUT]=process.argv;let races;read(SRC,r=>{if(r.t==='ARMA'&&r.i.endsWith('018389'))races=r.sub.MODL});
const s0=x=>Buffer.from(x+'\0','latin1'),u4=(...v)=>{const b=Buffer.alloc(4*v.length);v.forEach((x,i)=>b.writeUInt32LE(x>>>0,4*i));return b};
const sub=(t,b)=>{const h=Buffer.alloc(6);h.write(t,0,'latin1');h.writeUInt16LE(b.length,4);return Buffer.concat([h,b])};
const rec=(t,id,fl,subs)=>{const b=Buffer.concat(subs.map(x=>sub(...x))),h=Buffer.alloc(24);h.write(t,0,'latin1');h.writeUInt32LE(b.length,4);h.writeUInt32LE(fl,8);h.writeUInt32LE(id,12);h.writeUInt16LE(44,20);return Buffer.concat([h,b])};
const grp=(t,l)=>{const b=Buffer.concat(l),h=Buffer.alloc(24);h.write('GRUP',0);h.writeUInt32LE(24+b.length,4);h.write(t,8,'latin1');return Buffer.concat([h,b])};
const SLOTS=0x40000000,BELOW=0x80000000; // 60, on top of what the person wears. Beasts have a head in 60 and a body in 61
const arma=(id,n,m,f,sl=SLOTS)=>rec('ARMA',0x01000000|id,0,[['EDID',s0(n)],['BOD2',u4(sl,2)],['RNAM',u4(0x19)],['DNAM',Buffer.from('0a0a00000000000000000000','hex')],['MOD2',s0(m)],['MOD3',s0(f)],...races.map(r=>['MODL',r])]);
const armo=(id,n,...a)=>rec('ARMO',0x01000000|id,4,[['EDID',s0(n)],['OBND',Buffer.alloc(12)],['BOD2',u4(a.length>1?SLOTS|BELOW:SLOTS,2)],['RNAM',u4(0x19)],['DESC',Buffer.from([0])],...a.map(x=>['MODL',u4(0x01000000|x)]),['DATA',Buffer.alloc(8)],['DNAM',u4(0)]]);
const P='Actors\\Character\\';const he=Buffer.alloc(12);he.writeFloatLE(1.7,0);he.writeUInt32LE(29,4);he.writeUInt32LE(0x819,8);
// who has started to rot, so that UndeadFX leaves their body to us
const fact=rec('FACT',0x01000816,0,[['EDID',s0('LVX_RottingFaction')],['DATA',u4(1)],['CRVA',Buffer.concat([Buffer.from([1,1]),Buffer.alloc(18)])],['VENV',Buffer.alloc(12)]]);
// the buzz of flies: a loop that is heard up to 900 units away, set up as the game's dragonflies are
const buzz=rec('SNDR',0x01000817,0,[['EDID',s0('LVX_FliesLP')],['CNAM',u4(0x1EEF540A)],['GNAM',u4(0x0F23BB)],['ANAM',s0('Data\\Sound\\FX\\NPC\\LVX_Flies_LP.wav')],['ONAM',u4(0x06CB4F)],['LNAM',Buffer.from([0,8,0,0])],['BNAM',Buffer.from([0,5,0x80,0,0,0])]]);
// the cawing of crows: one of eight by chance, a bit higher or lower each time, heard up to 6000 units away
const caw=rec('SNDR',0x01000818,0,[['EDID',s0('LVX_CrowCaw')],['CNAM',u4(0x1EEF540A)],['GNAM',u4(0x0F23BB)],...[1,2,3,4,5,6,7,8].map(i=>['ANAM',s0('Data\\Sound\\FX\\NPC\\LVX_Crow_0'+i+'.wav')]),['ONAM',u4(0x0F1B1A)],['LNAM',Buffer.alloc(4)],['BNAM',Buffer.from([0,6,0x80,2,0,0])]]);
fs.writeFileSync(OUT,Buffer.concat([rec('TES4',0,0x200,[['HEDR',he],['CNAM',s0('A.V.G.V.S')],['MAST',s0('Skyrim.esm')],['DATA',Buffer.alloc(8)]]),
grp('SNDR',[buzz,caw]),
grp('ARMO',[armo(0x800,'LVX_BodyDraugr',0x802),armo(0x801,'LVX_BodySkeleton',0x803),armo(0x804,'LVX_BodyDraugrKhajiit',0x808,0x809),armo(0x805,'LVX_BodyDraugrArgonian',0x808,0x80A),armo(0x806,'LVX_BodySkeletonKhajiit',0x80B,0x80C),armo(0x807,'LVX_BodySkeletonArgonian',0x80B,0x80D),armo(0x80E,'LVX_BodyDraugrOrc',0x810),armo(0x80F,'LVX_BodySkeletonOrc',0x811),armo(0x812,'LVX_BodyDraugrElf',0x814),armo(0x813,'LVX_BodySkeletonElf',0x815)]),grp('ARMA',[arma(0x802,'LVX_BodyDraugrAA',P+'LVX_DraugrM.nif',P+'LVX_DraugrF.nif'),arma(0x803,'LVX_BodySkeletonAA',P+'LVX_Skeleton.nif',P+'LVX_SkeletonF.nif'),...[[0x808,'DraugrBody',BELOW],[0x809,'DraugrKhajiit'],[0x80A,'DraugrArgonian'],[0x80B,'SkeletonBody',BELOW],[0x80C,'SkeletonKhajiit'],[0x80D,'SkeletonArgonian'],[0x810,'DraugrOrc'],[0x811,'SkeletonOrc'],[0x814,'DraugrElf'],[0x815,'SkeletonElf']].map(([i,n,sl])=>arma(i,'LVX_'+n+'AA',P+`LVX_${n}M.nif`,P+`LVX_${n}F.nif`,sl))]),grp('FACT',[fact])]));
console.log(read(OUT,r=>console.log(r.t,r.i,r.sub.EDID[0].toString(),(r.sub.MODL||[]).length,r.sub.MOD2?r.sub.MOD2[0].toString()+r.sub.MOD3[0]:'')));

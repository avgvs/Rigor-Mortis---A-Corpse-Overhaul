const fs=require('fs'),z=require('zlib'),p=require('path');
function read(f,on){const b=fs.readFileSync(f),name=p.basename(f);let ms=[];const id=x=>((ms[x>>>24]||name)+'|'+(x&0xffffff).toString(16).padStart(6,'0')).toLowerCase();let loc=0;
(function w(o,e,cell){while(o<e){const t=b.toString('latin1',o,o+4),s=b.readUInt32LE(o+4);if(t==='GRUP'){const gt=b.readInt32LE(o+12);w(o+24,o+s,[6,8,9].includes(gt)?id(b.readUInt32LE(o+8)):cell);o+=s;continue}
const fl=b.readUInt32LE(o+8);let d=b.subarray(o+24,o+24+s);if(!/^(NAVM|LAND|INFO)$/.test(t)){if(fl&0x40000)d=z.inflateSync(d.subarray(4));const sub={};let q=0,big=0;while(q+6<=d.length){const st=d.toString('latin1',q,q+4);let l=d.readUInt16LE(q+4);if(st==='XXXX'){big=d.readUInt32LE(q+6);q+=6+l;continue}if(big){l=big;big=0}(sub[st]??=[]).push(d.subarray(q+6,q+6+l));q+=6+l}
if(t==='TES4'){ms=(sub.MAST||[]).map(x=>x.toString('latin1').replace(/\0.*$/,''));loc=fl}else on({t,i:id(b.readUInt32LE(o+12)),fl,sub,id,cell,own:(b.readUInt32LE(o+12)>>>24)>=ms.length})}else on({t,i:id(b.readUInt32LE(o+12)),fl,sub:{},id,cell});o+=24+s}})(0,b.length,null);return {ms,fl:loc}}
module.exports=read;

// SE BSA with LZ4 frames: node bsal.js file.bsa regex(on dir\file) outdir
const fs=require('fs'),path=require('path');const [,,f,flt,out]=process.argv;const fd=fs.openSync(f),rd=(p,n)=>{const b=Buffer.alloc(n);fs.readSync(fd,b,0,n,p);return b};
const h=rd(0,36),off=h.readUInt32LE(8),fl=h.readUInt32LE(12),nf=h.readUInt32LE(16),nfi=h.readUInt32LE(20),dl=h.readUInt32LE(24),fn=h.readUInt32LE(28);
const b=rd(0,off+nf*24+nf+dl+nfi*16+fn);let o=off;const D=[];for(let i=0;i<nf;i++){D.push(b.readUInt32LE(o+8));o+=24}
const F=[];for(const n of D){const l=b[o],d=b.toString('latin1',o+1,o+l);o+=1+l;for(let i=0;i<n;i++){F.push({d,s:b.readUInt32LE(o+8),o:b.readUInt32LE(o+12)});o+=16}}
for(const x of F){const e=b.indexOf(0,o);x.f=b.toString('latin1',o,e);o=e+1}
function lz4(s,size){const r=Buffer.alloc(size);let i=4,q=0;const g=s[i];i+=2;if(g&8)i+=8;i++;while(1){let n=s.readUInt32LE(i);i+=4;if(!n)break;const raw=n>>>31;n&=0x7fffffff;const e=i+n;if(raw){s.copy(r,q,i,e);q+=n;i=e;continue}
while(i<e){const t=s[i++];let l=t>>4;if(l===15){let c;do{c=s[i++];l+=c}while(c===255)}s.copy(r,q,i,i+l);q+=l;i+=l;if(i>=e)break;const d=s.readUInt16LE(i);i+=2;let m=t&15;if(m===15){let c;do{c=s[i++];m+=c}while(c===255)}m+=4;while(m--){r[q]=r[q-d];q++}}i=e;if(g&16)i+=4}return r.subarray(0,q)}
const re=new RegExp(flt,'i');for(const x of F){const p=x.d+'\\'+x.f;if(!re.test(p))continue;let c=!!(fl&4),s=x.s;if(s&0x40000000){c=!c;s&=0x3fffffff}let k=rd(x.o,s);if(fl&0x100)k=k.subarray(1+k[0]);if(c)k=lz4(k.subarray(4),k.readUInt32LE(0));fs.writeFileSync(path.join(out,p.replace(/[\\ ]/g,'_')),k);console.log(p,k.length)}

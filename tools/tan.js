// Dried skin is brown, the game's draugr are grey. Gives our dried bodies colours of their own at each point, which the game multiplies with
// whatever draugr picture is installed, and gives the picture of the beasts' heads the same change. Run once, last: node tan.js <dist>
const fs=require('fs'),path=require('path'),nif=require('./nif.js');const TAN=[.84,.66,.47];
const D=process.argv[2],dir=path.join(D,'meshes/actors/character');
const hash=(x,y,z)=>{let h=(x*374761393+y*668265263+z*2147483647)|0;h=Math.imul(h^(h>>>13),1274126177);return((h^(h>>>16))>>>0)/4294967295},ss=t=>t*t*(3-2*t),mix=(a,b,t)=>a+(b-a)*t;
const noise=(x,y,z)=>{const i=Math.floor(x),j=Math.floor(y),k=Math.floor(z),u=ss(x-i),v=ss(y-j),w=ss(z-k),g=(a,b,c)=>hash(i+a,j+b,k+c);return mix(mix(mix(g(0,0,0),g(1,0,0),u),mix(g(0,1,0),g(1,1,0),u),v),mix(mix(g(0,0,1),g(1,0,1),u),mix(g(0,1,1),g(1,1,1),u),v),w)};
// A little darker and redder in patches, so that it is not all one colour
const tint=(x,y,z)=>{const n=.6*noise(x/14,y/14,z/14)+.4*noise(x/5+50,y/5,z/5),l=.86+.26*n,r=noise(x/20,y/20+90,z/20)-.5;return[TAN[0]*l*(1+.05*r),TAN[1]*l*(1-.04*r),TAN[2]*l*(1-.10*r)].map(v=>Math.max(0,Math.min(255,Math.round(v*255))))};
for(const f of fs.readdirSync(dir).filter(f=>/^LVX_Draugr.*\.nif$/.test(f))){const N=nif(path.join(dir,f)),b=N.b;if(N.bs!==100){console.log(f,'has its own picture');continue}
const change=new Map(),head=Buffer.from(b);let points=0;
for(const x of N.B.filter(x=>x.t==='BSTriShape')){const s=N.B[x.sh],ne=b.readUInt32LE(s.o+8),q=s.o+12+4*ne+4,ts=b.readInt32LE(q+24);if(!/\\(Female)?Draugr\.dds$/i.test(N.B[ts].tex[0]))continue;
const shared=N.B.some(y=>y!==x&&y.sh===x.sh);if(shared)throw f+' shares a shader';const OLD=0x5b0007065040an,NEW=0x7b0008765040bn;if(x.vd!==OLD)throw f+' '+x.n+' is done already, or of another kind: '+x.vd.toString(16);
const vd=b.indexOf((()=>{const t=Buffer.alloc(8);t.writeBigUInt64LE(OLD);return t})(),x.o);if(vd<0||vd>=x.o+x.s)throw 'desc';head.writeBigUInt64LE(NEW,vd);head.writeUInt32LE(b.readUInt32LE(q+4)|0x20,q+4);
const p=N.B[N.B[x.skin].part],np=b.readUInt32LE(p.o),ds=b.readUInt32LE(p.o+4),vs=b.readUInt32LE(p.o+8);if(vs!==40||b.readBigUInt64LE(p.o+12)!==OLD)throw 'partition';const n=ds/vs,out=Buffer.alloc(20+n*44+(p.s-20-ds));b.copy(out,0,p.o,p.o+20);out.writeUInt32LE(n*44,4);out.writeUInt32LE(44,8);out.writeBigUInt64LE(NEW,12);
for(let i=0;i<n;i++){const a=p.o+20+i*40,o=20+i*44;b.copy(out,o,a,a+28);out.set([...tint(b.readFloatLE(a),b.readFloatLE(a+4),b.readFloatLE(a+8)),255],o+28);b.copy(out,o+32,a+28,a+40)}
b.copy(out,20+n*44,p.o+20+ds,p.o+p.s);let c=20+n*44;for(let i=0;i<np;i++){const nv=out.readUInt16LE(c),nt=out.readUInt16LE(c+2),nb=out.readUInt16LE(c+4),ns=out.readUInt16LE(c+6),nw=out.readUInt16LE(c+8);c+=10+2*nb;if(out[c++])c+=2*nv;if(out[c++])c+=4*nv*nw;c+=2*ns;if(out[c++])c+=6*nt;if(out[c++])c+=nv*nw;c+=2;if(out.readBigUInt64LE(c)!==OLD)throw 'part desc';out.writeBigUInt64LE(NEW,c);c+=8+6*nt}if(c!==out.length)throw 'length';
change.set(p.i,out);points+=n}
const sizes=Buffer.alloc(N.B.length*4);N.B.forEach((x,i)=>sizes.writeUInt32LE(x.s,i*4));const at=b.indexOf(sizes);if(at<0||at>N.B[0].o)throw 'sizes';const parts=[head.subarray(0,N.B[0].o)];for(const x of N.B){const c=change.get(x.i);if(c)parts[0].writeUInt32LE(c.length,at+x.i*4);parts.push(c||head.subarray(x.o,x.o+x.s))}const last=N.B[N.B.length-1];parts.push(head.subarray(last.o+last.s));fs.writeFileSync(path.join(dir,f),Buffer.concat(parts));console.log(f,points,'points,',change.size,'shapes')}
// BC1 and BC3, as Scale in src/Tone.h
const t=path.join(D,'textures/actors/draugr/LVX_DraugrBeast.dds'),b=fs.readFileSync(t);let four=b.toString('latin1',84,88),start=128,size=0;if(four==='DX10'){const k=b.readUInt32LE(128);start=148;size=k===71||k===72?8:k===77||k===78?16:0}else size=four==='DXT1'?8:four==='DXT5'?16:0;if(!size)throw 'picture of kind '+four;
const k=TAN.map(v=>v*.99),ch=c=>{const p=(v,m,s)=>Math.min(m,Math.round(v*s));return p(c>>11,31,k[0])<<11|p(c>>5&63,63,k[1])<<5|p(c&31,31,k[2])};
for(let a=start;a+size<=b.length;a+=size){const c=a+size-8,o=b.readUInt16LE(c),w=b.readUInt16LE(c+2),f4=o>w||size===16;let n1=ch(o),n2=ch(w);if(size===8){if(f4&&n1<n2){[n1,n2]=[n2,n1];for(let i=4;i<8;i++)b[c+i]^=0x55}else if(f4&&n1===n2)b.fill(0,c+4,c+8);else if(!f4&&n1>n2){[n1,n2]=[n2,n1];for(let i=4;i<8;i++)b[c+i]^=~(b[c+i]>>1)&0x55}}b.writeUInt16LE(n1,c);b.writeUInt16LE(n2,c+2)}
fs.writeFileSync(t,b);console.log('picture of the beasts',four,size===8?'BC1':'BC3');

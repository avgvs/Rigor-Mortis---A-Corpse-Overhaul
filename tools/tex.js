const fs=require('fs'),z=require('zlib');const N=512,out=process.argv[2],prev=process.argv[3];
let sd=7;const rnd=()=>{sd=(sd*1103515245+12345)&0x7fffffff;return sd/0x7fffffff};
const mod=(a,n)=>((a%n)+n)%n,mix=(a,b,t)=>a+(b-a)*t,cl=x=>Math.min(1,Math.max(0,x)),ss=(a,b,x)=>{x=cl((x-a)/(b-a));return x*x*(3-2*x)};
function noise(c){const g=Float32Array.from({length:c*c},rnd);return(x,y)=>{x*=c/N;y*=c/N;const i=Math.floor(x),j=Math.floor(y);let u=x-i,v=y-j;u=u*u*(3-2*u);v=v*v*(3-2*v);const G=(a,b)=>g[mod(b,c)*c+mod(a,c)];return mix(mix(G(i,j),G(i+1,j),u),mix(G(i,j+1),G(i+1,j+1),u),v)}}
function fbm(c,o){const L=[];for(let i=0;i<o;i++)L.push(noise(c<<i));return(x,y)=>{let s=0,a=.5,t=0;for(const f of L){s+=a*f(x,y);t+=a;a*=.55}return s/t}}
function cells(c){const p=[];for(let i=0;i<c*c;i++)p.push([rnd(),rnd()]);return(x,y)=>{x*=c/N;y*=c/N;const i=Math.floor(x),j=Math.floor(y);let a=9,b=9;for(let dj=-1;dj<2;dj++)for(let di=-1;di<2;di++){const q=p[mod(j+dj,c)*c+mod(i+di,c)];const d=Math.hypot(i+di+q[0]-x,j+dj+q[1]-y);if(d<a){b=a;a=d}else if(d<b)b=d}return[a,b-a]}}
const big=fbm(4,6),med=fbm(12,5),fine=fbm(64,3),grain=noise(256),warp=fbm(8,4),warp2=fbm(8,4),c1=cells(20),c2=cells(46);
function px(x,y){const wx=x+26*(warp(x,y)-.5),wy=y+26*(warp2(x,y)-.5);const [,e1]=c1(wx,wy),[,e2]=c2(wx,wy);const needles=Math.max(1-ss(0,.10,e1),.75*(1-ss(0,.13,e2)));const g=grain(x,y),f=fine(x,y),b=big(x,y),m=med(x,y);
// light: patches of crystals; solid: a crust with thinner spots
const patch=ss(.42,.66,.6*b+.4*m);const light=cl(patch*(.35+.5*needles+.55*ss(.45,.75,f*.6+g*.4))+.10*ss(.62,.8,g));
const solid=cl(.70+.22*ss(.35,.65,.5*b+.5*m)+.20*needles+.10*(f-.5));
const tone=cl(.80+.16*needles+.20*(f-.5)+.08*(g-.5)+.10*(b-.5));
// first: the hearts of the same patches, so that the frost seems to grow out of them
const heart=ss(.485,.66,.6*b+.4*m);const first=cl(heart*(.20+.60*needles+.55*ss(.48,.78,f*.6+g*.4))+.09*ss(.64,.82,g));return[light,solid,tone,first]}
const A=new Float32Array(N*N*4);for(let y=0;y<N;y++)for(let x=0;x<N;x++){const p=px(x,y);A.set(p,(y*N+x)*4)}
const img=k=>{const b=new Float32Array(N*N*4);for(let i=0;i<N*N;i++){const t=A[i*4+2];b.set([Math.min(1,t*.95),Math.min(1,t*.985),Math.min(1,t*1.03),A[i*4+k]],i*4)}return b};
function dds(im,f){const mips=[];let n=N,c=im;while(1){const b=Buffer.alloc(n*n*4);for(let i=0;i<n*n;i++){b[i*4]=c[i*4+2]*255;b[i*4+1]=c[i*4+1]*255;b[i*4+2]=c[i*4]*255;b[i*4+3]=c[i*4+3]*255}mips.push(b);if(n===1)break;const h=n>>1,d=new Float32Array(h*h*4);for(let y=0;y<h;y++)for(let x=0;x<h;x++)for(let k=0;k<4;k++)d[(y*h+x)*4+k]=(c[(2*y*n+2*x)*4+k]+c[(2*y*n+2*x+1)*4+k]+c[((2*y+1)*n+2*x)*4+k]+c[((2*y+1)*n+2*x+1)*4+k])/4;c=d;n=h}
const H=Buffer.alloc(128);H.write('DDS ',0);[124,0x2100f,N,N,N*4,0,mips.length].forEach((v,i)=>H.writeUInt32LE(v,4+i*4));H.writeUInt32LE(32,76);H.writeUInt32LE(0x41,80);H.writeUInt32LE(32,88);H.writeUInt32LE(0xff0000,92);H.writeUInt32LE(0xff00,96);H.writeUInt32LE(0xff,100);H.writeUInt32LE(0xff000000,104);H.writeUInt32LE(0x401008,108);fs.writeFileSync(f,Buffer.concat([H,...mips]))}
const L=img(0),S=img(1),F=img(3);dds(F,out+'/LVX_FrostFirst.dds');dds(L,out+'/LVX_FrostLight.dds');dds(S,out+'/LVX_FrostSolid.dds');
// preview: each over a skin tone, tiled
const W=N*2,raw=Buffer.alloc((W*3+1)*N);for(let y=0;y<N;y++)for(let x=0;x<W;x++){const im=x<N?F:L,i=((y*2%N)*N+(x%N)*2%N)*4,a=im[i+3]*.6,s=[.62,.46,.38];for(let k=0;k<3;k++)raw[y*(W*3+1)+1+x*3+k]=255*mix(s[k],im[i+k]*.65,a)}
const crcT=[...Array(256)].map((_,n)=>{for(let k=0;k<8;k++)n=n&1?0xedb88320^n>>>1:n>>>1;return n>>>0}),crc=b=>{let c=~0;for(const x of b)c=crcT[(c^x)&255]^c>>>8;return ~c>>>0},ch=(t,d)=>{const b=Buffer.alloc(12+d.length);b.writeUInt32BE(d.length,0);b.write(t,4);d.copy(b,8);b.writeUInt32BE(crc(b.subarray(4,8+d.length)),8+d.length);return b};
const ih=Buffer.alloc(13);ih.writeUInt32BE(W,0);ih.writeUInt32BE(N,4);ih[8]=8;ih[9]=2;fs.writeFileSync(prev,Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),ch('IHDR',ih),ch('IDAT',z.deflateSync(raw)),ch('IEND',Buffer.alloc(0))]));

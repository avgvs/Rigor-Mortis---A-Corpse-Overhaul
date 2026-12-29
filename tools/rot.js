const fs=require('fs'),z=require('zlib');const N=1024,out=process.argv[2],prev=process.argv[3];let sd=11;const rnd=()=>{sd=(sd*1103515245+12345)&0x7fffffff;return sd/0x7fffffff};
const mod=(a,n)=>((a%n)+n)%n,mix=(a,b,t)=>a+(b-a)*t,cl=x=>Math.min(1,Math.max(0,x)),ss=(a,b,x)=>{x=cl((x-a)/(b-a));return x*x*(3-2*x)},m3=(a,b,t)=>[mix(a[0],b[0],t),mix(a[1],b[1],t),mix(a[2],b[2],t)];
function noise(c){const g=Float32Array.from({length:c*c},rnd);return(x,y)=>{x*=c/N;y*=c/N;const i=Math.floor(x),j=Math.floor(y);let u=x-i,v=y-j;u=u*u*(3-2*u);v=v*v*(3-2*v);const G=(a,b)=>g[mod(b,c)*c+mod(a,c)];return mix(mix(G(i,j),G(i+1,j),u),mix(G(i,j+1),G(i+1,j+1),u),v)}}
function fbm(c,o){const L=[];for(let i=0;i<o;i++)L.push(noise(c<<i));return(x,y)=>{let s=0,a=.5,t=0;for(const f of L){s+=a*f(x,y);t+=a;a*=.55}return s/t}}
const wx=fbm(6,5),wy=fbm(6,5),hole=fbm(5,6),big=fbm(3,5),med=fbm(9,5),fine=fbm(64,4),v1=fbm(6,4),v2=fbm(10,4),fib=noise(128),fw=fbm(10,3),wet=fbm(40,3),chunk=fbm(4,2),rag=fbm(20,4);
// how deep the flesh is gone, 0 on whole skin
const depth=(x,y)=>{const a=x+70*(wx(x,y)-.5),b=y+70*(wy(x,y)-.5);return hole(a,b)*.62+chunk(a,b)*.38};
const H=new Float32Array(N*N);for(let y=0;y<N;y++)for(let x=0;x<N;x++)H[y*N+x]=depth(x,y);
const sorted=Float32Array.from(H).sort(),q=p=>sorted[Math.floor(p*(N*N-1))];const E=q(.78),MID=q(.85),DEEP=q(.94); // about a fifth of the skin is open
const at=(x,y)=>H[mod(y,N)*N+mod(x,N)];
// The game takes only the shape from a texture like this one. Colors come from a second one, a strip: each point says how far along
const strip=S=>{const o=new Float32Array(256*4);for(let i=0;i<256;i++){const x=i/255;let q=1;while(q<S.length-1&&S[q][0]<x)q++;const a=S[q-1],b=S[q];o.set([...m3(a[1],b[1],cl((x-a[0])/(b[0]-a[0]))),1],i*4)}return o};
// From dark to light without turning back: the game blends the numbers before it looks up the color, and whatever lay between would show as an outline
const RotC=strip([[0,[.03,.010,.009]],[.15,[.065,.019,.016]],[.30,[.115,.034,.026]],[.42,[.14,.058,.043]],[.54,[.15,.092,.078]],[.66,[.185,.145,.12]],[.80,[.25,.235,.165]],[1,[.37,.345,.255]]]);
const PaleC=strip([[0,[.27,.17,.25]],[.45,[.42,.35,.38]],[1,[.62,.61,.55]]]);
const P=new Float32Array(N*N*4),Pale=new Float32Array(N*N*4);
for(let y=0;y<N;y++)for(let x=0;x<N;x++){const h=at(x,y),f=fine(x,y),b=big(x,y),m=med(x,y),i=(y*N+x)*4;
const w=wet(x,y),e=h+.035*(rag(x,y)-.5)*(q(.9)-q(.5))/.12;
let g=.83+.30*(b-.5)+.10*(f-.5);g=mix(g,.60+.12*(f-.5),.75*ss(.47,.68,m));const v=Math.min(Math.abs(v1(x,y)-.5)*7,Math.abs(v2(x,y)-.5)*9);g-=.07*(1-ss(0,.35,v))*ss(.45,.6,b);let a=.64+.16*ss(.45,.65,m);
const near=ss(q(.62),q(.90),e);g=mix(g,.50+.10*(w-.5),near);a=mix(a,.93,near);const open=ss(q(.90),q(.95),e);g=mix(g,.30+.34*(w-.5)+.16*(f-.5),open);a=mix(a,1,open);g=mix(g,.12+.24*(w-.5),ss(q(.95),q(.985),e));
g=cl(g);P.set([g,g,g,cl(a)],i);const p=cl(.92-.75*ss(.55,.72,b)+.12*(f-.5));Pale.set([p,p,p,cl(.75+.25*(m-.5))],i)}
function dds(im,f,N=1024){const mips=[];let n=N,c=im;while(1){const b=Buffer.alloc(n*n*4);for(let i=0;i<n*n;i++){b[i*4]=c[i*4+2]*255;b[i*4+1]=c[i*4+1]*255;b[i*4+2]=c[i*4]*255;b[i*4+3]=c[i*4+3]*255}mips.push(b);if(n===1)break;const h=n>>1,d=new Float32Array(h*h*4);for(let y=0;y<h;y++)for(let x=0;x<h;x++)for(let k=0;k<4;k++)d[(y*h+x)*4+k]=(c[(2*y*n+2*x)*4+k]+c[(2*y*n+2*x+1)*4+k]+c[((2*y+1)*n+2*x)*4+k]+c[((2*y+1)*n+2*x+1)*4+k])/4;c=d;n=h}
const D=Buffer.alloc(128);D.write('DDS ',0);[124,0x2100f,N,N,N*4,0,mips.length].forEach((v,i)=>D.writeUInt32LE(v,4+i*4));[[32,76],[0x41,80],[32,88],[0xff0000,92],[0xff00,96],[0xff,100],[0xff000000,104],[0x401008,108]].forEach(([v,o])=>D.writeUInt32LE(v,o));fs.writeFileSync(f,Buffer.concat([D,...mips]))}
dds(P,out+'/LVX_Rot.dds');dds(Pale,out+'/LVX_Pale.dds');
const tall=o=>{const r=new Float32Array(256*256*4);for(let y=0;y<256;y++)r.set(o,y*1024);return r};dds(tall(RotC),out+'/LVX_RotColors.dds',256);dds(tall(PaleC),out+'/LVX_PaleColors.dds',256);
// Dried skin, for those who are no draugr: leather over the same wounds, which have shrunk and gone dark. After the others, so that they stay the same
const DryC=strip([[0,[.045,.03,.025]],[.2,[.09,.06,.045]],[.4,[.17,.12,.085]],[.62,[.28,.21,.15]],[.85,[.39,.32,.24]],[.92,[.44,.37,.28]],[1,[.58,.51,.39]]]);
const r1=fbm(14,4),r2=fbm(26,3),w3=fbm(8,4),Dry=new Float32Array(N*N*4);
for(let y=0;y<N;y++)for(let x=0;x<N;x++){const h=at(x,y),f=fine(x,y),b=big(x,y),i=(y*N+x)*4,X=x+60*(w3(x,y)-.5),Y=y+60*(w3(y,x)-.5);
const fold=1-ss(.0,.13,Math.min(Math.abs(r1(X,Y)-.5)*1.6,Math.abs(r2(Y,X)-.5)*2.2));let g=.66+.30*(b-.5)+.10*(f-.5);g=mix(g,.30,.5*fold);let a=.74+.10*(b-.5)+.18*fold;
const rim=ss(E-.05,E,h);g=mix(g,.30,.8*rim);a=mix(a,.96,rim);if(h>E)g=mix(g,.10+.08*(f-.5),ss(E,MID,h));g=cl(g);Dry.set([g,g,g,cl(a)],i)}
dds(Dry,out+'/LVX_Dry.dds');dds(tall(DryC),out+'/LVX_DryColors.dds',256);
// Bloated skin: a green belly, spreading, and dark veins that show through. The same place on every body, so this one fits the body's own texture
const BloatC=strip([[0,[.045,.05,.04]],[.35,[.105,.12,.075]],[.60,[.19,.215,.125]],[.80,[.30,.30,.20]],[1,[.46,.425,.33]]]);
const BM=JSON.parse(fs.readFileSync(__dirname+'/belly.json')),bm=(x,y)=>+BM[Math.min(63,Math.max(0,y))][Math.min(63,Math.max(0,x))]/9,belly=(x,y)=>{let s=0,n=0;const X=x/16-.5,Y=y/16-.5;for(let j=-2;j<=2;j++)for(let i=-2;i<=2;i++){const k=Math.exp(-(i*i+j*j)/3),a=X+i,b=Y+j,i0=Math.floor(a),j0=Math.floor(b),u=a-i0,v=b-j0;s+=k*mix(mix(bm(i0,j0),bm(i0+1,j0),u),mix(bm(i0,j0+1),bm(i0+1,j0+1),u),v);n+=k}return s/n};
const g1=fbm(4,5),g2=fbm(7,4),t1=fbm(5,5),t2=fbm(9,4),t3=fbm(13,3),br=fbm(6,3),wa=fbm(12,4),wb=fbm(12,4),Bloat=new Float32Array(N*N*4);
for(let y=0;y<N;y++)for(let x=0;x<N;x++){const f=fine(x,y),i=(y*N+x)*4,X=x+46*(wa(x,y)-.5),Y=y+46*(wb(x,y)-.5),on=ss(.44,.60,br(x,y));
const green=cl(1.05*belly(x,y)*(.7+.6*g2(x,y))+.55*ss(.50,.72,g1(x,y)));
// Thick ones and thin ones, broken up, or they would close into loops
const vein=Math.max((1-ss(.0,.020,Math.abs(t1(X,Y)-.5)))*on,.8*(1-ss(.0,.022,Math.abs(t2(Y,X)-.5)))*ss(.48,.60,br(y,x)),.55*(1-ss(0,.03,Math.abs(t3(X,Y)-.5)))*on*ss(.5,.62,g2(y,x)));
let g=.90+.22*(g2(x,y)-.5)+.08*(f-.5);g=mix(g,.50+.20*(g1(y,x)-.5),.85*green);g=mix(g,.24,.42*vein);Bloat.set([cl(g),cl(g),cl(g),cl(.55+.30*green+.12*vein)],i)}
dds(Bloat,out+'/LVX_Bloat.dds');dds(tall(BloatC),out+'/LVX_BloatColors.dds',256);
const W=N*2,R=1024,raw=Buffer.alloc((W*3+1)*R);for(let y=0;y<R;y++)for(let x=0;x<W;x++){const L=x<N,im=L?P:Bloat,i=(y*N+x%N)*4,a=im[i+3],s=L?[.62,.46,.38]:[.62,.46,.38],c=Math.round(im[i]*255)*4;for(let k=0;k<3;k++)raw[y*(W*3+1)+1+x*3+k]=255*mix(s[k],(L?RotC:BloatC)[c+k],a)}
const T=[...Array(256)].map((_,n)=>{for(let k=0;k<8;k++)n=n&1?0xedb88320^n>>>1:n>>>1;return n>>>0}),crc=b=>{let c=~0;for(const x of b)c=T[(c^x)&255]^c>>>8;return ~c>>>0},ch=(t,d)=>{const b=Buffer.alloc(12+d.length);b.writeUInt32BE(d.length,0);b.write(t,4);d.copy(b,8);b.writeUInt32BE(crc(b.subarray(4,8+d.length)),8+d.length);return b};
const ih=Buffer.alloc(13);ih.writeUInt32BE(W,0);ih.writeUInt32BE(R,4);ih[8]=8;ih[9]=2;fs.writeFileSync(prev,Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),ch('IHDR',ih),ch('IDAT',z.deflateSync(raw)),ch('IEND',Buffer.alloc(0))]));
// How deep each spot is in the order of all spots, 0 to 255, for the plugin to sink the wounds: 256 x 256
if(process.argv[4]){const M=256,K=N/M,o=[];for(let y=0;y<M;y++)for(let x=0;x<M;x++){let s=0;for(let j=0;j<K;j++)for(let i=0;i<K;i++)s+=H[(y*K+j)*N+x*K+i];s/=K*K;let lo=0,hi=N*N;while(lo<hi){const m=lo+hi>>1;sorted[m]<s?lo=m+1:hi=m}o.push(Math.round(lo/(N*N)*255))}
fs.writeFileSync(process.argv[4],'// Made by tools/rot.js. Fits LVX_Rot.dds\nconstexpr int kWoundSide = '+M+';\nconstexpr unsigned char kWounds[kWoundSide * kWoundSide] = {\n'+Array.from({length:M},(_,y)=>o.slice(y*M,y*M+M).join(',')).join(',\n')+'\n};\n')}

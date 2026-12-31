// The skin of the maggots: pale, with rings and a dark head. u runs around it, v from the tail to the head: node maggots.js out-folder
const fs=require('fs'),N=64,out=process.argv[2];const cl=x=>Math.min(1,Math.max(0,x)),mix=(a,b,t)=>a+(b-a)*t;
let sd=11;const G=Float32Array.from({length:256},()=>(sd=(sd*1103515245+12345)&0x7fffffff)/0x7fffffff),noise=(x,y)=>{const i=Math.floor(x),j=Math.floor(y),f=t=>t*t*(3-2*t),g=(a,b)=>G[((b%16+16)%16)*16+(a%8+8)%8],u=f(x-i),v=f(y-j);return mix(mix(g(i,j),g(i+1,j),u),mix(g(i,j+1),g(i+1,j+1),u),v)};
const ring=v=>Math.pow(0.5+0.5*Math.cos(v*11*2*Math.PI),5),height=v=>-ring(v);
const color=new Float32Array(N*N*4),normal=new Float32Array(N*N*4);
for(let y=0;y<N;y++)for(let x=0;x<N;x++){const u=x/N,v=(y+.5)/N,r=ring(v),n=noise(u*8,v*8),gut=cl(1-Math.abs(v-.42)/.3)*cl(.4+n),head=cl((v-.93)/.05),tail=cl((.06-v)/.04);
let c=[.93,.87,.72];c=c.map((k,i)=>k*(1-.20*r)*mix(1,[.90,.80,.66][i],gut*.55));c=c.map((k,i)=>mix(k,[.22,.12,.06][i],head*.85+tail*.4*(1-head)));color.set([...c,1],(y*N+x)*4);
const s=(height(v+.5/N)-height(v-.5/N))*.9,l=Math.hypot(s,1);normal.set([.5,.5-s/l*.5,.5+.5/l,.75-.35*r],(y*N+x)*4)}
function dds(im,f){const mips=[];let n=N,c=im;for(;;){const b=Buffer.alloc(n*n*4);for(let i=0;i<n*n;i++){b[i*4]=Math.round(cl(c[i*4+2])*255);b[i*4+1]=Math.round(cl(c[i*4+1])*255);b[i*4+2]=Math.round(cl(c[i*4])*255);b[i*4+3]=Math.round(cl(c[i*4+3])*255)}mips.push(b);if(n===1)break;const h=n>>1,d=new Float32Array(h*h*4);for(let y=0;y<h;y++)for(let x=0;x<h;x++)for(let k=0;k<4;k++)d[(y*h+x)*4+k]=(c[(2*y*n+2*x)*4+k]+c[(2*y*n+2*x+1)*4+k]+c[((2*y+1)*n+2*x)*4+k]+c[((2*y+1)*n+2*x+1)*4+k])/4;c=d;n=h}
const H=Buffer.alloc(128);H.write('DDS ',0);[124,0x2100f,N,N,N*4,0,mips.length].forEach((v,i)=>H.writeUInt32LE(v,4+i*4));H.writeUInt32LE(32,76);H.writeUInt32LE(0x41,80);H.writeUInt32LE(32,88);H.writeUInt32LE(0xff0000,92);H.writeUInt32LE(0xff00,96);H.writeUInt32LE(0xff,100);H.writeUInt32LE(0xff000000,104);H.writeUInt32LE(0x401008,108);fs.writeFileSync(f,Buffer.concat([H,...mips]))}
dds(color,out+'/LVX_Maggot.dds');dds(normal,out+'/LVX_Maggot_n.dds');

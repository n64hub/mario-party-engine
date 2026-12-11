// node sheet.mjs <frames.bin> <out.png> <cols> <scale> [x,y,w,h] <frame>...   |   list: node sheet.mjs <frames.bin> list
import zlib from 'node:zlib'; import fs from 'node:fs'; import { openDump } from '/ops/dump_frames.mjs';
const [file,out,cols,scale,...rest]=process.argv.slice(2); const d=openDump(file);
if(out==='list'){ for(const f of d.frames()) console.log(f.n,f.index,f.count,f.presentId,f.timeMs,f.w,f.h); process.exit(0); }
let crop=null; if(rest[0].includes(',')) crop=rest.shift().split(',').map(Number);
const want=new Set(); for(const r of rest){ const [a,b,s]=r.split(/[-:]/).map(Number); if(b===undefined) want.add(a); else for(let i=a;i<=b;i+=(s||1)) want.add(i); }
const C=+cols, Z=+scale, tiles=[]; let tw,th;
for(const f of d.frames()){ if(!want.has(f.n)) continue; const p=d.rgb(f); const [x0,y0,w,h]=crop??[0,0,f.w,f.h]; tw=Math.floor(w*Z); th=Math.floor(h*Z);
 const t=Buffer.alloc(tw*th*3); const k=Math.max(1,Math.round(1/Z));
 for(let y=0;y<th;y++)for(let x=0;x<tw;x++){ if(Z>=1){const o=((y0+Math.floor(y/Z))*f.w+x0+Math.floor(x/Z))*3; t[(y*tw+x)*3]=p[o];t[(y*tw+x)*3+1]=p[o+1];t[(y*tw+x)*3+2]=p[o+2];}
  else {let r=0,g=0,b=0;const sx=x0+Math.floor(x/Z),sy=y0+Math.floor(y/Z);for(let j=0;j<k;j++)for(let i=0;i<k;i++){const o=(Math.min(f.h-1,sy+j)*f.w+Math.min(f.w-1,sx+i))*3;r+=p[o];g+=p[o+1];b+=p[o+2];}const o=(y*tw+x)*3;t[o]=r/k/k;t[o+1]=g/k/k;t[o+2]=b/k/k;}}
 tiles.push(t); console.log('tile',tiles.length-1,'frame',f.n,'idx',f.index+'/'+f.count,'present',f.presentId,'t',f.timeMs); }
const R=Math.ceil(tiles.length/C),W=C*(tw+4),H=R*(th+4),raw=Buffer.alloc((W*3+1)*H,255); for(let y=0;y<H;y++)raw[y*(W*3+1)]=0;
tiles.forEach((t,i)=>{const X=(i%C)*(tw+4),Y=Math.floor(i/C)*(th+4);for(let y=0;y<th;y++)t.copy(raw,(Y+y)*(W*3+1)+1+X*3,y*tw*3,(y+1)*tw*3);});
const crcT=new Int32Array(256).map((_,n)=>{for(let k=0;k<8;k++)n=n&1?0xEDB88320^(n>>>1):n>>>1;return n;}); const crc=b=>{let c=-1;for(const x of b)c=crcT[(c^x)&255]^(c>>>8);return(c^-1)>>>0;};
const chunk=(t,b)=>{const l=Buffer.alloc(4);l.writeUInt32BE(b.length);const tb=Buffer.concat([Buffer.from(t),b]);const c=Buffer.alloc(4);c.writeUInt32BE(crc(tb));return Buffer.concat([l,tb,c]);};
const ih=Buffer.alloc(13);ih.writeUInt32BE(W,0);ih.writeUInt32BE(H,4);ih[8]=8;ih[9]=2;
fs.writeFileSync(out,Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),chunk('IHDR',ih),chunk('IDAT',zlib.deflateSync(raw)),chunk('IEND',Buffer.alloc(0))]));

import { primariesFromIcc } from './png.js';

const utf8 = new TextDecoder('utf-8', {fatal:true, ignoreBOM:true});
const MiB = 1 << 20;
const blends = ['source-over','multiply','screen','overlay'];

function check(ok, message) {
  if (!ok) throw new Error(message);
}

export function half(word) {
  const exponent = (word >> 10) & 31, fraction = word & 1023;
  const sign = word & 32768 ? -1 : 1;
  if (exponent === 31) return fraction ? NaN : sign * Infinity;
  return sign * (exponent ? (1 + fraction / 1024) * 2 ** (exponent - 15) : fraction * 2 ** -24);
}

export async function openV2(file, header, reads) {
  const stats = {bytes:header.byteLength, tiles:0};
  async function read(offset, length) {
    check(Number.isSafeInteger(offset) && offset >= 0 && length >= 0 &&
      offset <= file.size && length <= file.size-offset, 'ZXIL data lies outside the file.');
    const data = new Uint8Array(await file.slice(offset,offset+length).arrayBuffer());
    check(data.length === length, 'Truncated ZXIL range.');
    stats.bytes += length;
    return data;
  }
  check(header.length >= 64,'Incomplete ZXIL v2 header.');
  const h = new DataView(header.buffer, header.byteOffset, header.byteLength);
  const u = at => h.getUint32(at,true), q = at => h.getBigUint64(at,true);
  const width=u(16), height=u(20), count=u(24), hasPreview=u(28), tile=u(32), names=u(36), iccLength=u(40);
  const flags=u(12), baseLayer=u(44);
  const v22=u(4)===0x20002 && (flags===1 || flags===3) && baseLayer<count;
  check(u(8)===64 && (v22 || (u(4)===2 && !flags && !baseLayer)), 'Unsupported ZXIL v2 revision or features.');
  check(width && height && count && count <= 65535 && hasPreview <= 1 && [256,512,1024].includes(tile),
    'Invalid ZXIL canvas, layer count or tile size.');
  check(q(56) === BigInt(file.size), 'ZXIL declared length differs from the file.');
  const table = 64 * (count + hasPreview), directoryAt = 64 + table + names + iccLength;
  const tiles = Number(q(48));
  const payloadAt = directoryAt + 16 * tiles;
  check(directoryAt <= 32*MiB && 16*tiles <= 32*MiB && payloadAt <= file.size, 'ZXIL directory exceeds the Studio limit.');
  const directoryBytes=await read(64,payloadAt-64);
  const v = new DataView(directoryBytes.buffer);
  const icc = directoryBytes.slice(table+names,table+names+iccLength);
  const namesSize=v22 ? reads.namesSize(directoryBytes.subarray(0,table+names),count,hasPreview,flags) : names;
  if (flags&2) check(hasPreview,'Editing tree requires a full composite.');
  const rows=[];
  let base=0;
  for (let i=0; i<count+hasPreview; i++) {
    const at=64*i;
    const x=v.getInt32(at,true), y=v.getInt32(at+4,true);
    const [w,h,channels,type,opacity,blend,visible,levels,nameAt,nameLength] =
      Array.from({length:10},(_,j) => v.getUint32(at+8+4*j,true));
    check(w && h && (channels === 3 || channels === 4) && type >= 1 && type <= 3 &&
      opacity <= 65535 && blend <= 3 && visible <= 1 &&
      nameAt <= namesSize && nameLength <= Math.min(namesSize-nameAt,65535) &&
      v.getBigUint64(at+48,true) === BigInt(base) && !v.getBigUint64(at+56,true), 'Invalid ZXIL layer record.');
    if (i === count) check(x === 0 && y === 0 && w <= width && h <= height &&
      opacity === 65535 && blend === 0 && visible === 1, 'Invalid ZXIL preview record.');
    if (i===count && (flags&2)) check(w===width && h===height,'Editing tree requires a full composite.');
    const name=utf8.decode(directoryBytes.subarray(table+nameAt,table+nameAt+nameLength));
    check(!name.includes('\0'),'Invalid ZXIL layer name.');
    const mip=[];
    for (let mw=w,mh=h;;mw=Math.ceil(mw/2),mh=Math.ceil(mh/2)) {
      const nx=Math.ceil(mw/tile), ny=Math.ceil(mh/tile);
      mip.push({w:mw,h:mh,nx,base});
      base += nx*ny;
      check(base<=tiles,'ZXIL tile count differs from the directory.');
      if (Math.max(mw,mh)<=512) break;
    }
    check(levels===mip.length,'Invalid ZXIL mip count.');
    rows.push({x,y,w,h,channels,type,opacity,blend,visible,name,mip});
  }
  check(base===tiles,'ZXIL tile count differs from the directory.');
  function entry(i) {
    const at=directoryAt-64+16*i;
    return {offset:v.getBigUint64(at,true),length:v.getUint32(at+8,true),mode:v.getUint32(at+12,true)};
  }
  const predicted=mode => mode>=32 && mode<=36;
  const dependent=mode => mode>=40 && mode<=45;
  let next=payloadAt;
  for (let i=0;i<tiles;i++) {
    const {offset,length,mode}=entry(i);
    check(length && offset===BigInt(next) && length<=file.size-next &&
      ([0,1,2,8,9,10,11,16,20,21].includes(mode) || v22 && (predicted(mode) || dependent(mode))),
      'Invalid ZXIL tile extent or mode.');
    next+=length;
  }
  check(next===file.size,'ZXIL tile payload does not end at EOF.');

  const primaries=primariesFromIcc(icc);
  async function payload(e,page,tw,th) {
    const raw=tw*th*page.channels*(page.type===1?1:2);
    if (predicted(e.mode) || dependent(e.mode)) {
      check(page.type<=2 && (e.mode===45 ? e.length===4 :
        dependent(e.mode) ? e.length>4 && e.length<=raw+4 : e.length<=raw),'Invalid integer tile extent.');
    } else {
      check(e.length<=raw+65536,'ZXIL tile exceeds its decode budget.');
    }
    return read(Number(e.offset),e.length);
  }
  async function crop(index, level, roi, decodeTile) {
    const page=rows[index];
    const info=page?.mip[level];
    check(info,'ZXIL layer or mip does not exist.');
    const {x,y,w,h}=roi ?? {x:0,y:0,w:info.w,h:info.h};
    check([x,y,w,h].every(Number.isSafeInteger) && x>=0 && y>=0 && w>0 && h>0 &&
      x+w<=info.w && y+h<=info.h && w*h<=4194304,'Layer region outside the image or preview budget.');
    const unit=page.type===1?1:2, bpp=unit*page.channels;
    const pixels=new Uint8Array(w*h*bpp);
    for (let ty=Math.floor(y/tile); ty*tile<y+h; ty++) {
      for (let tx=Math.floor(x/tile); tx*tile<x+w; tx++) {
        const ox=tx*tile, oy=ty*tile, tw=Math.min(tile,info.w-ox), th=Math.min(tile,info.h-oy);
        const e=entry(info.base+ty*info.nx+tx);
        const packed=await payload(e,page,tw,th);
        let reference, refChannels=0;
        if (dependent(e.mode)) {
          check(index===count && level===0 && page.w===width && page.h===height,'Invalid reference tile location.');
          const base=rows[baseLayer];
          const ref=reads.referenceIndex(base,page,tile,ox,oy,tw,th);
          check(ref>=0 && ref<info.base && ref===new DataView(packed.buffer,packed.byteOffset).getUint32(0,true),
            'Wrong reference tile index.');
          const source=entry(ref);
          check(!dependent(source.mode),'Reference tile has a dependency.');
          reference=decodeTile(await payload(source,base,tw,th),source.mode,tw,th,base);
          refChannels=base.channels;
          stats.tiles++;
        }
        const data=decodeTile(packed,e.mode,tw,th,page,reference,refChannels);
        stats.tiles++;
        const left=Math.max(x,ox), right=Math.min(x+w,ox+tw);
        for (let row=Math.max(y,oy); row<Math.min(y+h,oy+th); row++) {
          const src=((row-oy)*tw+left-ox)*bpp;
          pixels.set(data.subarray(src,src+(right-left)*bpp),((row-y)*w+left-x)*bpp);
        }
      }
    }
    return {width:w,height:h,channels:page.channels,depth:8*unit,pixels,icc,primaries,format:4,
      half:page.type===3,alpha:page.channels===4?2:0};
  }

  return {doc:{width,height,depth:Math.max(...rows.map(r=>r.type===1?8:16)),tile,v2:true,hasPreview:Boolean(hasPreview),editTree:Boolean(flags&2),
    rows:rows.slice(0,count).map(({mip,...row})=>({...row,levels:mip.length})),iccBytes:icc.length,primaries},
    pages:rows, stats, crop};
}

function asCanvas(image) {
  const {width,height,pixels,depth,channels}=image;
  const colorSpace=image.primaries?'display-p3':'srgb';
  const canvas=new OffscreenCanvas(width,height);
  const rgba=new Uint8ClampedArray(width*height*4);
  function sample(i) {
    if (depth===8) return pixels[i];
    const v=pixels[2*i]+256*pixels[2*i+1];
    if (!image.half) return v/257;
    const value=half(v);
    return Number.isNaN(value)?0:255*Math.min(1,Math.max(0,value));
  }
  for (let i=0,j=0; i<rgba.length; i+=4,j+=channels) {
    rgba[i]=sample(j); rgba[i+1]=sample(j+1); rgba[i+2]=sample(j+2);
    rgba[i+3]=channels===4?sample(j+3):255;
  }
  canvas.getContext('2d',{colorSpace}).putImageData(new ImageData(rgba,width,height,{colorSpace}),0,0);
  return canvas;
}

export async function renderV2(layers, options, decodeTile) {
  const start=performance.now();
  const before={...layers.stats};
  const {doc,pages,crop,stats}=layers;
  const {preview,solo=-1,visible,viewport}=options;
  const longEdge=Math.max(doc.width,doc.height);
  const fit=Math.max(0,Math.ceil(Math.log2(longEdge/(longEdge>4096?512:1024))));
  const {x,y,w,h,level}=viewport ?? {x:0,y:0,w:doc.width,h:doc.height,level:fit};
  check([x,y,w,h,level].every(Number.isSafeInteger) && x>=0 && y>=0 && w>0 && h>0 &&
    x+w<=doc.width && y+h<=doc.height && level>=0 && level<=32,'Invalid ZXIL viewport.');
  const zoom=2**level, width=Math.ceil(w/zoom), height=Math.ceil(h/zoom);
  check(width*height<=4194304 && width<=4096 && height<=4096,'ZXIL viewport exceeds the display budget.');
  const colorSpace=doc.primaries?'display-p3':'srgb';
  const canvas=new OffscreenCanvas(width,height);
  const ctx=canvas.getContext('2d',{colorSpace,willReadFrequently:true});
  const usePreview=preview && doc.hasPreview;
  check(!doc.editTree || usePreview || solo>=0,'Use File preview or Solo to view this Photoshop layer tree.');

  for (let i=0; i<pages.length; i++) {
    const isPreview=i===doc.rows.length;
    const page=pages[i];
    if (usePreview ? !isPreview : isPreview || (solo>=0 ? i!==solo : !(visible?.[i] ?? page.visible))) continue;
    const mip=Math.min(level,page.mip.length-1), step=2**mip, image=page.mip[mip];
    const px=isPreview ? doc.width/page.w*step : step;
    const py=isPreview ? doc.height/page.h*step : step;
    const left=Math.max(0,Math.floor((x-page.x)/px)), top=Math.max(0,Math.floor((y-page.y)/py));
    const right=Math.min(image.w,Math.ceil((x+w-page.x)/px)), bottom=Math.min(image.h,Math.ceil((y+h-page.y)/py));
    if (right<=left || bottom<=top) continue;
    const picture=await crop(i,mip,{x:left,y:top,w:right-left,h:bottom-top},decodeTile);
    ctx.globalAlpha=solo>=0?1:page.opacity/65535;
    ctx.globalCompositeOperation=solo>=0?'source-over':blends[page.blend];
    ctx.drawImage(asCanvas(picture),(page.x+left*px-x)/zoom,(page.y+top*py-y)/zoom,
      (right-left)*px/zoom,(bottom-top)*py/zoom);
  }
  const pixels=new Uint8Array(ctx.getImageData(0,0,width,height,{colorSpace}).data.buffer);
  return {width,height,pixels,channels:4,depth:8,format:4,alpha:2,primaries:doc.primaries,
    icc:new Uint8Array(),ms:performance.now()-start,viewport:{x,y,w,h,level},
    rangeBytes:stats.bytes-before.bytes,tilesRead:stats.tiles-before.tiles};
}

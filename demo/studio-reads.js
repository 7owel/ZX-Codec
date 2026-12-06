import { hdrInfo, displayHdr } from './hdr.js';

const hdrPixelBudget = 4194304;
const hdrDefaultEdge = 4096;
const hdrBandBytes = 8*1024*1024;
const hdrStripeRows = 32;
const hdrCacheBytes = 64*1024*1024;
const sampleCenters = (source, target) => Int32Array.from({length:target},
  (_,index) => Math.floor((index+.5)*source/target));

// Preserve the exact half and float bit patterns while selecting pixel centers.
function copyHdrBand(source, target, units, width, x, y, first, last, rows) {
  const sourcePlane = width*rows;
  const targetPlane = x.length*y.length;
  let srcBase=0, dstBase=0;
  for (const unit of units) {
    const get = unit===2 ? source.getUint16.bind(source) : source.getUint32.bind(source);
    const set = unit===2 ? target.setUint16.bind(target) : target.setUint32.bind(target);
    for (let row=first; row<last; row++) {
      const src = srcBase+(y[row]-y[first])*width*unit;
      let dst = dstBase+row*x.length*unit;
      for (const col of x) {
        set(dst,get(src+col*unit,true),true);
        dst += unit;
      }
    }
    srcBase += sourcePlane*unit;
    dstBase += targetPlane*unit;
  }
}

export function studioReads({withMemory,alloc,words,take,engine,heap}) {
  const out = (n, memory) => alloc(new Uint8Array(n*4),memory);
  const packedResult = (ptr, memory) => {
    const [data,length] = words(ptr,2);
    return take(data,length,memory);
  };
  return {
    namesSize(metadata,pages,preview,flags) {
      return withMemory(memory => engine().zx_v22_names_size(alloc(metadata,memory),metadata.length,pages,preview,flags));
    },
    referenceIndex(base,page,tile,x,y,w,h) {
      return engine().zx_reference_index(base.x,base.y,base.w,base.h,base.channels,base.type,
        base.mip[0].base,page.w,page.h,page.channels,page.type,tile,x,y,w,h);
    },
    tile(bytes,mode,w,h,page,reference,refChannels=0) {
      return withMemory(memory => {
        const p=alloc(bytes,memory);
        const size=w*h*page.channels*(page.type===1?1:2);
        const dest=engine().zx_alloc(size);
        memory.push(dest);
        if (mode>=32) {
          const ref=reference ? alloc(reference,memory) : 0;
          engine().zx_tile_v22(p,bytes.length,mode,w,h,page.channels,page.type,
            ref,reference?.byteLength ?? 0,refChannels,dest);
        } else {
          engine().zx_tile(p,bytes.length,mode,w,h,page.channels,page.type,dest);
        }
        return heap().slice(dest,dest+size);
      });
    },
    info(bytes) {
      return withMemory(memory => {
        const p=alloc(bytes,memory), result=out(2,memory);
        engine().zx_hdr_info(p,bytes.length,result);
        return hdrInfo(packedResult(result,memory));
      });
    },
    hdr(bytes, roi, channels) {
      const {x,y,w,h}=roi;
      if (![x,y,w,h].every(Number.isInteger) || !Array.isArray(channels) ||
          !channels.length || channels.length>4 || new Set(channels).size!==channels.length)
        throw new Error('Choose a valid HDR region and one to four unique channels.');
      return withMemory(memory => {
        const p=alloc(bytes,memory), result=out(2,memory);
        const selection=alloc(new Uint8Array(Uint32Array.from(channels).buffer),memory);
        engine().zx_hdr_read(p,bytes.length,x,y,w,h,selection,channels.length,result);
        return packedResult(result,memory);
      });
    },
    hdrDownsample(bytes, roi, indices, units, target) {
      const x = sampleCenters(roi.w,target.w), y = sampleCenters(roi.h,target.h);
      const sampleBytes = units.reduce((sum,unit) => sum+unit,0);
      const pixels = new Uint8Array(target.w*target.h*sampleBytes);
      const output = new DataView(pixels.buffer);
      const rowsPerBatch = Math.floor(hdrBandBytes/(roi.w*sampleBytes));
      const chunkRows = rowsPerBatch >= hdrStripeRows
        ? Math.floor(rowsPerBatch/hdrStripeRows)*hdrStripeRows : Math.max(1,rowsPerBatch);
      return withMemory(memory => {
        const p=alloc(bytes,memory), result=out(2,memory);
        const channelPtr=alloc(new Uint8Array(Uint32Array.from(indices).buffer),memory);
        for (let first=0; first<y.length;) {
          const sourceY=roi.y+y[first];
          const boundary=(Math.floor(sourceY/chunkRows)+1)*chunkRows;
          let last=first+1;
          while (last<y.length && roi.y+y[last]<boundary) last++;
          const rows=y[last-1]-y[first]+1;
          engine().zx_hdr_read(p,bytes.length,roi.x,sourceY,roi.w,rows,channelPtr,indices.length,result);
          const [data,length]=words(result,2);
          try {
            const packed=new DataView(heap().buffer,data,length);
            copyHdrBand(packed,output,units,roi.w,x,y,first,last,rows);
          } finally {
            engine().zx_free(data);
          }
          first=last;
        }
        return pixels;
      });
    },
    raw(bytes) {
      return withMemory(memory => {
        const p=alloc(bytes,memory), result=out(9,memory);
        const start=performance.now();
        engine().zx_raw_preview(p,bytes.length,result);
        const [sensorWidth,sensorHeight,version,orientation,preview,width,height,ptr,length]=words(result,9);
        const ms=performance.now()-start;
        const raw={sensorWidth,sensorHeight,version,orientation,preview:Boolean(preview),ms};
        const after=preview ? {width,height,pixels:take(ptr,length,memory),icc:new Uint8Array(),
          format:7,depth:8,channels:3,primaries:0,alpha:0,ms} : null;
        return {raw,after};
      });
    }
  };
}

export function hdrPreview(active, reads, selection, ev=0, region, gamma='srgb', alphaMode='auto') {
  const start=performance.now(), {hdr,wire}=active;
  const picked=Number.isInteger(selection) ? hdr.aovs[selection] : hdr.aovs.find(a=>a.name===selection);
  const aov=picked ?? hdr.aovs[0];
  const roi=region ? {...region} : {x:0,y:0,w:hdr.width,h:hdr.height};
  const {x,y,w,h}=roi;
  if (![x,y,w,h].every(Number.isInteger) || x<0 || y<0 || w<1 || h<1 ||
      x+w>hdr.width || y+h>hdr.height) throw new Error('HDR preview region is outside the image.');
  const edgeLimit=region ? 1 : hdrDefaultEdge/Math.max(w,h);
  const scale=Math.min(1,edgeLimit,Math.sqrt(hdrPixelBudget/(w*h)));
  const target={w:Math.max(1,Math.floor(w*scale)),h:Math.max(1,Math.floor(h*scale))};
  const key=JSON.stringify([aov.indices,roi,target]);
  const cache=active.hdrCache ??= {planes:new Map(), bytes:0};
  let packed=cache.planes.get(key);
  if (packed) {
    cache.planes.delete(key);
  } else {
    const units=aov.indices.map(index => hdr.channels[index].type===1 ? 2 : 4);
    const bytes=target.w*target.h*units.reduce((sum,unit) => sum+unit,0);
    while (cache.bytes+bytes>hdrCacheBytes) {
      const [oldest,planes]=cache.planes.entries().next().value;
      cache.planes.delete(oldest);
      cache.bytes-=planes.byteLength;
    }
    packed=scale===1 ? reads.hdr(wire,roi,aov.indices)
      : reads.hdrDownsample(wire,roi,aov.indices,units,target);
    cache.bytes+=packed.byteLength;
  }
  cache.planes.set(key,packed);
  const after=displayHdr(packed,hdr.channels,target,aov,ev,gamma,alphaMode,hdr.alphaHint ?? null);
  const fullFrame=x===0 && y===0 && w===hdr.width && h===hdr.height;
  const previewScale=Math.min(target.w/w,target.h/h);
  return {...after,roi,fullFrame,previewScale,aov:aov.name,kind:aov.kind,hasAlpha:aov.indices.length>=4,ms:performance.now()-start};
}

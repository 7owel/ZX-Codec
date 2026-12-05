import { hdrInfo, displayHdr } from './hdr.js';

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

export function hdrPreview(active, reads, selection, ev=0, region) {
  const start=performance.now(), {hdr,wire}=active;
  const picked=Number.isInteger(selection) ? hdr.aovs[selection] : hdr.aovs.find(a=>a.name===selection);
  const aov=picked ?? hdr.aovs[0];
  const roi=region ?? {x:0,y:0,w:Math.min(hdr.width,4096),h:Math.min(hdr.height,4096)};
  if (roi.w*roi.h>4194304) roi.h=Math.floor(4194304/roi.w);
  const key=JSON.stringify([aov.indices,roi]);
  if (active.hdrCache?.key!==key) active.hdrCache={key,words:reads.hdr(wire,roi,aov.indices)};
  const after=displayHdr(active.hdrCache.words,hdr.channels,roi,aov,ev);
  return {...after,roi,aov:aov.name,kind:aov.kind,ms:performance.now()-start};
}

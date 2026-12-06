import { openV2, renderV2 } from './zxil.js';
import { openTileStudy } from './tile-lab-source.js';
import { studioReads, hdrPreview } from './studio-reads.js';
import {checkSize, decodePng, isPng, primariesFromIcc} from './png.js';

const utf8 = new TextDecoder();
const empty = new Uint8Array();
const maxFile = 128 * 1024 * 1024;
const preview = 0xffffffff;
let module, engine, bytesLoaded, active;
let lab;
let generations = 0;

function heap() { return new Uint8Array(engine.memory.buffer); }

function textAt(ptr) {
  const data = heap();
  return utf8.decode(data.subarray(ptr, data.indexOf(0, ptr)));
}

async function boot() {
  if (!module) {
    const response = await fetch('./zx_studio.wasm');
    if (!response.ok) throw new Error('Unable to load zx_studio.wasm.');
    const bytes = await response.arrayBuffer();
    module = await WebAssembly.compile(bytes);
    bytesLoaded = bytes.byteLength;
  }
  if (!engine) {
    const wat = {
      fd_close: () => 8, fd_read: () => 8, fd_seek: () => 8, fd_fdstat_get: () => 8,
      fd_prestat_get: () => 8, fd_prestat_dir_name: () => 8, path_open: () => 8,
      fd_write: (_fd, vectors, count, written) => {
        const view = new DataView(engine.memory.buffer);
        let total = 0;
        for (let i = 0; i < count; i++) total += view.getUint32(vectors+8*i+4, true);
        view.setUint32(written, total, true);
        return 0;
      },
      environ_sizes_get: (a, b) => {
        const view = new DataView(engine.memory.buffer);
        view.setUint32(a, 0, true); view.setUint32(b, 0, true);
        return 0;
      },
      environ_get: () => 0,
      clock_time_get: (_id, _precision, out) => {
        new DataView(engine.memory.buffer).setBigUint64(out, BigInt(Date.now()) * 1000000n, true);
        return 0;
      },
      random_get: (ptr, n) => {
        for (let i = 0; i < n; i += 65536) crypto.getRandomValues(heap().subarray(ptr+i, ptr+Math.min(n,i+65536)));
        return 0;
      },
      proc_exit: code => { throw new Error('Wasm stopped with status ' + code + '.'); }
    };
    const imports = {studio: {fail: ptr => { throw new Error(textAt(ptr)); }}, wasi_snapshot_preview1: {}};
    for (const {module: group, name} of WebAssembly.Module.imports(module)) {
      if (group === 'wasi_snapshot_preview1') imports[group][name] = wat[name] ?? (() => 52);
    }
    engine = (await WebAssembly.instantiate(module, imports)).exports;
    engine._initialize?.();
    generations++;
  }
  return {bytes: bytesLoaded};
}

function alloc(data, allocated) {
  if (!data.length) return 0;
  const ptr = engine.zx_alloc(data.length);
  allocated.push(ptr);
  heap().set(data, ptr);
  return ptr;
}

function words(ptr, count) {
  const view = new DataView(engine.memory.buffer, ptr, 4*count);
  return Array.from({length:count}, (_, i) => view.getUint32(4*i, true));
}

function take(ptr, n, allocated) {
  if (!n) return empty;
  allocated.push(ptr);
  return heap().slice(ptr, ptr+n);
}

function withMemory(task) {
  const allocated = [];
  try {
    return task(allocated);
  } catch (error) {
    // Wasm error exits bypass C++ unwinding. The whole heap is discarded.
    engine = null;
    active = null;
    if (error && typeof error === 'object') error.activeCleared = true;
    throw error;
  } finally {
    if (engine) for (const ptr of allocated) engine.zx_free(ptr);
  }
}

function decode(bytes, index = preview) {
  return withMemory(memory => {
    const p = alloc(bytes, memory), out = alloc(new Uint8Array(44), memory);
    const start = performance.now();
    engine.zx_decode(p, bytes.length, index, out);
    const ms = performance.now()-start;
    const [width,height,channels,depth,ptr,length,iccPtr,iccLength,p3,format,alpha] = words(out,11);
    const icc = take(iccPtr, iccLength, memory);
    return {width,height,channels,depth,pixels:take(ptr,length,memory),icc,
      primaries:p3 || primariesFromIcc(icc),format,alpha,ms};
  });
}

function layers(bytes) {
  return withMemory(memory => {
    const p = alloc(bytes, memory), out = alloc(new Uint8Array(28), memory);
    const start = performance.now();
    engine.zx_layers(p, bytes.length, out);
    const ms = performance.now()-start;
    const [width,height,depth,count,hasPreview,ptr,length] = words(out,7);
    const packed = take(ptr,length,memory);
    const view = new DataView(packed.buffer);
    const rows = [];
    for (let i = 0; i < count; i++) {
      const [x,y,w,h,opacity,blend,visible,channels,nameAt,nameLen] =
        Array.from({length:10}, (_, j) => view.getUint32(40*i+4*j, true));
      rows.push({x,y,w,h,opacity,blend,visible,channels,name:utf8.decode(packed.subarray(nameAt,nameAt+nameLen))});
    }
    return {width,height,depth,hasPreview:Boolean(hasPreview),rows,ms};
  });
}

function encode(image, mode) {
  const {width,height,channels,depth,pixels,icc,primaries,alpha} = image;
  return withMemory(memory => {
    const p = alloc(pixels, memory), profile = alloc(icc, memory), out = alloc(new Uint8Array(8), memory);
    const start = performance.now();
    engine.zx_encode(p,width,height,channels,depth,profile,icc.length,mode === 'photo' ? 1 : 0,primaries,alpha,out);
    const ms = performance.now()-start;
    const [ptr,length] = words(out,2);
    return {bytes:take(ptr,length,memory),ms};
  });
}

async function decodeJpeg(bytes) {
  const frame = await createImageBitmap(new Blob([bytes], {type:'image/jpeg'}), {imageOrientation:'from-image'});
  try {
    const {width, height} = frame;
    checkSize(width,height);
    const ctx = new OffscreenCanvas(width,height).getContext('2d', {colorSpace:'srgb', willReadFrequently:true});
    ctx.drawImage(frame,0,0);
    const rgba = ctx.getImageData(0,0,width,height).data;
    const pixels = new Uint8Array(width*height*3);
    for (let j = 0, i = 0; i < rgba.length; i += 4, j += 3) {
      pixels[j] = rgba[i]; pixels[j+1] = rgba[i+1]; pixels[j+2] = rgba[i+2];
    }
    return {width,height,channels:3,depth:8,pixels,icc:empty,primaries:0,alpha:0,jpegSrgbBaseline:true};
  } finally { frame.close(); }
}

function photoRgb(image) {
  const {width,height,channels,depth,pixels} = image;
  if (channels === 3 && depth === 8) return image;
  const rgb = new Uint8Array(width*height*3);
  const divisor = depth === 16 ? 65535 : 255;
  const sample = depth === 8 ? i => pixels[i] : i => pixels[2*i] + 256*pixels[2*i+1];
  for (let i = 0, o = 0; i < pixels.length/(depth/8); i += channels, o += 3) {
    const a = channels === 4 ? sample(i+3)/divisor : 1;
    for (let c = 0; c < 3; c++) {
      const s = sample(i+c)/divisor;
      rgb[o+c] = Math.round(255*((image.alpha === 1 ? s : s*a)+(1-a)));
    }
  }
  return {...image,pixels:rgb,channels:3,depth:8,alpha:0};
}

function diff(a,b) {
  let different = 0, sumSquares = 0, max = 0;
  const step = a.depth/8;
  for (let i = 0; i < a.pixels.length; i += step) {
    let d = a.pixels[i]-b.pixels[i];
    if (step === 2) d += 256*(a.pixels[i+1]-b.pixels[i+1]);
    const magnitude = Math.abs(d);
    if (magnitude) different++;
    if (magnitude > max) max = magnitude;
    sumSquares += d*d;
  }
  const error = sumSquares/(a.pixels.length/step);
  const psnr = error ? 10*Math.log10(((1 << a.depth)-1)**2/error) : null;
  return {different,max,psnr};
}

function roundtrip(mode, selected = active) {
  if (!selected?.source) throw new Error('Choose a single image to encode.');
  const input = mode === 'photo' ? photoRgb(selected.source) : selected.source;
  const {bytes,ms} = encode(input,mode);
  const result = decode(bytes);
  const stats = diff(input,result);
  return {name:selected.name,sourceBytes:selected.size,before:input,after:result,wire:bytes,encodeMs:ms,stats,
    adapted:mode === 'photo' && input !== selected.source,
    jpegSrgbBaseline:Boolean(selected.source.jpegSrgbBaseline)};
}

const reads=studioReads({withMemory,alloc,words,take,engine:()=>engine,heap});

async function open({bytes, file, name, mode}) {
  const started=performance.now();
  const header=file ? new Uint8Array(await file.slice(0,64).arrayBuffer()) : bytes.subarray(0,64);
  const magic=utf8.decode(header.subarray(0,4));
  const selected={name:file?.name ?? name,size:file?.size ?? bytes.length};
  const base={name:selected.name,sourceBytes:selected.size};
  if (magic==='ZXH3') throw new Error('ZXH3 opens in the desktop ZX-Photo tool. Studio supports ZXP1 and ZXL2.');
  if (magic==='ZXIL' && header[4]===2 && header[5]===0) {
    const source=file ?? new Blob([bytes]);
    const tiled=await openV2(source,header,reads);
    const after=await renderV2(tiled,{preview:true},reads.tile);
    active={...selected,tiled};
    return {...base,doc:tiled.doc,after,decodeMs:performance.now()-started,rangeBytes:tiled.stats.bytes};
  }
  if (!selected.size || selected.size>maxFile) throw new Error('The Studio input limit for this format is 128 MiB.');
  if (file) bytes=new Uint8Array(await file.arrayBuffer());
  if (magic==='ZXF1' || magic==='ZXF2') {
    const hdr=reads.info(bytes), next={...selected,hdr,wire:bytes};
    const after=hdrPreview(next,reads);
    active=next;
    return {...base,hdr,signature:magic,after};
  }
  if (magic==='ZXRW') {
    const result=reads.raw(bytes);
    active=selected;
    return {...base,...result,decodeMs:result.raw.ms};
  }
  if (magic === 'ZXIL') {
    const doc = layers(bytes);
    const after = doc.hasPreview ? decode(bytes) : null;
    active = {...selected,wire:bytes};
    return {...base,doc,after,decodeMs:doc.ms+(after?.ms ?? 0)};
  }
  if (isPng(bytes) || (bytes[0] === 255 && bytes[1] === 216)) {
    selected.source = isPng(bytes) ? await decodePng(bytes) : await decodeJpeg(bytes);
    const result = roundtrip(mode,selected);
    active = selected;
    return result;
  }
  if (!['ZXI2','\x57\x32\x34\x30','\x57\x31\x38\x38','ZXA8','ZXTI','W69G','ZXP1','ZXL2'].includes(magic)) {
    throw new Error('Choose a PNG, JPEG, ZXI, ZXIL, ZXF, ZX-RAW, or ZX-Photo file.');
  }
  const after = decode(bytes);
  active = {...selected,source:after};
  return {...base,after};
}

let queue = Promise.resolve();
globalThis.onmessage = ({data}) => {
  queue = queue.then(async () => {
    const {id,type}=data;
    try {
      const info=await boot();
      let result, transfer=[];
      if (type==='boot') result=info;
      else if (type==='lab-open') {
        lab=await openTileStudy(reads);
        result=lab.info;
        transfer.push(result.overview.pixels.buffer);
      } else if (type==='lab-view') {
        result=await lab.view(data.viewport);
        transfer.push(result.pixels.buffer);
      } else if (type==='lab-patch') {
        result=await lab.patch(data.col, data.row);
        transfer.push(result.pixels.buffer);
      }
      else if (type==='open') {
        result=await open(data);
        if ((result.raw || result.hdr || result.doc?.v2) && result.after)
          transfer.push(result.after.pixels.buffer);
      } else if (type==='encode') result=roundtrip(data.mode);
      else if (type==='view' && active?.tiled) {
        result=await renderV2(active.tiled,data,reads.tile);
        transfer.push(result.pixels.buffer);
      } else if (type==='hdr' && active?.hdr) {
        result=hdrPreview(active,reads,data.aov,data.ev,data.roi,data.gamma,data.alphaMode ?? 'auto');
        transfer.push(result.pixels.buffer);
      } else if (type==='hdr-values' && active?.hdr) {
        result=reads.hdr(active.wire,data.roi,data.channels);
        transfer.push(result.buffer);
      } else if (type==='layer' && active?.tiled) {
        const start=performance.now();
        const image=await active.tiled.crop(data.index,data.level ?? 0,data.roi,reads.tile);
        result={...image,ms:performance.now()-start};
        transfer.push(result.pixels.buffer);
      } else if (type==='layer' && active?.wire && !active.hdr) {
        result=decode(active.wire,data.index);
        transfer.push(result.pixels.buffer);
      } else throw new Error('Open a file that supports this operation.');
      postMessage({id,result,wasmBytes:engine.memory.buffer.byteLength,generations},transfer);
    } catch (error) {
      if (!engine && module) {
        try { await boot(); } catch { /* The next request can retry initialization. */ }
      }
      postMessage({id,error:error.message,activeCleared:Boolean(error?.activeCleared),generations});
    }
  });
};

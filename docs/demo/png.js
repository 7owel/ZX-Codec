const signature = [137, 80, 78, 71, 13, 10, 26, 10];
const adam7 = [[0,0,8,8], [4,0,8,8], [0,4,4,8], [2,0,4,4], [0,2,2,4], [1,0,2,2], [0,1,1,2]];
const sourceChannels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4};
const sourceDepths = {0: [1,2,4,8,16], 2: [8,16], 3: [1,2,4,8], 4: [8,16], 6: [8,16]};
const maxPixels = 25165824;

function check(condition, message) {
  if (!condition) throw new Error(message);
}

export function checkSize(width, height) {
  check(width && height && width <= 16384 && height <= 16384 && width * height <= maxPixels,
    'Studio limit: 24 megapixels and 16,384 pixels on either side.');
}

export function isPng(bytes) {
  return signature.every((byte, i) => bytes[i] === byte);
}

async function inflate(parts, limit, expected) {
  const stream = new Blob(parts).stream().pipeThrough(new DecompressionStream('deflate'));
  const reader = stream.getReader();
  const data = new Uint8Array(limit);
  let at = 0;
  try {
    for (;;) {
      const {value, done} = await reader.read();
      if (done) break;
      check(value.length <= limit - at, 'PNG data exceeds its declared dimensions or ICC limit.');
      data.set(value, at);
      at += value.length;
    }
    check(!expected || at === limit, 'Incomplete PNG pixel data.');
    return expected ? data : data.slice(0, at);
  } catch (error) {
    await reader.cancel().catch(() => {});
    throw error;
  }
}

function paeth(a, b, c) {
  const p = a + b - c;
  const da = Math.abs(p-a), db = Math.abs(p-b), dc = Math.abs(p-c);
  return da <= db && da <= dc ? a : db <= dc ? b : c;
}

function filter(row, previous, kind, stride) {
  check(kind <= 4, 'Unknown PNG row filter.');
  if (kind === 0) return;
  for (let i = 0; i < row.length; i++) {
    const a = i >= stride ? row[i-stride] : 0;
    const b = previous[i];
    const c = i >= stride ? previous[i-stride] : 0;
    if (kind === 1) row[i] += a;
    else if (kind === 2) row[i] += b;
    else if (kind === 3) row[i] += (a+b) >> 1;
    else row[i] += paeth(a,b,c);
  }
}

function unpack(row, depth, i) {
  if (depth === 16) return (row[2*i] << 8) + row[2*i+1];
  if (depth === 8) return row[i];
  const bit = i * depth;
  return (row[bit >> 3] >> (8-depth-(bit & 7))) & ((1 << depth)-1);
}

function chunkType(bytes, at) {
  return String.fromCharCode(...bytes.subarray(at, at+4));
}

export function primariesFromIcc(icc) {
  if (!icc?.length) return 0;
  const ascii = new TextDecoder('latin1').decode(icc);
  return /display\s*p3|dci-p3/i.test(ascii.replaceAll('\0', '')) ? 1 : 0;
}

export async function decodePng(bytes) {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  check(isPng(bytes) && bytes.length >= 33 && view.getUint32(8) === 13 && chunkType(bytes, 12) === 'IHDR',
    'Incomplete PNG header.');
  const width = view.getUint32(16), height = view.getUint32(20);
  checkSize(width, height);
  const depth = bytes[24], kind = bytes[25], interlace = bytes[28];
  check(sourceDepths[kind]?.includes(depth) && bytes[26] === 0 && bytes[27] === 0 && interlace <= 1,
    'Unsupported PNG sample layout.');
  let palette, transparency, iccChunk, p3 = false, ended = false;
  const compressed = [];
  for (let at = 33; at+12 <= bytes.length;) {
    const length = view.getUint32(at);
    const type = chunkType(bytes, at+4);
    check(length <= bytes.length-at-12, 'Truncated PNG chunk.');
    const data = bytes.subarray(at+8, at+8+length);
    if (type === 'PLTE') palette = data;
    if (type === 'tRNS') transparency = data;
    if (type === 'iCCP') iccChunk = data;
    if (type === 'cICP') p3 = data[0] === 12 && data[1] === 13;
    if (type === 'IDAT') compressed.push(data);
    if (type === 'IEND') { ended = true; break; }
    at += length+12;
  }
  check(compressed.length && ended, 'PNG is missing image data or its ending chunk.');
  if (kind === 3) check(palette && palette.length > 0 && palette.length <= 768 && palette.length % 3 === 0,
    'Invalid PNG palette.');
  if (kind === 0 && transparency) check(transparency.length === 2, 'Invalid PNG transparent gray key.');
  if (kind === 2 && transparency) check(transparency.length === 6, 'Invalid PNG transparent RGB key.');
  const colors = sourceChannels[kind];
  const depthOut = Math.max(depth, 8), max = (1 << depthOut)-1;
  const channels = transparency || kind === 4 || kind === 6 ? 4 : 3;
  const output = new Uint8Array(width*height*channels*(depthOut/8));
  const passes = (interlace ? adam7 : [[0,0,1,1]]).map(([x,y,sx,sy]) => {
    const w = Math.max(0, Math.ceil((width-x)/sx));
    const h = Math.max(0, Math.ceil((height-y)/sy));
    return {x,y,sx,sy,w,h,stride: Math.ceil(w*colors*depth/8)};
  }).filter(pass => pass.w && pass.h);
  const length = passes.reduce((sum, pass) => sum+(pass.stride+1)*pass.h, 0);
  const data = await inflate(compressed, length, true);
  const byteStep = Math.ceil(depth*colors/8);
  const keys = [];
  if (transparency && (kind === 0 || kind === 2)) {
    for (let i = 0; i < colors; ++i) keys.push((transparency[2*i] << 8) + transparency[2*i+1]);
  }
  let at = 0;
  for (const pass of passes) {
    let previous = new Uint8Array(pass.stride);
    for (let y = 0; y < pass.h; y++) {
      const filterKind = data[at++];
      const row = data.subarray(at, at+pass.stride);
      at += pass.stride;
      filter(row, previous, filterKind, byteStep);
      previous = row;
      for (let x = 0; x < pass.w; x++) {
        const i = x*colors, first = unpack(row, depth, i);
        let r, g, b, a = max;
        if (kind === 3) {
          check(3*first+2 < palette.length, 'PNG palette index exceeds its table.');
          r = palette[3*first]; g = palette[3*first+1]; b = palette[3*first+2];
          a = transparency?.[first] ?? 255;
        } else if (kind === 0 || kind === 4) {
          r = g = b = first * (max / ((1 << depth)-1));
          if (kind === 4) a = unpack(row, depth, i+1);
          else if (first === keys[0]) a = 0;
        } else {
          r = first; g = unpack(row, depth, i+1); b = unpack(row, depth, i+2);
          if (kind === 6) a = unpack(row, depth, i+3);
          else if (r === keys[0] && g === keys[1] && b === keys[2]) a = 0;
        }
        const j = ((pass.y+y*pass.sy)*width+pass.x+x*pass.sx)*channels;
        if (depthOut === 8) {
          output[j] = r; output[j+1] = g; output[j+2] = b;
          if (channels === 4) output[j+3] = a;
        } else {
          output[2*j] = r; output[2*j+1] = r >> 8;
          output[2*j+2] = g; output[2*j+3] = g >> 8;
          output[2*j+4] = b; output[2*j+5] = b >> 8;
          if (channels === 4) { output[2*j+6] = a; output[2*j+7] = a >> 8; }
        }
      }
    }
  }
  let icc = new Uint8Array();
  if (iccChunk) {
    const end = iccChunk.indexOf(0);
    check(end > 0 && end <= 79 && iccChunk[end+1] === 0, 'Invalid PNG ICC chunk.');
    icc = await inflate([iccChunk.subarray(end+2)], 1 << 20, false);
    check(icc.length, 'Incomplete PNG ICC profile.');
  }
  return {width,height,channels,depth:depthOut,pixels:output,icc,alpha:channels === 4 ? 2 : 0,
    primaries:p3 ? 1 : primariesFromIcc(icc)};
}

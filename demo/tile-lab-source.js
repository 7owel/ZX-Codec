import {openV2, renderV2} from './zxil.js';

const base = './samples/tile-study/';

async function fetchPart(name) {
  const response = await fetch(base + name);
  if (!response.ok) throw new Error('Unable to read the Fjord Study sample.');
  return response.arrayBuffer();
}

// The files are exact, non-overlapping ranges of fjord-study.zxil. This gives
// static hosts partial reads even when they do not support HTTP Range headers.
export async function openTileStudy(reads) {
  const index = await fetchPart('index.bin');
  const header = new DataView(index);
  const size = Number(header.getBigUint64(56, true));
  const count = Number(header.getBigUint64(48, true));
  const first = index.byteLength - count * 16;
  const packets = new Map();
  const staged = new Map();
  const trace = [];
  for (let i = 0; i < count; i++) {
    const at = first + i * 16;
    packets.set(Number(header.getBigUint64(at, true)), {
      i, length:header.getUint32(at+8, true), mode:header.getUint32(at+12, true)
    });
  }
  const source = {
    size,
    slice(start, end) {
      return {async arrayBuffer() {
        if (end <= index.byteLength) return index.slice(start, end);
        const packet = packets.get(start);
        if (!packet || packet.length !== end - start) throw new Error('Unknown sample range.');
        const bytes = staged.get(packet.i) ?? await fetchPart(`t${packet.i}.bin`);
        if (bytes.byteLength !== packet.length) throw new Error('Incomplete sample tile.');
        trace.push(packet);
        return bytes;
      }};
    }
  };
  const layers = await openV2(source, new Uint8Array(index, 0, 64), reads);
  const {doc, pages} = layers;
  const mips = pages[0].mip.map(({w, h, nx}) => ({w, h, nx, ny:Math.ceil(h / doc.tile)}));
  const initial = await renderV2(layers,
    {viewport:{x:0, y:0, w:doc.width, h:doc.height, level:mips.length-1}}, reads.tile);
  const overview = {width:initial.width, height:initial.height, pixels:initial.pixels};

  return {
    info:{width:doc.width, height:doc.height, tile:doc.tile, size, mips, metadataBytes:index.byteLength,
      rawBytes:doc.width*doc.height*pages[0].channels, overview, overviewBytes:initial.rangeBytes},
    async view(viewport) {
      trace.length = 0;
      const {base, nx} = pages[0].mip[viewport.level];
      const span = doc.tile * 2**viewport.level;
      const ids = [];
      for (let row = Math.floor(viewport.y/span); row*span < viewport.y+viewport.h; row++) {
        for (let col = Math.floor(viewport.x/span); col*span < viewport.x+viewport.w; col++) ids.push(base+row*nx+col);
      }
      try {
        for (let i = 0; i < ids.length; i += 4) {
          const batch = ids.slice(i,i+4);
          const parts = await Promise.all(batch.map(id => fetchPart(`t${id}.bin`)));
          batch.forEach((id,j) => staged.set(id,parts[j]));
        }
        const picture = await renderV2(layers, {viewport}, reads.tile);
        return {...picture, tiles:trace.map(({i, length, mode}) => ({col:(i-base)%nx,
          row:Math.floor((i-base)/nx), length, mode}))};
      } finally {
        staged.clear();
      }
    },
    async patch(col, row) {
      trace.length = 0;
      const x = col * doc.tile, y = row * doc.tile;
      const picture = await layers.crop(0, 0, {
        x, y, w:Math.min(doc.tile, doc.width-x), h:Math.min(doc.tile, doc.height-y)
      }, reads.tile);
      return {...picture, x, y, mode:trace[0].mode, payloadBytes:trace[0].length};
    }
  };
}

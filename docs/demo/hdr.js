import { half } from './zxil.js';

const utf8 = new TextDecoder('utf-8', {ignoreBOM:true});

export function hdrInfo(bytes) {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const [width,height,x,y,displayX,displayY,displayWidth,displayHeight] =
    Array.from({length:8}, (_, index) => view.getInt32(4*index, true));
  const count = view.getUint32(32, true), length = view.getUint32(36, true);
  const attrs = bytes.slice(40, 40+length);
  const channels = [];
  let at = 40+length;
  for (let index = 0; index < count; index++) {
    const n = bytes[at++], pLinear = bytes[at++], type = bytes[at++];
    channels.push({name:utf8.decode(bytes.subarray(at, at+n)), pLinear, type});
    at += n;
  }
  const names = channels.map(channel => channel.name.toLowerCase());
  function lookup(aliases, allow=()=>true) {
    for (const alias of aliases) {
      const exact = names.indexOf(alias);
      if (exact >= 0 && allow(exact)) return exact;
    }
    for (const alias of aliases) {
      const suffix = names.findIndex((name,index) => allow(index) && name.endsWith('.'+alias));
      if (suffix >= 0) return suffix;
    }
    return -1;
  }
  function exactVector(prefix, components) {
    const indices = components.map(component => names.indexOf(prefix+component));
    return indices.every(index => index >= 0) ? {indices,prefix} : null;
  }
  function vector(prefixes, components) {
    for (const prefix of prefixes) {
      const first = prefix+components[0];
      for (const name of names) {
        const namespace = name === first ? '' : name.endsWith('.'+first) ? name.slice(0, -first.length) : null;
        if (namespace === null) continue;
        const result = exactVector(namespace+prefix, components);
        if (result) return result;
      }
    }
    return null;
  }
  const rgb = ['r','g','b'];
  const color = exactVector('', rgb) ?? vector(['combined.','beauty.','rgba.'], rgb);
  const normal = vector(['n.','normal.','n','normal'], ['x','y','z']);
  const alphaMatch = color ? names.indexOf(color.prefix+'a') : -1;
  const rawAlpha = names.indexOf('a');
  const alpha = alphaMatch >= 0 ? alphaMatch : rawAlpha >= 0 ? rawAlpha
    : lookup(['alpha','rgba.a','beauty.a','combined.a']);
  const depth = lookup(['z','depth.z','z.z','depth'], index => !normal?.indices.includes(index) &&
    !/(^|\.)(n|normal|p|position|velocity|vector|motion)\.z$/.test(names[index]));
  const id = lookup(['objectid','object.id','indexob','id.object','object_id','id']);
  const aovs = [];
  if (color) aovs.push({name:'Beauty', indices:alpha>=0?[...color.indices,alpha]:color.indices, kind:'color'});
  if (depth >= 0) {
    aovs.push({name:'Depth', indices:alpha>=0?[depth,alpha]:[depth], kind:'depth'});
  }
  if (normal) aovs.push({name:'Normal', indices:normal.indices, kind:'normal'});
  if (alpha >= 0) aovs.push({name:'Alpha', indices:[alpha], kind:'alpha'});
  if (id >= 0) aovs.push({name:'ObjectID', indices:[id], kind:'id'});
  const named = new Set(aovs.flatMap(aov => aov.indices));
  for (let index = 0; index < channels.length; index++) {
    if (!named.has(index)) aovs.push({name:channels[index].name, indices:[index],
      kind:channels[index].type===0?'id':'data'});
  }
  return {width,height,x,y,displayX,displayY,displayWidth,displayHeight,channels,attrs,aovs};
}

const clamp = value => Number.isNaN(value) ? 0 : Math.min(1, Math.max(0, value));
const tableScale = 16384;
const curves = {
  srgb: value => value <= 0.0031308 ? 12.92*value : 1.055*value**(1/2.4)-0.055,
  rec709: value => value < 0.018 ? 4.5*value : 1.099*value**0.45-0.099,
};
const transfer = Object.fromEntries(Object.entries(curves).map(([name, curve]) =>
  [name, Float32Array.from({length:tableScale+1}, (_, index) => 255*curve(index/tableScale))]));
const littleEndian = new Uint8Array(Uint16Array.of(1).buffer)[0] === 1;
let halfValues;

function planeReaders(packed, channels, indices, count) {
  let at = packed.byteOffset;
  return indices.map(index => {
    const {type} = channels[index], unit = type===1 ? 2 : 4;
    const offset = at;
    at += unit*count;
    if (littleEndian && offset%unit === 0) {
      if (type === 1) {
        halfValues ??= Float32Array.from({length:65536}, (_, word) => half(word));
        const data = new Uint16Array(packed.buffer, offset, count);
        return index => halfValues[data[index]];
      }
      const data = type===2 ? new Float32Array(packed.buffer, offset, count)
        : new Uint32Array(packed.buffer, offset, count);
      return index => data[index];
    }
    const data = new DataView(packed.buffer, offset, unit*count);
    if (type === 1) return index => half(data.getUint16(index*2, true));
    if (type === 2) return index => data.getFloat32(index*4, true);
    return index => data.getUint32(index*4, true);
  });
}

// Renderers often fill rays that miss all geometry with 1e10 or infinity.
const maxSceneDepth = 1e10;
const validDepth = value => value > 0 && value < maxSceneDepth;

function depthLimits(depth, alpha, count) {
  const valid = [];
  const stride = Math.max(1, Math.floor(count/16384));
  for (let index = 0; index < count; index += stride) {
    const z = depth(index);
    if (validDepth(z) && (!alpha || alpha(index)>0)) valid.push(z);
  }
  // Sparse geometry may miss the sampled grid.
  if (!valid.length && stride > 1) {
    for (let index = 0; index < count; index++) {
      const z = depth(index);
      if (validDepth(z) && (!alpha || alpha(index)>0)) valid.push(z);
    }
  }
  if (!valid.length) return null;
  valid.sort((a,b) => a-b);
  let last = valid.length-1;
  let background = maxSceneDepth;
  // Without an alpha mask a repeated far plane can dominate the percentile.
  // Reject it only when separated by a large gap and essentially constant.
  if (!alpha) {
    const plateau = valid[last], tolerance = plateau*1e-6;
    let edge = last;
    while (edge > 0 && plateau-valid[edge-1] <= tolerance) edge--;
    if (edge >= 8 && last-edge >= 8 && plateau > 16*valid[edge-1]) {
      background = valid[edge];
      last = edge-1;
    }
  }
  const tail = last >= 100 ? Math.floor(last*0.01) : 0;
  return {near:valid[tail], far:valid[last-tail], background};
}

function contains(count, test) {
  for (let index = 0; index < count; index++) if (test(index)) return true;
  return false;
}

export function displayHdr(packed, channels, roi, aov, ev, gamma='srgb') {
  const {w:width,h:height} = roi, count = width*height;
  const pixels = new Uint8ClampedArray(count*4);
  const [r,g,b,a] = planeReaders(packed, channels, aov.indices, count);
  let depthRange;
  let alpha = 0;
  if (aov.kind === 'color') {
    const gain = 2**Math.max(-6, Math.min(6, Number.isFinite(ev)?ev:0));
    const mode = gamma==='rec709' ? 'rec709' : 'srgb';
    const table = transfer[mode];
    const curve = curves[mode];
    function display(linear) {
      const v = clamp(linear);
      // Retain the exact piecewise curve close to its toe.
      return v < 0.024 ? 255*curve(v) : table[Math.round(v*tableScale)];
    }
    // Some legacy renders include an unused, zero-filled A plane alongside
    // visible RGB. Preserve those colors and show that plane in Alpha.
    const coveragePlane = a && (contains(count,index => a(index)>0) ||
      !contains(count,index => r(index)>0 || g(index)>0 || b(index)>0)) ? a : null;
    alpha = coveragePlane ? 2 : 0;
    for (let index = 0, out = 0; index < count; index++, out += 4) {
      const coverage = coveragePlane ? clamp(coveragePlane(index)) : 1;
      if (coverage === 0) continue;
      const exposure = gain/coverage;
      pixels[out] = display(r(index)*exposure);
      pixels[out+1] = display(g(index)*exposure);
      pixels[out+2] = display(b(index)*exposure);
      pixels[out+3] = coverage*255;
    }
  } else if (aov.kind === 'alpha') {
    alpha = 2;
    for (let index = 0, out = 0; index < count; index++, out += 4) {
      pixels[out] = pixels[out+1] = pixels[out+2] = 255;
      pixels[out+3] = 255*clamp(r(index));
    }
  } else if (aov.kind === 'depth') {
    const coveragePlane = g && contains(count,index => g(index)>0) ? g : null;
    const limits = depthLimits(r, coveragePlane, count);
    if (limits) depthRange = [limits.near, limits.far];
    const scale = limits && limits.far > limits.near ? 1/(limits.far-limits.near) : 0;
    for (let index = 0, out = 0; index < count; index++, out += 4) {
      const z = r(index), inScene = limits && validDepth(z) && z<limits.background &&
        (!coveragePlane || coveragePlane(index)>0);
      const value = inScene ? 255*(1-clamp((z-limits.near)*scale)) : 0;
      pixels[out] = pixels[out+1] = pixels[out+2] = value;
      pixels[out+3] = 255;
    }
  } else if (aov.kind === 'normal') {
    for (let index = 0, out = 0; index < count; index++, out += 4) {
      const x = r(index), y = g(index), z = b(index);
      if ((x || y || z) && Number.isFinite(x) && Number.isFinite(y) && Number.isFinite(z)) {
        pixels[out] = 255*clamp(x*.5+.5);
        pixels[out+1] = 255*clamp(y*.5+.5);
        pixels[out+2] = 255*clamp(z*.5+.5);
      }
      pixels[out+3] = 255;
    }
  } else {
    for (let index = 0, out = 0; index < count; index++, out += 4) {
      const value = r(index);
      if (aov.kind === 'id') {
        const id = Number.isFinite(value) ? Math.min(0xffffffff, Math.max(0,value))>>>0 : 0;
        const hash = Math.imul(id^(id>>>16), 0x45d9f3b)>>>0;
        pixels[out] = hash&255;
        pixels[out+1] = (hash>>>11)&255;
        pixels[out+2] = (hash>>>21)&255;
      } else {
        pixels[out] = pixels[out+1] = pixels[out+2] = 255*clamp(value);
      }
      pixels[out+3] = 255;
    }
  }
  return {width,height,channels:4,depth:8,alpha,
    primaries:0,format:6,pixels:new Uint8Array(pixels.buffer),icc:new Uint8Array(),depthRange};
}

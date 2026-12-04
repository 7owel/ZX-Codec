import { half } from './zxil.js';

const utf8=new TextDecoder('utf-8',{ignoreBOM:true});

export function hdrInfo(bytes) {
  const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  const [width,height,x,y,displayX,displayY,displayWidth,displayHeight] =
    Array.from({length:8},(_,i)=>v.getInt32(4*i,true));
  const count=v.getUint32(32,true), length=v.getUint32(36,true), attrs=bytes.slice(40,40+length);
  const channels=[];
  let at=40+length;
  for (let i=0;i<count;i++) {
    const n=bytes[at++], pLinear=bytes[at++], type=bytes[at++];
    channels.push({name:utf8.decode(bytes.subarray(at,at+n)),pLinear,type});
    at+=n;
  }
  const find=(...names)=>channels.findIndex(c=>names.includes(c.name.toLowerCase()));
  const rgb=['r','g','b'].map(c=>find(c,'beauty.'+c,'rgba.'+c));
  const alpha=find('a','alpha','rgba.a','beauty.a');
  const depth=find('z','depth','depth.z','z.z');
  const normal=['x','y','z'].map(c=>find('n.'+c,'normal.'+c,'n'+c,'normal'+c));
  const id=find('objectid','object.id','id','id.object','object_id');
  const aovs=[];
  if (rgb.every(c=>c>=0)) aovs.push({name:'Beauty',indices:rgb,kind:'color'});
  if (alpha>=0) aovs.push({name:'Alpha',indices:[alpha],kind:'alpha'});
  if (depth>=0) aovs.push({name:'Depth',indices:[depth],kind:'depth'});
  if (normal.every(c=>c>=0)) aovs.push({name:'Normal',indices:normal,kind:'normal'});
  if (id>=0) aovs.push({name:'ObjectID',indices:[id],kind:'id'});
  const named=new Set(aovs.flatMap(a=>a.indices));
  for (let i=0; i<channels.length; ++i) {
    if (!named.has(i)) aovs.push({name:channels[i].name,indices:[i],kind:channels[i].type===0?'id':'data'});
  }
  return {width,height,x,y,displayX,displayY,displayWidth,displayHeight,channels,attrs,aovs};
}

const clamp = value => Number.isNaN(value) ? 0 : Math.min(1,Math.max(0,value));
function srgb(value) {
  const x=clamp(value);
  return x<=0.0031308 ? 12.92*x : 1.055*x**(1/2.4)-0.055;
}

export function displayHdr(packed, channels, roi, aov, ev) {
  const {w:width,h:height}=roi, n=width*height;
  const pixels=new Uint8ClampedArray(n*4);
  let at=0;
  const values=aov.indices.map(index=>{
    const {type}=channels[index], unit=type===1?2:4;
    const plane=new DataView(packed.buffer,packed.byteOffset+at,unit*n);
    at+=unit*n;
    if (type===1) return i=>half(plane.getUint16(i*2,true));
    if (type===2) return i=>plane.getFloat32(i*4,true);
    return i=>plane.getUint32(i*4,true);
  });
  const gain=2**Math.max(-6,Math.min(6,ev));
  for (let i=0,j=0;i<n;i++,j+=4) {
    let v=values[0](i);
    if (aov.kind==='id') {
      const id=Number.isFinite(v)?v>>>0:0, hash=Math.imul(id^(id>>>16),0x45d9f3b)>>>0;
      pixels[j]=hash&255; pixels[j+1]=(hash>>>11)&255; pixels[j+2]=(hash>>>21)&255;
    } else if (aov.kind==='color' || aov.kind==='normal') {
      for (let c=0;c<3;c++) {
        v=values[c](i);
        pixels[j+c]=255*(aov.kind==='color'?srgb(v*gain):clamp(Number.isFinite(v)?v*.5+.5:0));
      }
    } else {
      if (aov.kind==='depth') v=v>0&&Number.isFinite(v)?1/(1+v):0;
      pixels[j]=pixels[j+1]=pixels[j+2]=255*clamp(v);
    }
    pixels[j+3]=255;
  }
  return {width,height,channels:4,depth:8,alpha:0,primaries:0,format:6,
    pixels:new Uint8Array(pixels.buffer),icc:new Uint8Array()};
}

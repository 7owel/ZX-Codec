const $ = id => document.getElementById(id);
const worker = new Worker(new URL('./worker.js', import.meta.url), {type:'module'});
const pending = new Map();
const modes = [...document.querySelectorAll('.mode')];
const blends = ['source-over','multiply','screen','overlay'];
const formatNames = ['','ZXI','ZXP1','ZXL2','ZXIL','ZXI legacy','ZXF','ZXRW'];
const stage = $('stage'), view = $('view'), split = $('split');
const ctx = view.getContext('2d',{colorSpace:'display-p3'});
let nextId = 0, sequence = 0, visibilityVersion = 0, mode = 'lossless';
let current, left, right, rect, solo = -1, sourceComposite, showPreview;
let lensPoint = [0,0], compare = true, loupe = false, entering = 0;
const cachedLayers = new Map();
let tileViewport, hdrFrame = 0;

worker.onmessage = ({data}) => {
  const request = pending.get(data.id);
  if (!request) return;
  pending.delete(data.id);
  if (data.error) request.reject(new Error(data.error));
  else request.resolve(data.result);
};

worker.onerror = () => {
  const error = new Error('The local codec worker stopped. Reload ZX Studio to reopen it.');
  for (const request of pending.values()) request.reject(error);
  pending.clear();
  status(error.message, true);
};

function call(type, data = {}, transfer = []) {
  const id = ++nextId;
  return new Promise((resolve,reject) => {
    pending.set(id,{resolve,reject});
    worker.postMessage({id,type,...data},transfer);
  });
}

function bytes(n) {
  if (n < 1024) return n + ' B';
  if (n < 1048576) return (n/1024).toFixed(1) + ' KiB';
  return (n/1048576).toFixed(2) + ' MiB';
}

function status(text, warning = false) {
  $('status').textContent = text;
  $('status').classList.toggle('warning',warning);
}

function cause(error) { status(error.message || String(error), true); }

function canvas(width,height) {
  const result = document.createElement('canvas');
  result.width = width;
  result.height = height;
  return result;
}

function surface(image) {
  if (!image) return null;
  const {width,height,depth,channels,pixels,primaries,alpha} = image;
  const dst = canvas(width,height);
  const colorSpace = primaries ? 'display-p3' : 'srgb';
  const context = dst.getContext('2d',{colorSpace});
  const output = context.createImageData(width,height,{colorSpace});
  const max = depth === 16 ? 65535 : 255;
  const read = depth === 8 ? n => pixels[n] : n => pixels[2*n]+256*pixels[2*n+1];
  for (let o = 0, i = 0; o < output.data.length; o += 4, i += channels) {
    const a = channels === 4 ? read(i+3) : max;
    const scale = alpha === 1 && a > 0 ? 255/a : 255/max;
    for (let c = 0; c < 3; c++) output.data[o+c] = Math.round(read(i+c)*scale);
    output.data[o+3] = Math.round(a*(255/max));
  }
  context.putImageData(output,0,0);
  return dst;
}

function paintChecker(context, x,y,w,h) {
  const size = 10;
  context.fillStyle = '#222f3d';
  context.fillRect(x,y,w,h);
  context.fillStyle = '#2e3e4e';
  for (let yy = 0; yy < h; yy += size) {
    for (let xx = ((yy/size)&1)*size; xx < w; xx += 2*size) {
      context.fillRect(x+xx,y+yy,Math.min(size,w-xx),Math.min(size,h-yy));
    }
  }
}

function paint() {
  const {width,height} = stage.getBoundingClientRect();
  const dpr = window.devicePixelRatio || 1;
  if (view.width !== Math.round(width*dpr) || view.height !== Math.round(height*dpr)) {
    view.width = Math.round(width*dpr);
    view.height = Math.round(height*dpr);
  }
  ctx.setTransform(dpr,0,0,dpr,0,0);
  ctx.clearRect(0,0,width,height);
  $('placeholder').hidden = Boolean(right);
  $('comparison').hidden = !(left && right && compare);
  if (!right) { rect = null; return; }
  const fit = Math.min((width-26)/right.width,(height-26)/right.height);
  const w = Math.max(1, right.width*fit), h = Math.max(1, right.height*fit);
  const x = (width-w)/2, y = (height-h)/2;
  rect = {x,y,w,h};
  const edge = x+w*Number(split.value)/1000;
  $('splitLine').style.left = edge + 'px';
  $('splitLine').style.top = y + 'px';
  $('splitLine').style.bottom = height-y-h + 'px';
  ctx.imageSmoothingEnabled = fit < 1;
  paintChecker(ctx,x,y,w,h);
  ctx.drawImage(right,x,y,w,h);
  if (left && compare) {
    ctx.save();
    ctx.beginPath(); ctx.rect(x,y,edge-x,h); ctx.clip();
    paintChecker(ctx,x,y,w,h);
    ctx.drawImage(left,x,y,w,h);
    ctx.restore();
  }
  if (loupe) paintLens();
}

function paintLens() {
  if (!right) return;
  const x = Math.max(0,Math.min(right.width-1,lensPoint[0]));
  const y = Math.max(0,Math.min(right.height-1,lensPoint[1]));
  const originX = x-18, originY = y-11;
  for (const [id,image] of [['lensA',left || right],['lensB',right]]) {
    const lens = $(id), zoom = lens.getContext('2d');
    paintChecker(zoom,0,0,lens.width,lens.height);
    zoom.imageSmoothingEnabled = false;
    const srcX = Math.max(0,originX), srcY = Math.max(0,originY);
    const w = Math.min(image.width,originX+36)-srcX, h = Math.min(image.height,originY+22)-srcY;
    if (w > 0 && h > 0) zoom.drawImage(image,srcX,srcY,w,h,(srcX-originX)*4,(srcY-originY)*4,w*4,h*4);
    zoom.strokeStyle = '#cdeb8b';
    zoom.lineWidth = 1;
    zoom.strokeRect(72.5,44.5,3,3);
  }
  $('lensCoords').textContent = 'x ' + x + ' · y ' + y + ' · 4×';
}

function pointer(event) {
  if (!rect || !right) return;
  const box = stage.getBoundingClientRect();
  const x = event.clientX-box.left, y = event.clientY-box.top;
  lensPoint = [Math.floor((x-rect.x)/rect.w*right.width),Math.floor((y-rect.y)/rect.h*right.height)];
  $('cursor').textContent = rect.x <= x && x < rect.x+rect.w && rect.y <= y && y < rect.y+rect.h
    ? lensPoint.join(', ') + ' px' : 'Fit';
  if (loupe) paintLens();
  if (stage.hasPointerCapture(event.pointerId) && left && compare) {
    split.value = Math.round(1000*(x-rect.x)/rect.w);
    paint();
  }
}

function labels(a,b) {
  $('leftLabel').textContent = $('lensAName').textContent = a;
  $('rightLabel').textContent = $('lensBName').textContent = b;
}

function setImage(before,after) {
  left = before;
  right = after;
  lensPoint = right ? [Math.floor(right.width/2),Math.floor(right.height/2)] : [0,0];
  $('compare').disabled = !left;
  $('loupe').disabled = !right;
  $('lens').hidden = !loupe || !right;
  paint();
}

function telemetry(result) {
  const {wire,sourceBytes,encodeMs,after,decodeMs,stats} = result;
  const duration = n => n == null ? '—' : n.toFixed(2) + ' ms';
  $('fileSize').textContent = bytes(wire?.length ?? sourceBytes);
  $('fileRatio').textContent = wire
    ? (100*wire.length/sourceBytes).toFixed(1) + '% of input file'
    : 'Opened file size';
  $('sourceSize').textContent = bytes(sourceBytes);
  $('encodeMs').textContent = duration(encodeMs);
  $('decodeMs').textContent = duration(decodeMs ?? after?.ms);
  $('pixelDiff').textContent = stats ? (stats.max
    ? 'max ' + stats.max + ' · ' + stats.psnr.toFixed(2) + ' dB' : '0 components') : '—';
}

function readyControls(result) {
  $('download').disabled = !result?.wire;
  const readOnly=Boolean(result?.doc || result?.hdr || result?.raw);
  for (const button of modes) button.disabled = readOnly;
  $('modeNote').hidden = !readOnly && !result?.adapted;
  $('modeNote').textContent = readOnly ? 'Open a PNG, JPEG, ZXI or ZX-Photo image to encode.' :
    'High quality uses RGB8. Transparent areas are composited over white.';
}

function layerCanvas(doc, thumbnail) {
  const dst = canvas(doc.width,doc.height);
  if (thumbnail) dst.getContext('2d').drawImage(thumbnail,0,0,doc.width,doc.height);
  return dst;
}

function layerRows() {
  const list = $('layers');
  list.replaceChildren();
  const rows = current.doc.rows;
  // The file stores the stack bottom-up. The list shows its top first.
  for (let i = rows.length-1; i >= 0; i--) {
    const entry = rows[i], row = document.createElement('div');
    row.className = 'layer';
    const eye = document.createElement('button'), layerName = document.createElement('span');
    const only = document.createElement('button');
    eye.type = only.type = 'button';
    eye.className = 'tool layer-eye';
    only.className = 'tool';
    layerName.className = 'layer-name';
    layerName.textContent = layerName.title = entry.name;
    only.textContent = 'Solo';
    only.setAttribute('aria-label','Solo ' + entry.name);
    eye.disabled = Boolean(current.doc.editTree);
    if (!eye.disabled) eye.onclick = () => {
      entry.visible = Number(!entry.visible);
      showPreview = false; solo = -1;
      refreshLayers();
    };
    only.onclick = () => {
      solo = solo === i ? -1 : i;
      showPreview = false;
      if (solo >= 0) {
        compare = false;
        $('compare').setAttribute('aria-pressed',false);
      }
      refreshLayers();
    };
    row.dataset.layer = i;
    row.append(eye,layerName,only);
    list.append(row);
  }
}

function syncLayers(doc) {
  for (const row of $('layers').children) {
    const i = Number(row.dataset.layer), entry = doc.rows[i];
    const eye = row.firstElementChild, only = row.lastElementChild;
    eye.textContent = entry.visible ? '◉' : '○';
    eye.setAttribute('aria-label',(entry.visible ? 'Hide ' : 'Show ') + entry.name);
    eye.setAttribute('aria-pressed',Boolean(entry.visible));
    only.setAttribute('aria-pressed',i === solo);
  }
}

async function composite(doc,single,serial,expected,select) {
  const canvas = layerCanvas(doc), target = canvas.getContext('2d');
  let ms = 0;
  for (let i = 0; i < doc.rows.length; i++) {
    const layer = doc.rows[i];
    if (!select(i,layer)) continue;
    if (sequence !== serial || visibilityVersion !== expected) return null;
    if (!cachedLayers.has(i)) {
      let result = await call('layer',{index:i});
      if (sequence !== serial || visibilityVersion !== expected) return null;
      ms += result.ms;
      cachedLayers.set(i,surface(result));
    }
    target.globalAlpha = single ? 1 : layer.opacity/65535;
    target.globalCompositeOperation = single ? 'source-over' : blends[layer.blend];
    target.drawImage(cachedLayers.get(i),layer.x,layer.y);
  }
  return {canvas,ms};
}

function layerStatus(doc) {
  return solo>=0 ? 'Showing '+doc.rows[solo].name+' at its original position.' :
    showPreview ? (doc.hasPreview ? 'Showing the file’s embedded preview.' : 'Showing the original layer visibility.') :
    'Showing enabled layers. Use Solo to inspect one layer.';
}

function tileHint(doc) {
  return doc.editTree ? 'Use Solo to inspect a layer or zoom into the saved composite.' :
    'Toggle layers or inspect a full-resolution region.';
}

async function tiledView(serial, expected, result) {
  const doc=result.doc;
  const after=await call('view',{preview:showPreview,solo,visible:doc.rows.map(r=>r.visible),viewport:tileViewport});
  if (serial!==sequence || expected!==visibilityVersion) return;
  setImage(null,surface(after));
  telemetry({...result,decodeMs:after.ms});
  $('rangeRead').textContent=bytes(after.rangeBytes)+' read · '+after.tilesRead+' tiles · level '+after.viewport.level;
  status(layerStatus(doc));
}

async function refreshHdr() {
  const serial=sequence, step=++visibilityVersion, result=current;
  const ev=Number($('exposure').value);
  $('evValue').textContent=(ev>0?'+':'')+ev.toFixed(1)+' EV';
  try {
    const after=await call('hdr',{aov:$('aov').selectedIndex,ev});
    if (serial!==sequence || step!==visibilityVersion) return;
    setImage(null,surface(after));
    telemetry({...result,after});
    $('exposure').disabled=after.kind!=='color';
    $('viewHint').textContent=after.kind==='color'?'Exposure is applied to the preview.':'Showing '+after.aov+' channel data.';
    status(after.width===result.hdr.width && after.height===result.hdr.height
      ? 'Showing '+after.aov+'.' : 'Showing '+after.aov+' in the top-left preview region.');
  } catch (error) { if (serial===sequence && step===visibilityVersion) cause(error); }
}

async function refreshLayers() {
  const serial = sequence, expected = ++visibilityVersion, result = current;
  const doc = result.doc;
  if (doc.editTree) showPreview = solo < 0;
  syncLayers(doc);
  $('preview').setAttribute('aria-pressed',showPreview);
  try {
    if (doc.v2) { await tiledView(serial,expected,result); return; }
    let shown = showPreview ? sourceComposite : null, extraMs = 0;
    if (!sourceComposite) {
      const first = await composite(doc,false,serial,expected,(_,layer) => layer.original);
      if (!first || serial !== sequence || expected !== visibilityVersion) return;
      sourceComposite = first.canvas;
      extraMs = first.ms;
      if (showPreview) shown = sourceComposite;
    }
    if (!shown) {
      const next = await composite(doc,solo >= 0,serial,expected,(i,layer) => solo >= 0 ? i === solo : layer.visible);
      if (!next || serial !== sequence || expected !== visibilityVersion) return;
      shown = next.canvas;
      extraMs += next.ms;
    }
    labels(doc.hasPreview ? 'File preview' : 'Default stack',solo >= 0 ? 'Solo layer' : 'Visible layers');
    setImage(showPreview ? null : sourceComposite,shown);
    telemetry({...result,decodeMs:result.decodeMs+extraMs});
    status(layerStatus(doc));
  } catch (error) {
    if (serial === sequence && expected === visibilityVersion) cause(error);
  }
}

function display(result) {
  current = result;
  readyControls(result);
  telemetry(result);
  $('fileName').textContent = result.name;
  const image = result.doc || result.after;
  $('layerPanel').hidden = !result.doc;
  $('hdrPanel').hidden = !result.hdr;
  $('tileTools').hidden = !result.doc?.v2;
  $('rangeRead').hidden = !result.doc?.v2;
  $('tileZoom').setAttribute('aria-pressed',false);
  tileViewport=undefined;
  split.value=500;
  if (result.raw) {
    const r=result.raw;
    $('fileDetail').textContent=r.sensorWidth+' × '+r.sensorHeight+' · ZXRW v'+r.version+' · orientation '+r.orientation;
    setImage(null,surface(result.after));
    $('viewHint').textContent=r.preview ? image.width+' × '+image.height+' · Half-size sRGB preview' : 'Sensor data remains available in the desktop tool.';
    status(r.preview ? 'Showing the oriented RAW preview.' : 'This RAW has no supported Bayer color calibration. Open it in the desktop RAW tool.',!r.preview);
    return;
  }
  if (result.hdr) {
    const h=result.hdr;
    $('fileDetail').textContent=h.width+' × '+h.height+' · '+result.signature+' · '+h.channels.length+' channels';
    $('aov').replaceChildren(...h.aovs.map(a=>new Option(a.name,a.name)));
    $('exposure').value=0;
    $('evValue').textContent='0.0 EV';
    $('exposure').disabled=image.kind!=='color';
    $('viewHint').textContent=image.kind==='color'?'Exposure is applied to the preview.':'Showing '+image.aov+' channel data.';
    setImage(null,surface(image));
    status('Showing '+image.aov+'.');
    return;
  }
  $('fileDetail').textContent = image.width+' × '+image.height+' · '+image.depth+'-bit · '+
    (result.doc ? result.doc.rows.length+' layers · ZXIL'+(result.doc.v2?' v2':' v1')+
      (result.doc.iccBytes?' · ICC '+result.doc.iccBytes+' B':'') : formatNames[image.format]);
  if (result.doc) {
    cachedLayers.clear();
    solo = -1; showPreview = true;
    for (const entry of result.doc.rows) entry.original = entry.visible;
    layerRows();
    if (result.doc.v2) {
      $('rangeRead').textContent=bytes(result.rangeBytes)+' read · '+result.after.tilesRead+' tiles · level '+result.after.viewport.level;
      $('viewHint').textContent=tileHint(result.doc);
      setImage(null,surface(result.after));
      syncLayers(result.doc);
      $('preview').setAttribute('aria-pressed',true);
      status(layerStatus(result.doc));
      return;
    }
    sourceComposite = result.after ? layerCanvas(result.doc,surface(result.after)) : null;
    $('viewHint').textContent = 'Use the layer list to change visibility or solo a layer.';
    setImage(null,sourceComposite);
    void refreshLayers();
  } else {
    labels(result.before ? 'Input' : 'Decoded','Decoded');
    setImage(surface(result.before),surface(result.after));
    $('viewHint').textContent = result.before ? 'Drag the divider or use the arrow keys.' : 'Select an output format to encode this image.';
    status(result.before
      ? 'Drag another image anywhere to begin again. Files stay in your browser.'
      : 'File decoded locally. Choose an output format to re-encode.');
  }
}

async function open(file, serial = ++sequence) {
  const name = file.name;
  try {
    $('download').disabled = true;
    for (const button of modes) button.disabled = true;
    status('Opening ' + name + '…');
    const result = await call('open',{file,mode});
    if (serial === sequence) display(result);
  } catch (error) {
    if (serial === sequence) {
      readyControls(current);
      cause(error);
    }
  }
}

async function sample(name) {
  const serial = ++sequence;
  try {
    const response = await fetch('./samples/' + encodeURIComponent(name));
    if (!response.ok) throw new Error('The bundled example could not be opened.');
    const blob = await response.blob();
    if (serial === sequence) await open(new File([blob],name),serial);
  } catch (error) { if (serial === sequence) cause(error); }
}

for (const button of modes) button.onclick = async () => {
  mode = button.dataset.mode;
  for (const option of modes) option.setAttribute('aria-pressed',option === button);
  if (!current || current.doc || current.hdr || current.raw) return;
  const serial = ++sequence;
  $('download').disabled = true;
  status('Encoding ' + (mode === 'photo' ? 'ZX Photo' : 'ZXI') + ' locally…');
  try {
    const result = await call('encode',{mode});
    if (serial === sequence) display(result);
  } catch (error) { if (serial === sequence) cause(error); }
};

$('preview').onclick = () => {
  solo = -1;
  showPreview = true;
  refreshLayers();
};
$('aov').onchange=refreshHdr;
$('exposure').oninput=()=>{
  cancelAnimationFrame(hdrFrame);
  hdrFrame=requestAnimationFrame(()=>{if (current?.hdr) void refreshHdr();});
};
function selectTileRegion(cx,cy) {
  const {width,height}=current.doc;
  const w=Math.min(1024,width), h=Math.min(768,height);
  tileViewport={x:Math.max(0,Math.min(width-w,Math.round(cx-w/2))),
    y:Math.max(0,Math.min(height-h,Math.round(cy-h/2))),w,h,level:0};
  showPreview=false;
  $('tileZoom').setAttribute('aria-pressed',true);
  $('viewHint').textContent='Full-resolution region. Use the arrow keys to pan.';
  void refreshLayers();
}
$('tileZoom').onclick=()=>{
  const {width,height}=current.doc;
  if (tileViewport) {
    tileViewport=undefined;
    $('tileZoom').setAttribute('aria-pressed',false);
    $('viewHint').textContent=tileHint(current.doc);
    void refreshLayers();
  } else selectTileRegion(width/2,height/2);
};
stage.addEventListener('click',event=>{
  if (!current?.doc?.v2 || tileViewport || !rect) return;
  const box=stage.getBoundingClientRect();
  const x=(event.clientX-box.left-rect.x)/rect.w, y=(event.clientY-box.top-rect.y)/rect.h;
  if (x>=0 && x<1 && y>=0 && y<1) selectTileRegion(x*current.doc.width,y*current.doc.height);
});
$('tileZoom').onkeydown=event=>{
  if (!tileViewport) return;
  const shifts={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]};
  const shift=shifts[event.key];
  if (!shift) return;
  event.preventDefault();
  const {x,y,w,h}=tileViewport;
  selectTileRegion(x+w/2+shift[0]*w/2,y+h/2+shift[1]*h/2);
};
$('pick').onclick = () => $('file').click();
$('file').onchange = event => {
  const file = event.target.files[0];
  if (file) void open(file);
  event.target.value = '';
};
$('download').onclick = () => {
  if (!current?.wire) return;
  const link = document.createElement('a');
  const url = URL.createObjectURL(new Blob([current.wire],{type:'application/octet-stream'}));
  link.href = url;
  link.download = current.name.replace(/\.[^.]+$/,'') + (current.after.format === 1 ? '.zxi' : '.zx');
  link.click();
  setTimeout(() => URL.revokeObjectURL(url),1000);
};
$('compare').onclick = () => {
  compare = !compare;
  $('compare').setAttribute('aria-pressed',compare);
  paint();
};
$('loupe').onclick = () => {
  loupe = !loupe;
  $('loupe').setAttribute('aria-pressed',loupe);
  $('lens').hidden = !loupe;
  if (loupe) paintLens();
};
split.oninput = paint;
stage.onpointerdown = event => {
  if (!left || !compare || event.button !== 0) return;
  stage.setPointerCapture(event.pointerId);
  split.focus({preventScroll:true});
  pointer(event);
};
stage.onpointermove = pointer;
stage.onpointerleave = () => { $('cursor').textContent = 'Fit'; };
document.addEventListener('dragenter', event => {
  if (!event.dataTransfer.types.includes('Files')) return;
  event.preventDefault();
  entering++;
  $('dropMask').hidden = false;
});
document.addEventListener('dragover', event => {
  if (!event.dataTransfer.types.includes('Files')) return;
  event.preventDefault();
  event.dataTransfer.dropEffect = 'copy';
});
document.addEventListener('dragleave', () => {
  entering = Math.max(0,entering-1);
  if (!entering) $('dropMask').hidden = true;
});
document.addEventListener('drop', event => {
  event.preventDefault();
  entering = 0;
  $('dropMask').hidden = true;
  if (event.dataTransfer.files[0]) void open(event.dataTransfer.files[0]);
});
for (const button of document.querySelectorAll('.sample')) button.onclick = () => sample(button.dataset.sample);
new ResizeObserver(paint).observe(stage);
call('boot').then(({bytes:loaded}) => {
  $('engine').textContent = 'WebAssembly ready · ' + bytes(loaded);
  $('engine').classList.add('ready');
  if (!sequence) void sample('layer-study.zxil');
}).catch(cause);

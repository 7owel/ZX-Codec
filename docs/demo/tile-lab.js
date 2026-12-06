import {readView, tileStudy} from './tile-lab-client.js';

const copy = {
  en:{name:'Fjord Study', description:'An original relief map, stored as a ZXIL v2 image pyramid.',
    map:'Whole image', overview:'Overview', tiles:'Tiles decoded', payload:'Tile data read',
    full:'Full-size RGB8 pixels', share:'of the full uncompressed image', grid:'Tile grid', fit:'Fit',
    zoomIn:'Zoom in', zoomOut:'Zoom out', download:'Download sample', loading:'Reading sample tiles…',
    error:'Could not read the sample tiles. Reload this page to try again.',
    pan:'Drag or use the arrow keys to pan. Use + or − to zoom.',
    place:'Choose a position on the whole-image overview', image:'Decoded ZXIL viewport',
    account:'Counts the compressed payloads read for this view. The index and overview load separately. Your browser may reuse cached responses.',
    index:'Index', hit:'Decoded tiles', skip:'Untouched tiles', level:'Level', bytes:'B'},
  zh:{name:'峡湾地形图', description:'原创地形图，以 ZXIL v2 多分辨率瓦片存储。',
    map:'全图定位', overview:'缩略全图', tiles:'已解码瓦片', payload:'读取的瓦片数据',
    full:'原尺寸 RGB8 像素', share:'占整幅未压缩图像', grid:'瓦片网格', fit:'全图',
    zoomIn:'放大', zoomOut:'缩小', download:'下载样图', loading:'正在读取样图瓦片…',
    error:'样图瓦片读取失败。可刷新页面重试。',
    pan:'拖动或用方向键平移，按 + 或 − 缩放。',
    place:'在全图上选择视窗位置', image:'已解码的 ZXIL 视窗',
    account:'计数取本次视窗读取的压缩瓦片。索引和缩略全图单独加载，浏览器可复用缓存。',
    index:'索引', hit:'已解码瓦片', skip:'未读取瓦片', level:'层级', bytes:'字节'}
};
const sessions = new WeakMap();
const steps = [{level:2,w:2048}, {level:1,w:1024}, {level:0,w:640}, {level:0,w:384}, {level:0,w:256}];

function showImage(canvas, {width,height,pixels}) {
  canvas.width = width;
  canvas.height = height;
  canvas.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(pixels.buffer,
    pixels.byteOffset, pixels.byteLength),width,height),0,0);
}

export async function mountTiles(host, lang) {
  sessions.get(host)?.dispose();
  let disposed = false, resize;
  const session = {dispose:() => { disposed = true; resize?.disconnect(); }};
  sessions.set(host, session);
  const t = copy[lang] ?? copy.en;
  const number = new Intl.NumberFormat(lang === 'zh' ? 'zh-CN' : 'en');
  const percent = new Intl.NumberFormat(lang === 'zh' ? 'zh-CN' : 'en', {style:'percent', maximumFractionDigits:2});
  const bytes = n => `${number.format(n)} ${t.bytes}`;
  host.classList.add('zx-lab');
  host.innerHTML = `
    <div class="lab-tiles">
      <div class="lab-tile-main">
        <div class="lab-title"><strong>${t.name}</strong><span>${t.description}</span></div>
        <div class="lab-viewport" tabindex="0" role="group" aria-label="${t.image}" aria-describedby="lab-pan-tip">
          <canvas class="lab-view-image" aria-hidden="true"></canvas>
          <canvas class="lab-view-grid" aria-hidden="true"></canvas>
          <output class="lab-view-coordinate" aria-live="off"></output>
          <div class="lab-view-status" role="status">${t.loading}</div>
        </div>
        <div class="lab-bar">
          <div class="lab-controls">
            <button class="lab-button lab-icon lab-minus" disabled aria-label="${t.zoomOut}">−</button>
            <output class="lab-zoom" aria-live="off">—</output>
            <button class="lab-button lab-icon lab-plus" disabled aria-label="${t.zoomIn}">+</button>
            <button class="lab-button lab-fit" disabled>${t.fit}</button>
            <button class="lab-button lab-grid" aria-pressed="true" disabled>${t.grid}</button>
          </div>
          <a class="lab-button lab-download" href="./samples/fjord-study.zxil" download>${t.download}</a>
        </div>
        <p class="lab-help" id="lab-pan-tip">${t.pan}</p>
      </div>
      <aside class="lab-tile-data">
        <div class="lab-title"><strong>${t.map}</strong><output class="lab-size">—</output></div>
        <button class="lab-map" aria-label="${t.place}" disabled>
          <canvas class="lab-map-image" aria-hidden="true"></canvas>
          <canvas class="lab-map-tiles" aria-hidden="true"></canvas>
          <span class="lab-map-window" aria-hidden="true"></span>
        </button>
        <div class="lab-map-key"><span>${t.hit}</span><span>${t.skip}</span></div>
        <div class="lab-data" aria-live="polite">
          <output class="lab-share">—</output><span class="lab-share-label">${t.share}</span>
          <dl>
            <div><dt>${t.payload}</dt><dd class="lab-payload">—</dd></div>
            <div><dt>${t.tiles}</dt><dd class="lab-tile-count">—</dd></div>
            <div><dt>${t.full}</dt><dd class="lab-full">—</dd></div>
          </dl>
        </div>
        <p class="lab-help">${t.account}</p>
        <p class="lab-help lab-setup"></p>
      </aside>
    </div>`;
  const get = name => host.querySelector(`.lab-${name}`);
  const stage = get('viewport');
  const canvas = get('view-image');
  const grid = get('view-grid');
  const map = get('map');
  const status = get('view-status');

  let info;
  try {
    info = await tileStudy();
  } catch (error) {
    if (!disposed) status.textContent = t.error;
    return session;
  }
  if (disposed) return session;
  showImage(get('map-image'), info.overview);
  get('size').textContent = `${info.width} × ${info.height}`;
  get('full').textContent = bytes(info.rawBytes);
  get('setup').textContent = `${t.index} ${bytes(info.metadataBytes)} · ${t.overview} ${bytes(info.overviewBytes)}`;
  for (const control of [map,get('minus'),get('plus'),get('fit'),get('grid')]) control.disabled = false;

  let step = 1;
  let cx = info.width * .42, cy = info.height * .4;
  let gridVisible = true, drag, mapDrag, shown, waiting, processing, lastRequested;
  const clamp = (value, low, high) => Math.max(low,Math.min(value,high));
  function viewport() {
    const {level,w} = steps[step];
    const h = w*info.height/info.width;
    return {level,w,h,x:clamp(Math.round(cx-w/2),0,info.width-w),
      y:clamp(Math.round(cy-h/2),0,info.height-h)};
  }
  function updateGeometry(view) {
    const {x,y,w,h,level} = view;
    const window = get('map-window');
    window.style.cssText = `left:${100*x/info.width}%;top:${100*y/info.height}%;width:${100*w/info.width}%;height:${100*h/info.height}%`;
    get('view-coordinate').textContent = `x ${x} · y ${y} · ${w} × ${h}`;
    get('zoom').textContent = `${t.level} ${level} · ${number.format(info.width/w)}×`;
    get('minus').disabled = step === 0;
    get('plus').disabled = step === steps.length-1;
  }
  function drawGrid(view, picture) {
    grid.width = stage.clientWidth || 640;
    grid.height = stage.clientHeight || 480;
    grid.hidden = !gridVisible;
    if (!gridVisible) return;
    const ctx = grid.getContext('2d');
    const span = info.tile * 2**view.level;
    ctx.lineWidth = 1.5;
    ctx.font = '600 11px monospace';
    for (const {col,row} of picture.tiles) {
      const left = (col*span-view.x)*grid.width/view.w;
      const top = (row*span-view.y)*grid.height/view.h;
      const right = (Math.min((col+1)*span,info.width)-view.x)*grid.width/view.w;
      const bottom = (Math.min((row+1)*span,info.height)-view.y)*grid.height/view.h;
      ctx.strokeStyle = '#CDEB8BCC';
      ctx.strokeRect(left,top,right-left,bottom-top);
      const x = Math.max(1,left+2), y = Math.max(1,top+2);
      if (right-x < 32 || bottom-y < 18) continue;
      ctx.fillStyle = '#0D1117E8';
      ctx.fillRect(x,y,32,17);
      ctx.fillStyle = '#E6F0D2';
      ctx.fillText(`${col},${row}`,x+5,y+12);
    }
  }
  function drawMap(view,picture) {
    const overlay = get('map-tiles');
    overlay.width = info.overview.width;
    overlay.height = info.overview.height;
    const ctx = overlay.getContext('2d');
    const {nx,ny} = info.mips[view.level];
    const span = info.tile * 2**view.level;
    const hits = new Set(picture.tiles.map(({col,row}) => row*nx+col));
    const sx = overlay.width/info.width, sy = overlay.height/info.height;
    for (let row = 0; row < ny; row++) {
      for (let col = 0; col < nx; col++) {
        const x = col*span, y = row*span;
        const w = Math.min(span,info.width-x)*sx, h = Math.min(span,info.height-y)*sy;
        const hit = hits.has(row*nx+col);
        ctx.fillStyle = hit ? '#cdeb8b22' : '#0d1117b0';
        ctx.fillRect(x*sx,y*sy,w,h);
        ctx.strokeStyle = hit ? '#cdeb8bc9' : '#6e7e8d84';
        ctx.lineWidth = hit ? 2 : 1;
        ctx.strokeRect(x*sx+1,y*sy+1,w-2,h-2);
      }
    }
  }
  function offsetImage(view) {
    if (!shown || shown.view.w !== view.w || !(drag || mapDrag)) {
      canvas.style.transform = grid.style.transform = '';
      return;
    }
    const dx = (shown.view.x-view.x)*100/view.w;
    const dy = (shown.view.y-view.y)*100/view.h;
    canvas.style.transform = grid.style.transform = `translate(${dx}%,${dy}%)`;
  }
  async function processViews() {
    stage.setAttribute('aria-busy','true');
    while (waiting && !disposed) {
      const view = waiting;
      waiting = undefined;
      try {
        const picture = await readView(view);
        if (disposed) break;
        showImage(canvas,picture);
        shown = {view,picture};
        offsetImage(viewport());
        drawGrid(view,picture);
        drawMap(view,picture);
        status.hidden = true;
        get('share').textContent = percent.format(picture.rangeBytes/info.rawBytes);
        get('payload').textContent = bytes(picture.rangeBytes);
        const {nx,ny} = info.mips[view.level];
        get('tile-count').textContent = `${picture.tilesRead} / ${nx*ny}`;
      } catch (error) {
        if (disposed || waiting) continue;
        lastRequested = undefined;
        status.textContent = t.error;
        status.hidden = false;
      }
    }
    if (!disposed) stage.setAttribute('aria-busy','false');
  }
  function paint() {
    const view = viewport();
    updateGeometry(view);
    offsetImage(view);
    if (lastRequested && lastRequested.level === view.level && lastRequested.x === view.x &&
        lastRequested.y === view.y && lastRequested.w === view.w) return processing;
    lastRequested = waiting = view;
    processing ??= processViews().finally(() => { processing = undefined; });
    return processing;
  }
  function zoom(delta) {
    const next = clamp(step+delta,0,steps.length-1);
    if (next !== step) {
      step = next;
      void paint();
    }
  }
  get('minus').onclick = () => zoom(-1);
  get('plus').onclick = () => zoom(1);
  get('fit').onclick = () => zoom(-step);
  get('grid').onclick = ({currentTarget}) => {
    gridVisible = !gridVisible;
    currentTarget.setAttribute('aria-pressed',String(gridVisible));
    if (shown) drawGrid(shown.view,shown.picture);
  };
  function moveMap(event) {
    if (step === 0) step = 1;
    const rect = map.getBoundingClientRect();
    const {w,h} = viewport();
    cx = clamp((event.clientX-rect.left)*info.width/rect.width-mapDrag.dx,w/2,info.width-w/2);
    cy = clamp((event.clientY-rect.top)*info.height/rect.height-mapDrag.dy,h/2,info.height-h/2);
    void paint();
  }
  map.onpointerdown = event => {
    if (mapDrag || event.button !== 0) return;
    map.setPointerCapture(event.pointerId);
    const rect = map.getBoundingClientRect();
    const x = (event.clientX-rect.left)*info.width/rect.width;
    const y = (event.clientY-rect.top)*info.height/rect.height;
    const view = viewport();
    const inside = step !== 0 && x >= view.x && x <= view.x+view.w && y >= view.y && y <= view.y+view.h;
    mapDrag = {id:event.pointerId,dx:inside ? x-(view.x+view.w/2) : 0,dy:inside ? y-(view.y+view.h/2) : 0};
    map.classList.add('lab-dragging');
    moveMap(event);
  };
  map.onpointermove = event => { if (mapDrag?.id === event.pointerId) moveMap(event); };
  map.onpointerup = map.onpointercancel = map.onlostpointercapture = event => {
    if (mapDrag?.id !== event.pointerId) return;
    mapDrag = undefined;
    map.classList.remove('lab-dragging');
    void paint();
  };
  map.onclick = event => {
    if (event.detail) return;
    if (step === 0) step = 1;
    cx = info.width/2;
    cy = info.height/2;
    void paint();
  };
  stage.onkeydown = event => {
    const {key} = event;
    if (['+','=','-','−','Home'].includes(key)) {
      event.preventDefault();
      zoom(key === 'Home' ? -step : key === '-' || key === '−' ? -1 : 1);
      return;
    }
    if (!['ArrowLeft','ArrowRight','ArrowUp','ArrowDown'].includes(key)) return;
    event.preventDefault();
    const {w,h} = viewport();
    cx += (Number(key === 'ArrowRight')-Number(key === 'ArrowLeft'))*w/8;
    cy += (Number(key === 'ArrowDown')-Number(key === 'ArrowUp'))*h/8;
    void paint();
  };
  stage.onpointerdown = event => {
    if (drag || event.button !== 0 || !shown || step === 0) return;
    stage.setPointerCapture(event.pointerId);
    drag = {id:event.pointerId, x:event.clientX, y:event.clientY, cx, cy, view:viewport(),
      width:stage.clientWidth, height:stage.clientHeight};
    stage.classList.add('lab-dragging');
  };
  stage.onpointermove = event => {
    if (drag?.id !== event.pointerId) return;
    cx = clamp(drag.cx + (drag.x-event.clientX)*drag.view.w/drag.width,drag.view.w/2,info.width-drag.view.w/2);
    cy = clamp(drag.cy + (drag.y-event.clientY)*drag.view.h/drag.height,drag.view.h/2,info.height-drag.view.h/2);
    void paint();
  };
  const stopDrag = event => {
    if (drag?.id !== event.pointerId) return;
    drag = null;
    stage.classList.remove('lab-dragging');
    void paint();
  };
  stage.onpointerup = stage.onpointercancel = stage.onlostpointercapture = stopDrag;
  stage.addEventListener('wheel', event => {
    if (!event.ctrlKey && !event.metaKey) return;
    event.preventDefault();
    zoom(event.deltaY < 0 ? 1 : -1);
  }, {passive:false});
  resize = new ResizeObserver(() => { if (shown) drawGrid(shown.view,shown.picture); });
  resize.observe(stage);
  await paint();
  return session;
}

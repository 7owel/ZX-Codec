import {readPatch} from './tile-lab-client.js';

const copy = {
  en:{input:'Decoded RGB8', diff:'Signed residual', restored:'Reconstructed RGB8', band:'Inspect plane',
    sample:'Sample area', shores:'Fjord shore', ridges:'Mountain relief', show:'View',
    showInput:'Original', showResidual:'Residual heatmap',
    loading:'Decoding the tile…', error:'Could not decode the sample tile. Reload this page to try again.',
    pick:'Select a pixel with the pointer or arrow keys.', compare:'Pixels with an RGB mismatch',
    select:'Original image. Click a pixel or use the arrow keys to inspect it.',
    inputLabel:'Decoded original tile', heatLabel:'Signed residual heatmap', restoredLabel:'Reconstructed tile',
    plane:'Plane value', prediction:'Prediction (L + U − UL)', residual:'Residual', zigzag:'ZigZag byte',
    inputValue:'Original RGB', outputValue:'Restored RGB', pixel:'Pixel',
    method:'ZXIL v2 · tile mode 9',
    explanation:'Subtract green from red and blue. Predict each plane value from the left, upper and upper-left neighbors. Store the signed difference as a ZigZag byte. The inverse uses only those bytes, with arithmetic wrapping at 256.',
    scale:'Large differences saturate at ±8.'},
  zh:{input:'解码后的 RGB8', diff:'有符号残差', restored:'还原后的 RGB8', band:'查看通道',
    sample:'样图区域', shores:'峡湾岸线', ridges:'山脊纹理', show:'画面',
    showInput:'原图', showResidual:'残差热图',
    loading:'正在解码瓦片…', error:'样图瓦片解码失败。可刷新页面重试。',
    pick:'点击像素或用方向键逐点查看。', compare:'RGB 值不一致的像素',
    select:'原始图像。点击像素或用方向键逐点查看。',
    inputLabel:'原始解码瓦片', heatLabel:'有符号残差热图', restoredLabel:'还原瓦片',
    plane:'通道值', prediction:'预测值（左 + 上 − 左上）', residual:'残差', zigzag:'折返映射字节',
    inputValue:'原始 RGB', outputValue:'还原 RGB', pixel:'像素',
    method:'ZXIL v2 · 瓦片模式 9',
    explanation:'红、蓝分别减去绿色。根据左、上、左上三个邻点预测各通道，把有符号差值映射为一个折返字节。逆运算只用这些字节，所有计算按 256 取模。',
    scale:'热图颜色在 ±8 饱和。'}
};
const patches = [{col:2,row:2}, {col:1,row:4}];
const sessions = new WeakMap();
const signed = value => ((value + 128) & 255) - 128;
const toZigZag = value => (value << 1) ^ (value >> 31);
const fromZigZag = value => (value >> 1) ^ -(value & 1);

function predict(values, c, x, y, width, stride) {
  const i = y * width + x + c * stride;
  const left = x ? values[i - 1] : 0;
  const up = y ? values[i - width] : 0;
  const diagonal = x && y ? values[i - width - 1] : 0;
  return (left + up - diagonal) & 255;
}

// Port of the RGB8 mode-9 lifting path from the ZXIL tile codec. Subtracting
// the upper row, then the previous column, gives this same local prediction.
export function analyzeGradientTile({width,height,channels,depth,pixels,mode}) {
  if (channels !== 3 || depth !== 8 || mode !== 9 || pixels.length !== width * height * 3)
    throw new Error('Expected an RGB8 tile using mode 9.');
  const n = width * height;
  const planes = new Uint8Array(3 * n);
  const bytes = new Uint8Array(3 * n);
  const restored = new Uint8Array(3 * n);
  const rgb = new Uint8Array(3 * n);
  for (let i = 0; i < n; i++) {
    const r = pixels[i*3], g = pixels[i*3+1], b = pixels[i*3+2];
    planes[i] = (r - g) & 255;
    planes[i+n] = g;
    planes[i+2*n] = (b - g) & 255;
  }
  for (let c = 0; c < 3; c++) {
    for (let y = 0; y < height; y++) {
      for (let x = 0; x < width; x++) {
        const i = c * n + y * width + x;
        bytes[i] = toZigZag(signed(planes[i]-predict(planes,c,x,y,width,n)));
      }
    }
  }
  for (let c = 0; c < 3; c++) {
    for (let y = 0; y < height; y++) {
      for (let x = 0; x < width; x++) {
        const i = c * n + y * width + x;
        restored[i] = (predict(restored,c,x,y,width,n)+fromZigZag(bytes[i])) & 255;
      }
    }
  }
  let mismatch = 0;
  for (let i = 0; i < n; i++) {
    const g = restored[i+n];
    const r = (restored[i]+g) & 255;
    const b = (restored[i+2*n]+g) & 255;
    rgb[i*3] = r;
    rgb[i*3+1] = g;
    rgb[i*3+2] = b;
    if (r !== pixels[i*3] || g !== pixels[i*3+1] || b !== pixels[i*3+2]) mismatch++;
  }
  return {planes,bytes,rgb,mismatch};
}

function paint(canvas, width, height, colors) {
  canvas.width = width;
  canvas.height = height;
  const ctx = canvas.getContext('2d');
  const image = ctx.createImageData(width,height);
  const rgba = image.data;
  for (let i = 0, j = 0; i < rgba.length; i += 4, j += 3) {
    rgba[i] = colors[j];
    rgba[i+1] = colors[j+1];
    rgba[i+2] = colors[j+2];
    rgba[i+3] = 255;
  }
  ctx.putImageData(image,0,0);
}

function heat(bytes, plane, count) {
  const rgb = new Uint8ClampedArray(count * 3);
  const neutral = [18,30,42], negative = [84,169,220], positive = [239,192,112];
  for (let i = 0; i < count; i++) {
    const value = fromZigZag(bytes[plane*count+i]);
    const color = value < 0 ? negative : positive;
    const amount = (Math.min(Math.abs(value)/8,1)) ** .7;
    for (let c = 0; c < 3; c++) rgb[i*3+c] = neutral[c] + amount*(color[c]-neutral[c]);
  }
  return rgb;
}

export async function mountResidual(host, lang) {
  sessions.get(host)?.dispose();
  let disposed = false;
  const session = {dispose:() => { disposed = true; }};
  sessions.set(host,session);
  const t = copy[lang] ?? copy.en;
  const number = new Intl.NumberFormat(lang === 'zh' ? 'zh-CN' : 'en');
  host.classList.add('zx-lab');
  host.innerHTML = `
    <section class="lab-residual">
      <div class="lab-residual-bar">
        <label class="lab-select">${t.sample}<select disabled class="lab-patch-choice"><option value="0">${t.shores}</option><option value="1">${t.ridges}</option></select></label>
        <div class="lab-channel-group" role="group" aria-label="${t.show}">
          <button class="lab-button" disabled data-residual-view="input" aria-pressed="false">${t.showInput}</button>
          <button class="lab-button" disabled data-residual-view="diff" aria-pressed="true">${t.showResidual}</button>
        </div>
        <div class="lab-channel-group" role="group" aria-label="${t.band}">
          <span aria-hidden="true">${t.band}</span>
          <button class="lab-button" disabled data-plane="0" aria-pressed="false">R−G</button>
          <button class="lab-button" disabled data-plane="1" aria-pressed="true">G</button>
          <button class="lab-button" disabled data-plane="2" aria-pressed="false">B−G</button>
        </div>
      </div>
      <div class="lab-residual-flow">
        ${[[t.diff,t.heatLabel],[t.restored,t.restoredLabel]].map(([title,label],i) => `
        <figure class="lab-residual-card">
          <figcaption>${title}</figcaption>
          <div class="lab-pixel-stage" ${i === 0 ? `tabindex="0" role="group" aria-label="${t.select}"` : ''}>
            <canvas class="lab-pixel-image" role="img" aria-label="${label}"></canvas><span class="lab-crosshair" aria-hidden="true"></span>
          </div>
        </figure>`).join('')}
      </div>
      <p class="lab-residual-compression"></p>
      <div class="lab-residual-key">
        <p class="lab-help">${t.pick}</p>
        <div class="lab-heat-key" aria-label="${t.scale}"><span>≤ −8</span><i aria-hidden="true"></i><span>0</span><i aria-hidden="true"></i><span>≥ +8</span></div>
        <output class="lab-residual-verdict" aria-live="polite"></output>
      </div>
      <div class="lab-inspection" hidden aria-live="polite">
        <div><span>${t.pixel}</span><output class="lab-pixel-coordinate"></output></div>
        <div><span>${t.plane}</span><output class="lab-plane-value"></output></div>
        <div><span>${t.prediction}</span><output class="lab-predicted"></output></div>
        <div><span>${t.residual}</span><output class="lab-signed"></output></div>
        <div><span>${t.zigzag}</span><output class="lab-zigzag"></output></div>
        <div><span>${t.inputValue}</span><output class="lab-original-rgb"></output></div>
        <div><span>${t.outputValue}</span><output class="lab-restored-rgb"></output></div>
      </div>
      <p class="lab-residual-status lab-help" role="status">${t.loading}</p>
      <details class="lab-method"><summary>${t.method}</summary><p>${t.explanation}</p></details>
    </section>`;
  const get = name => host.querySelector(`.lab-${name}`);
  const canvases = Array.from(host.querySelectorAll('.lab-pixel-image'));
  const stages = Array.from(host.querySelectorAll('.lab-pixel-stage'));
  const crosses = Array.from(host.querySelectorAll('.lab-crosshair'));
  const buttons = Array.from(host.querySelectorAll('[data-plane]'));
  const viewButtons = Array.from(host.querySelectorAll('[data-residual-view]'));
  const status = get('residual-status');
  const select = get('patch-choice');
  let plane = 1, display = 'diff', picked, source, analysis, revision = 0;

  function repaintView() {
    const {width,height,pixels} = source;
    const showHeat = display === 'diff';
    paint(canvases[0],width,height,showHeat ? heat(analysis.bytes,plane,width*height) : pixels);
    canvases[0].setAttribute('aria-label',showHeat ? t.heatLabel : t.inputLabel);
    host.querySelector('.lab-residual-card figcaption').textContent = showHeat ? t.diff : t.input;
    get('heat-key').style.visibility = showHeat ? '' : 'hidden';
    const count=width*height;
    const band=analysis.bytes.subarray(plane*count,(plane+1)*count);
    // ZigZag values 0, 1 and 2 encode the signed residuals 0, -1 and +1.
    let small=0;
    for (const b of band) if (b<=2) small++;
    const share=(100*small/count).toFixed(1)+'%';
    const raw=number.format(source.pixels.length), packed=number.format(source.payloadBytes);
    get('residual-compression').textContent=lang==='zh'
      ? `这一通道有 ${share} 的预测只差 0 或 ±1。相同的小数值反复出现，便于压缩。整块 RGB 从 ${raw} 字节存为 ${packed} 字节。`
      : `${share} of predictions on this plane are within one of the true value. Repeated small differences compress well. The full RGB tile takes ${packed} B for ${raw} B of pixels.`;
  }
  function inspect() {
    const {width,height,pixels} = source, {bytes,planes,rgb} = analysis, {x,y} = picked;
    const rgbAt = 3 * (y*width+x), count = width*height, at = plane*count+y*width+x;
    for (const marker of crosses) {
      marker.style.left = `${(x+.5)*100/width}%`;
      marker.style.top = `${(y+.5)*100/height}%`;
      marker.hidden = false;
    }
    get('pixel-coordinate').textContent = `${source.x+x}, ${source.y+y}`;
    get('plane-value').textContent = planes[at];
    get('predicted').textContent = predict(planes,plane,x,y,width,count);
    get('signed').textContent = fromZigZag(bytes[at]);
    get('zigzag').textContent = bytes[at];
    get('original-rgb').textContent = pixels.subarray(rgbAt,rgbAt+3).join(', ');
    get('restored-rgb').textContent = rgb.subarray(rgbAt,rgbAt+3).join(', ');
  }
  async function load(patch) {
    const id = ++revision;
    status.hidden = false;
    status.textContent = t.loading;
    select.disabled = true;
    get('residual-bar').setAttribute('aria-busy','true');
    try {
      const image = await readPatch(patch.col,patch.row);
      if (disposed || id !== revision) return;
      analysis = analyzeGradientTile(image);
      source = image;
      const {width,height} = source;
      picked = {x:width>>1,y:height>>1};
      paint(canvases[1],width,height,analysis.rgb);
      repaintView();
      inspect();
      get('inspection').hidden = false;
      const verdict = get('residual-verdict');
      verdict.textContent = `${t.compare} ${number.format(analysis.mismatch)} / ${number.format(width*height)}`;
      verdict.classList.toggle('lab-match',analysis.mismatch === 0);
      status.hidden = true;
      for (const button of [...buttons,...viewButtons]) button.disabled = false;
    } catch (error) {
      if (!disposed && id === revision) status.textContent = t.error;
    } finally {
      if (!disposed && id === revision) {
        select.disabled = false;
        get('residual-bar').setAttribute('aria-busy','false');
      }
    }
  }
  select.onchange = () => { void load(patches[Number(select.value)]); };
  for (const button of buttons) button.onclick = () => {
    plane = Number(button.dataset.plane);
    for (const other of buttons) other.setAttribute('aria-pressed',String(button === other));
    repaintView();
    inspect();
  };
  for (const button of viewButtons) button.onclick = () => {
    display = button.dataset.residualView;
    for (const other of viewButtons) other.setAttribute('aria-pressed',String(button === other));
    repaintView();
  };
  const clamp = (value,max) => Math.max(0,Math.min(value,max-1));
  for (const stage of stages) stage.onpointerup = event => {
    if (!source) return;
    const rect = stage.getBoundingClientRect();
    picked = {x:clamp(Math.floor((event.clientX-rect.left)*source.width/rect.width),source.width),
      y:clamp(Math.floor((event.clientY-rect.top)*source.height/rect.height),source.height)};
    inspect();
  };
  stages[0].onkeydown = event => {
    if (!source || !['ArrowLeft','ArrowRight','ArrowUp','ArrowDown'].includes(event.key)) return;
    event.preventDefault();
    const {key,shiftKey} = event, amount = shiftKey ? 8 : 1;
    picked.x = clamp(picked.x + amount*(Number(key === 'ArrowRight')-Number(key === 'ArrowLeft')),source.width);
    picked.y = clamp(picked.y + amount*(Number(key === 'ArrowDown')-Number(key === 'ArrowUp')),source.height);
    inspect();
  };
  await load(patches[0]);
  return session;
}

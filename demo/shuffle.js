const labels = {
  zh:{
    title:'浮点字节重排',
    intro:'每个 32 位浮点数占四个字节。ZXF2 用邻近像素来预测当前值，再把差值里相同位置的字节排在一起。',
    channel:'样片通道',
    channels:['深度 Z','法线 X','成图 R'],
    domain:'显示数据',
    domains:['IEEE 754 原始浮点','ZXF2 预测差值'],
    layouts:['按像素排列','按字节位置排列'],
    layoutGroup:'字节排列',
    pixel:'像素',
    values:'连续六个像素的原始浮点值',
    exponent:'每个浮点数的 8 个指数位',
    exponentGrouped:['B3 低 7 位','B2 高 1 位'],
    exponentNote:'指数的高 7 位在 B3，最低位在 B2。分组后，相同位置的字节彼此相邻。',
    before:'按像素',
    after:'按字节位置',
    controlled:'预测差值的压缩体积',
    smaller:'更小',
    larger:'更大',
    same:'相同',
    settings:(data,source)=>`${source} B 浮点输入。每 ${data.stripeRows} 行一块，两种排列都用 ${data.compressor} ${data.level} 级压缩。`,
    method:'上方方格显示预测差值的十六进制字节。重排互为逆操作，解码后逐位还原。',
    benchmark:'4K 11 通道整档对照',
    comparison:'在这份留存的 Blender 渲染样片中，FP16、FP32 和 UINT32 通道合计占用 41,109,683 B（ZXF2）和 58,996,988 B（OpenEXR ZIP）。',
    fullResult:'整档小 30.3%',
    source:'公开评测',
    loading:'正在读取样片读数…',
    error:'样片读数未能加载。',
    retry:'重新加载',
  },
  en:{
    title:'Float byte shuffle',
    intro:'A 32-bit float takes four bytes. ZXF2 predicts each value from neighboring samples, then groups the bytes of the differences by their position in the word.',
    channel:'Sample channel',
    channels:['Depth Z','Normal X','Beauty R'],
    domain:'Displayed data',
    domains:['IEEE 754 floats','ZXF2 residuals'],
    layouts:['Pixel order','Byte planes'],
    layoutGroup:'Byte arrangement',
    pixel:'Pixel',
    values:'Original float values for six adjacent pixels',
    exponent:'Eight exponent bits per float',
    exponentGrouped:['B3 low 7','B2 high 1'],
    exponentNote:'The upper seven exponent bits are in B3 and the last bit is in B2. After shuffling, bytes at the same position sit next to each other.',
    before:'Pixel order',
    after:'Byte planes',
    controlled:'Compressed size of prediction residuals',
    smaller:'smaller',
    larger:'larger',
    same:'same size',
    settings:(data,source)=>`${source} B of float input. Both orders use ${data.compressor} level ${data.level}, one frame per ${data.stripeRows}-row stripe.`,
    method:'The cells contain the hexadecimal bytes of the prediction residuals. Reversing the shuffle restores their original order bit for bit.',
    benchmark:'Complete 4K 11-channel files',
    comparison:'For this archived Blender render with FP16, FP32 and UINT32 channels, the ZXF2 file is 41,109,683 B and the OpenEXR ZIP file is 58,996,988 B.',
    fullResult:'30.3% smaller full file',
    source:'Benchmark results',
    loading:'Loading sample measurements…',
    error:'The sample measurements could not load.',
    retry:'Try again',
  }
};

const channels = ['Z','N.X','R'];
const benchmark = 'https://github.com/7owel/ZX-Codec/blob/main/docs/BENCHMARKS';

function byteOrder(grouped) {
  return Array.from({length:24}, (_, index) => grouped
    ? [index%6,Math.floor(index/6)] : [Math.floor(index/4), index%4]);
}

export function mountShuffle(container, lang='en') {
  container.classList.add('shuffle');
  container.innerHTML = `
    <h3 class="shuffle-title"></h3>
    <p class="shuffle-intro"></p>
    <div class="shuffle-status" role="status"><span></span> <button type="button" hidden></button></div>
    <div class="shuffle-main" hidden>
      <div class="shuffle-controls">
        <label class="shuffle-select"><span></span><select></select></label>
        <label class="shuffle-domain"><span></span><select><option value="ieee"></option><option value="zx"></option></select></label>
        <div class="shuffle-choices" role="group">
          <button type="button" aria-pressed="true"></button>
          <button type="button" aria-pressed="false"></button>
        </div>
      </div>
      <div class="shuffle-measure">
        <div>
          <div class="shuffle-array" role="table"></div>
          <div class="shuffle-exponent">
            <p></p>
            <div class="shuffle-expbits"></div>
          </div>
          <p class="shuffle-values"></p>
          <p class="shuffle-method"></p>
        </div>
        <div class="shuffle-chart">
          <h4></h4>
          <div class="shuffle-bar"><span></span><output></output><i></i></div>
          <div class="shuffle-bar"><span></span><output></output><i></i></div>
          <output class="shuffle-change" aria-live="polite"></output>
          <p class="shuffle-settings"></p>
        </div>
      </div>
      <div class="shuffle-benchmark">
        <h4></h4>
        <strong></strong>
        <p></p>
        <a></a>
      </div>
    </div>`;
  const find = selector => container.querySelector(selector);
  const set = (selector, value) => { find(selector).textContent = value; };
  const select = find('.shuffle-select select');
  const domain = find('.shuffle-domain select');
  const retry = find('.shuffle-status button');
  const status = find('.shuffle-status');
  const main = find('.shuffle-main');
  const grid = find('.shuffle-array');
  const buttons = [...container.querySelectorAll('.shuffle-choices button')];
  const bars = [...container.querySelectorAll('.shuffle-bar')];
  const cells = Array.from({length:24}, (_, index) => {
    const cell = document.createElement('code');
    cell.className = 'shuffle-byte';
    cell.dataset.lane = index%4;
    cell.setAttribute('role', 'cell');
    return cell;
  });
  for (const channel of channels) select.add(new Option(channel,channel));
  let language = lang;
  let data, failed = false, grouped = false;

  function layout(animate=false) {
    const copy = labels[language];
    const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
    for (const cell of cells) for (const motion of cell.getAnimations()) motion.cancel();
    const before = animate && !reduce ? cells.map(cell => cell.getBoundingClientRect()) : null;
    const rows = Array.from({length:grouped?4:6}, (_, index) => {
      const row = document.createElement('div');
      row.className = 'shuffle-row';
      row.setAttribute('role', 'row');
      const heading = document.createElement('span');
      heading.setAttribute('role', 'rowheader');
      heading.className = 'shuffle-rowname';
      heading.textContent = grouped ? 'B'+index : copy.pixel+' '+(index+1);
      row.append(heading);
      return row;
    });
    byteOrder(grouped).forEach(([pixel, lane]) => rows[grouped ? lane : pixel].append(cells[pixel*4+lane]));
    grid.replaceChildren(...rows);
    grid.classList.toggle('shuffle-ieee', domain.value==='ieee');
    grid.classList.toggle('shuffle-planar', grouped);
    grid.setAttribute('aria-label', copy.layouts[Number(grouped)]);
    buttons.forEach((button, index) => button.setAttribute('aria-pressed', String(Number(grouped)===index)));
    exponent();
    if (!before) return;
    const after = cells.map(cell => cell.getBoundingClientRect());
    for (let index = 0; index < cells.length; index++) {
      const dx = before[index].left-after[index].left, dy = before[index].top-after[index].top;
      cells[index].animate([{transform:`translate(${dx}px, ${dy}px)`}, {transform:'translate(0, 0)'}],
        {duration:360, easing:'cubic-bezier(.22,.72,.23,1)'});
    }
  }

  function exponent() {
    const raw = domain.value === 'ieee';
    find('.shuffle-exponent').hidden = !raw;
    if (!raw) return;
    const copy = labels[language], {inputWords} = data.channels[select.value].example;
    const target = find('.shuffle-expbits');
    const rows = grouped ? [0,1] : [0];
    const nodes = rows.map(index => {
      const line = document.createElement('div');
      line.className = 'shuffle-exprow';
      const label = document.createElement('span');
      label.className = 'shuffle-rowname';
      label.textContent = grouped ? copy.exponentGrouped[index] : 'B3 + B2';
      line.append(label);
      for (const word of inputWords) {
        const upper = (word[3]&127).toString(2).padStart(7,'0');
        const lower = String(word[2]>>>7);
        const value = document.createElement('code');
        value.className = 'shuffle-expword';
        if (!grouped || index===0) {
          const high = document.createElement('span');
          high.className = 'shuffle-high';
          high.textContent = upper;
          value.append(high);
        }
        if (!grouped || index===1) {
          const low = document.createElement('span');
          low.className = 'shuffle-low';
          low.textContent = lower;
          value.append(low);
        }
        line.append(value);
      }
      return line;
    });
    target.replaceChildren(...nodes);
  }

  function renderChannel() {
    const copy = labels[language], row = data.channels[select.value];
    const locale = language==='zh' ? 'zh-CN' : 'en-US';
    const bytes = value => value.toLocaleString(locale);
    const savings = 1-row.afterBytes/row.beforeBytes;
    const rounded = Math.abs(savings*100).toFixed(2)+'%';
    const measure = savings>0 ? rounded+' '+copy.smaller : savings<0 ? rounded+' '+copy.larger : copy.same;
    const example = row.example;
    const raw = domain.value==='ieee';
    const words = raw ? example.inputWords : example.words;
    for (const [index, value] of words.flat().entries()) {
      cells[index].textContent = value.toString(16).toUpperCase().padStart(2,'0');
    }
    const values = example.values.map(value => value.toFixed(4)).join('  /  ');
    set('.shuffle-values', `${copy.values} · (${example.x}, ${example.y})  —  ${values}`);
    const counts = [row.beforeBytes,row.afterBytes];
    const max = Math.max(...counts);
    bars.forEach((bar, index) => {
      bar.querySelector('span').textContent = index ? copy.after : copy.before;
      bar.querySelector('output').textContent = bytes(counts[index])+' B';
      const line = bar.querySelector('i');
      line.style.width = 100*counts[index]/max+'%';
    });
    set('.shuffle-change', measure);
    set('.shuffle-settings', copy.settings(data,bytes(row.sourceBytes)));
    set('.shuffle-method', raw ? copy.exponentNote : copy.method);
    layout();
  }

  function setLanguage(next) {
    language = next==='zh' ? 'zh' : 'en';
    const copy = labels[language];
    set('.shuffle-title', copy.title);
    set('.shuffle-intro', copy.intro);
    set('.shuffle-select span', copy.channel);
    set('.shuffle-domain span', copy.domain);
    find('.shuffle-choices').setAttribute('aria-label', copy.layoutGroup);
    buttons.forEach((button,index) => { button.textContent = copy.layouts[index]; });
    [...select.options].forEach((option,index) => { option.textContent = copy.channels[index]; });
    [...domain.options].forEach((option,index) => { option.textContent = copy.domains[index]; });
    set('.shuffle-exponent p', copy.exponent);
    set('.shuffle-chart h4', copy.controlled);
    set('.shuffle-benchmark h4', copy.benchmark);
    set('.shuffle-benchmark strong', copy.fullResult);
    set('.shuffle-benchmark p', copy.comparison);
    set('.shuffle-benchmark a', copy.source);
    find('.shuffle-benchmark a').href = benchmark+(language==='zh'?'.zh-CN':'')+'.md';
    set('.shuffle-status span', failed ? copy.error : copy.loading);
    retry.textContent = copy.retry;
    retry.hidden = !failed;
    if (data) renderChannel();
  }

  async function load() {
    failed = false;
    setLanguage(language);
    try {
      const response = await fetch(new URL('./samples/hdr-shuffle.json', import.meta.url));
      if (!response.ok) throw new Error(response.statusText);
      data = await response.json();
      status.hidden = true;
      main.hidden = false;
    } catch {
      failed = true;
    }
    setLanguage(language);
  }

  select.onchange = renderChannel;
  domain.onchange = renderChannel;
  retry.onclick = load;
  buttons.forEach((button, index) => {
    button.onclick = () => {
      const next = Boolean(index);
      if (next === grouped) return;
      grouped = next;
      layout(true);
    };
  });
  void load();
  return {setLanguage};
}

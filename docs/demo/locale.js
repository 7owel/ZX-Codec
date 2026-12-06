const query = new URL(location.href).searchParams.get('lang');
export let language = query === 'zh' || query === 'en' ? query :
  (navigator.language.toLowerCase().startsWith('zh') ? 'zh' : 'en');

const chinese = {
  'Studio': '看图工作台', 'How ZX Works': '内部原理实验室', 'Open file': '打开文件',
  'Inspect render passes, compare pixels and open your own files locally.': '查看渲染通道，对比像素，也可以拖入自己的文件在本地打开。',
  'Example files': '示例文件', 'HDR render': '三维渲染', 'Layer stack': '图层合成', 'RGB image': '彩色图像',
  'Compare': '对比', '4× loupe': '4× 放大镜', 'Drop an image here': '将图像拖到这里',
  'Fit': '适应窗口', 'Input': '输入', 'Decoded': '解码结果', 'Layers': '图层', 'Preview': '合成预览',
  '1:1 region': '原大局部', 'Encode as': '转存格式', 'Lossless · RGB(A) 8/16-bit': '无损 · 8/16 位 RGB(A)',
  'High quality · RGB8': '高画质 · 8 位 RGB', 'Download output': '下载编码文件',
  'File measurements': '文件实测', 'File size': '文件大小', 'Input file': '输入文件',
  'Encode': '编码', 'Decode': '解码', 'Pixel difference': '像素差异', 'HDR controls': 'HDR 调整',
  'Render pass': '渲染通道', 'Exposure': '曝光', 'Display curve': '显示曲线',
  'Alpha mode': '透明模式', 'Auto': '自动识别', 'Straight (unassociated)': '直通透明（不预乘）',
  'Premultiplied (associated)': '预乘透明（关联）', 'Ignore Alpha (RGB only)': '忽略 Alpha（仅看 RGB）',
  'Alpha channel is all zero; select Ignore Alpha to inspect underlying RGB.': 'Alpha 通道全零；如需查看底层 RGB，请将透明模式切换为「忽略 Alpha」。',
  'Decoded JPEG (sRGB)': 'JPEG 解码基准 (sRGB)',
  'JPEG input is decoded to 8-bit sRGB before encoding; source ICC profiles are not preserved in the browser demo.': '浏览器演示会先把 JPEG 解码为 8 位 sRGB 再编码，不保留原图内嵌 ICC 色彩配置。',
  'Comparing against browser-decoded 8-bit sRGB pixels from JPEG (source ICC not preserved).': '当前像素差值对照浏览器从 JPEG 解出的 8 位 sRGB 基准（不保留原图 ICC）。',
  'Third-party notices': '第三方许可', 'Tile pyramid': '瓦片金字塔', 'Float byte shuffle': '浮点字节转置',
  'Prediction residuals': '整数预测残差', 'Starting WebAssembly…': '正在启动 WebAssembly…',
  'Loading the example…': '正在打开样图…', 'Drop to open in ZX Studio': '松开即可在 ZX Studio 打开',
  'Drag a file anywhere onto the studio.': '可将文件拖入工作台。',
  'Loading the local codec…': '正在加载本地编解码器…',
  'Move the viewport, rearrange float bytes or inspect what a predictor leaves behind.': '移动取景框、重排浮点字节，或看看预测之后还剩多少像素差值。',
  'Image viewer': '图像查看器', 'Image comparison viewport': '像素对比视口',
  'Four-times pixel magnifier': '四倍像素放大镜', 'Codec controls': '编解码控制',
  'Output format': '输出格式', 'Comparison divider': '像素对比分界线', 'Studio sections': '工作室导航',
  'Language': '界面语言', 'Switch to Chinese': '切换至中文', 'Switch to English': '切换至英语',
  'Experiments': '互动实验', 'ZX Studio home': 'ZX Studio 首页',
  'WebAssembly ready · {0}': 'WebAssembly 就绪 · {0}', 'Opened file size': '已打开文件大小',
  '{0}% of input file': '占输入文件的 {0}%', '0 components': '0 个分量有差异',
  'max {0} · {1} dB': '最大差值 {0} · {1} dB',
  'Open a PNG, JPEG, ZXI or ZX-Photo image to encode.': '可打开 PNG、JPEG、ZXI 或 ZX-Photo 图像进行转存。',
  'High quality uses RGB8. Transparent areas are composited over white.': '高画质使用 8 位 RGB，透明区域合成在白色底上。',
  'Solo': '单独查看', 'Solo {0}': '单独查看{0}', 'Hide {0}': '隐藏{0}', 'Show {0}': '显示{0}',
  'Showing {0} at its original position.': '按原位置显示图层「{0}」。',
  'Showing the file’s embedded preview.': '正在显示文件内嵌的合成预览。',
  'Showing the original layer visibility.': '正在按文件保存时的图层状态显示。',
  'Showing enabled layers. Use Solo to inspect one layer.': '正在合成可见图层，可单独查看其中一层。',
  'Use Solo to inspect a layer or zoom into the saved composite.': '可单独查看图层，或放大查看保存的合成图。',
  'Toggle layers or inspect a full-resolution region.': '可开关图层，或查看原大局部。',
  '{0} read · {1} tiles · level {2}': '已读 {0} · {1} 块 · 第 {2} 级',
  'File preview': '文件预览', 'Default stack': '原始合成', 'Solo layer': '单独图层', 'Visible layers': '可见图层',
  '{0} × {1} · ZXRW v{2} · orientation {3}': '{0} × {1} · ZXRW v{2} · 方向 {3}',
  '{0} × {1} · Half-size sRGB preview': '{0} × {1} · 半尺寸 sRGB 预览',
  'Sensor data remains available in the desktop tool.': '可在桌面工具中查看传感器数据。',
  'Showing the oriented RAW preview.': '正在显示已转正的 RAW 预览。',
  'This RAW has no supported Bayer color calibration. Open it in the desktop RAW tool.': '当前 RAW 缺少受支持的拜耳色彩标定，可使用桌面 RAW 工具打开。',
  '{0} × {1} · {2} · {3} channels': '{0} × {1} · {2} · {3} 个通道',
  '{0} × {1} · {2}-bit · {3}': '{0} × {1} · {2} 位 · {3}',
  '{0} × {1} · {2}-bit · {3} layers · {4}': '{0} × {1} · {2} 位 · {3} 个图层 · {4}',
  'Use the layer list to change visibility or solo a layer.': '在图层列表中开关或单独查看某一层。',
  'Drag the divider or use the arrow keys.': '拖动分界线或使用方向键对比像素。',
  'Select an output format to encode this image.': '选择输出格式即可转存这张图像。',
  'Drag another image anywhere to begin again. Files stay in your browser.': '可继续拖入图像。文件始终留在浏览器本地。',
  'File decoded locally. Choose an output format to re-encode.': '已在本地解码，可选择输出格式转存。',
  'Opening {0}…': '正在打开 {0}…', 'Encoding {0} locally…': '正在本地编码 {0}…',
  'Full-resolution region. Use the arrow keys to pan.': '正在查看原大局部，可用方向键平移。',
  'Exposure and display curve affect this preview.': '曝光和显示曲线作用于当前预览。',
  'Near is bright. Far background is black.': '近处亮，远处暗，背景填充值显示为黑色。',
  'XYZ directions map to red, green and blue.': 'X、Y、Z 方向分别映射到红、绿、蓝。',
  'White is opaque. The checkerboard shows transparency.': '白色代表不透明，棋盘格显示透明度。',
  'Showing channel data.': '正在显示通道数据。', 'Showing {0}.': '正在显示{0}。',
  'Showing {0} · full frame {1} × {2}, preview {3} × {4}.': '正在显示{0}整幅画面，原图 {1} × {2}，预览 {3} × {4}。',
  'Beauty': '综合色彩', 'Depth Z': '深度 Z', 'Normal XYZ': '法线 XYZ', 'Alpha': '透明度', 'Object ID': '物体编号',
  'Unable to load zx_studio.wasm.': '未能加载 zx_studio.wasm。',
  'The bundled example could not be opened.': '未能打开内置示例。',
  'Choose a PNG, JPEG, ZXI, ZXIL, ZXF, ZX-RAW, or ZX-Photo file.': '请选择 PNG、JPEG、ZXI、ZXIL、ZXF、ZX-RAW 或 ZX-Photo 文件。',
  'The Studio input limit for this format is 128 MiB.': '工作台对该格式的输入上限为 128 MiB。',
  'ZXH3 opens in the desktop ZX-Photo tool. Studio supports ZXP1 and ZXL2.': 'ZXH3 可在桌面 ZX-Photo 工具打开。网页支持 ZXP1 和 ZXL2。',
  'The local codec worker stopped. Reload ZX Studio to reopen it.': '本地编解码器已停止，请刷新工作室后重试。',
  'The file could not be read. Check its format and contents.': '读取失败，请检查文件格式与内容。',
  'This experiment could not load.': '未能加载此实验。',
  'Retry': '重试',
};

const bindings = new WeakMap();
export function translate(key, args = []) {
  const format = language === 'zh' ? chinese[key] ?? key : key;
  return format.replace(/\{(\d+)\}/g, (_, n) => args[n]?.term ? translate(args[n].term) : String(args[n]));
}
export function put(element, key, args = [], attribute = 'textContent') {
  const fields = bindings.get(element) ?? new Map();
  fields.set(attribute, {key, args});
  bindings.set(element, fields);
  const value = translate(key, args);
  if (attribute === 'textContent') element.textContent = value;
  else element.setAttribute(attribute, value);
}
export function localizeError(text) {
  return language === 'en' || text in chinese ? text : 'The file could not be read. Check its format and contents.';
}
export function initializeLanguage() {
  for (const el of document.querySelectorAll('[data-copy]')) put(el, el.textContent);
  for (const el of document.querySelectorAll('[aria-label]')) put(el, el.ariaLabel, [], 'aria-label');
  applyLanguage(language);
}
export function applyLanguage(next) {
  language = next;
  document.documentElement.lang = next === 'zh' ? 'zh-CN' : 'en';
  for (const node of document.querySelectorAll('*')) {
    const fields = bindings.get(node);
    if (fields) for (const [attr,{key,args}] of fields) put(node,key,args,attr);
  }
  for (const button of document.querySelectorAll('[data-lang]')) {
    button.hidden = button.dataset.lang === language;
  }
  const url = new URL(location.href);
  url.searchParams.set('lang', next);
  history.replaceState(null,'',url);
}

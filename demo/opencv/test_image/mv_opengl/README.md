# mvgl — OpenGL 工业视觉 / 机器视觉标靶生成工具

用 GPU（OpenGL 3.3 Core，离屏 FBO）解析式生成机器视觉常用测试图：24 色卡、棋盘格、非对称圆点阵列、西门子星、阶梯灰卡、斜边靶（MTF）、区域板、平场、随机点阵，以及可指定 CFA / 位深的 Bayer **RAW** 图。

## 为什么用 OpenGL 而不是 numpy/PIL 画图

| 做法 | 问题 |
|---|---|
| PIL / numpy 逐像素 | 大图慢；圆、斜边、扇形靠光栅化公式容易走样 |
| **OpenGL fragment shader（本专案）** | 图案是**解析式**的：给定像素座标直接算出颜色，因此分辨率任意、边缘相位精确到亚像素、几何完全无离散化误差 |

关键设计：

- **解析式图案**：棋盘格、圆点、扇形、斜边都在 shader 里用 `floor`/`fract`/`atan2` 算，不存在“先画小图再放大”的失真。
- **座标统一**：shader 内一律以“最终图像像素”为单位（`img_pos()`），超取样倍数由 `u_ssaa` 补偿，所以同一份参数在 400px 与 4000px 输出下几何完全一致。
- **超取样（SSAA）**：先在 `ssaa` 倍分辨率的 float32 FBO 渲染，再盒式降采样。棋盘格、圆点边缘因此是干净的抗锯齿灰阶过渡，而不是糊掉的边。
- **线性光工作流**：渲染全程 linear RGB（float32），最后才按需求做 sRGB 编码 / 位元量化。色卡数值因此能与标称 sRGB 值对得上（实测差 ≤1 LSB）。

## 安装

```bash
pip install -r requirements.txt       # numpy, moderngl, Pillow
```

需要 OpenGL 3.3+ 的显卡驱动（NVIDIA / AMD / Intel 均可）。`moderngl.create_standalone_context()` 走离屏上下文，**不需要开视窗**，可跑在无头环境（Linux + EGL）。

## 快速开始

```bash
python gen_all.py            # 一次生成全套（约十几秒）
python gen_all.py --quick    # 小尺寸，只验证环境
```

单独生成：

```bash
python gen_colorchecker24.py --patch-px 400 --labels     # 24 色卡（1280×1920），附编号预览
python gen_chessboard.py --cols 10 --rows 7 --square-px 140
python gen_chessboard.py --cols 12 --rows 9 --square-px 100 --invert --bits 16
python gen_targets.py --target circle_grid --cols 11 --rows 8 --spacing 64
python gen_targets.py --target all --size 1800
python gen_raw.py --target colorchecker --bits 12 --cfa RGGB --wb 1.9 1.0 1.55 --exposure 0.5
```

所有脚本都输出到 `--out`（预设 `output/`），并在 PNG 旁边写一份同名 `.json` 记录几何/色彩参数——量测脚本可以直接读，不必再猜参数。

## 档案结构

```
mvgl/
  context.py   GL 离屏渲染核心（FBO + 超取样 + 盒式降采样）
  shaders.py   全部图案的 GLSL fragment shader
  targets.py   高阶 API：算参数 → 渲染 → 回传线性影像 + 元资料
  sensor.py    Bayer 马赛克、暗角、散粒/读出噪声、位元量化、双线性去马赛克
  color.py     sRGB ↔ 线性 转换、24 色卡标称值
  pngio.py     自带 PNG 写入器（8/16bit、RGB/灰阶，16bit RGB 不依赖 PIL）
gen_colorchecker24.py   24 色卡
gen_chessboard.py       棋盘格标定板
gen_targets.py          圆点阵列 / 西门子星 / 灰阶楔 / 斜边 / 区域板 / 平场 / 随机点
gen_raw.py              Bayer RAW 生成
gen_all.py              全套批次
```

## 各标靶要点

**24 色卡**（`colorchecker24_*.png`）
4×6 布局，色块填的是 X-Rite ColorChecker Classic 的标准 sRGB 标称值（转线性后渲染）。输出两份：`_srgb8.png`（直接看/打印）与 `_linear16.png`（16bit 线性，给色彩校正/RAW 模拟用）。

**棋盘格**（`chessboard_*`）
内角点数 = (cols-1, rows-1)，例如 10×7 方格 → 9×6 内角点，直接喂 `cv2.findChessboardCornersSB`。四周留白宽度以“方格数”计，方便打印后裁切。

**非对称圆点阵列**（`circle_grid_*`）
奇数列横向偏移半个间距，对应 `cv2.findCirclesGrid(..., CALIB_CB_ASYMMETRIC_GRID)`；圆点比棋盘格更抗离焦与透视。

**西门子星**（`siemens_star_*`）
72 扇形，用来看对焦、极限分辨率与镜头 MTF 的截止频率。

**阶梯灰卡**（`gray_wedge_*`）
预设 21 级、**级值按 sRGB 编码等分**（相机噪声/SNR 评测的常用定义）；`--linear-steps` 改成线性等分。

**斜边靶**（`slanted_edge_*`）
白底上旋转 5° 的黑方块，四条边都能直接做 ISO 12233 斜边法 SFR/MTF 计算。

**区域板 / 平场 / 随机点**
区域板看分辨率极限与摩尔纹；平场做暗角与坏点校正；随机点看特征点密度与几何畸变。

## RAW 图

`gen_raw.py` 把“理想线性场景”走一遍感测器模型：

```
GPU 线性渲染 → 白平衡增益 → 曝光 → (可选)暗角
            → Bayer 马赛克 → 散粒噪声(泊松近似) + 读出噪声
            → 黑电平/满阱 → 位元量化 → .raw
```

输出三件套：

- `*_bayer{CFA}_{bits}bits.raw` — 裸二进制 `uint16` little-endian，**无标头**，`np.fromfile(path, dtype='<u2').reshape(h, w)`
- `*.json` — `cfa`、`bit_depth`、`black_level`、`white_level`、`wb_gains`、`full_well_e`、`read_noise_e`、`vignetting`、`seed`
- `*_preview.png` — 双线性去马赛克 + 还原 WB 后的预览（**只是给眼睛看的**，不是 ISP 成品）

支援 `RGGB / BGGR / GRBG / GBRG`、8/10/12/14/16 bit、`--gain`（类比增益，会让高光更容易饱和，可复现 ISO 拉高后的裁切行为）。

若需要 DNG，可用 `rawpy`/`dnglab` 依 json 中的参数转换；本工具只给最干净的裸 RAW + 元资料。

## 精度自检（生成时自动跑）

- 24 色卡：色块中心还原值与标称 sRGB 值差 **≤1 LSB**
- RAW 往返：12bit、无噪声条件下，写入→读回→去马赛克，最大线性误差 **0.0001**（约 0.4 LSB，即量化极限）

## 打印与实物建议

- PNG 已写 `pHYs`（预设 300 dpi），按 100% 打印即可保证方格/圆点尺寸。
- 黑白靶用**雾面哑光纸**或陶瓷/铝基板，避免镜面反射与纸张纹理；黑块反射率建议 <5%，白块 >85%。
- 色卡是“标称值”而非你手上那张卡的实测值；做严格色彩校正时仍应用分光光度计实测自己的色卡。

## 扩展新图案

1. 在 `mvgl/shaders.py` 加一段继承 `COMMON` 的 fragment shader，用 `img_pos()` / `img_uv()` 取座标；
2. 在 `mvgl/targets.py` 加一个函式，算好尺寸与 uniform 后呼叫 `renderer().render(...)`；
3. 在 `gen_targets.py` 的 `build()` 挂一个分支。几何一律用“最终像素”表述，超取样自动处理。

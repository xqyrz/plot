# -*- coding: utf-8 -*-
"""生成 24 色卡（X-Rite ColorChecker Classic 布局）——OpenGL 离屏渲染。

范例
----
    python gen_colorchecker24.py                      # 预设 1280x1920, 8bit sRGB + 16bit 线性
    python gen_colorchecker24.py --patch-px 480 --labels
    python gen_colorchecker24.py --ssaa 8 --bits 16
"""
import argparse
import os

import numpy as np

import mvgl.targets as T
from mvgl.color import COLORCHECKER_24, linear_to_srgb


def add_labels(img_linear, patch_px, path):
    """用 PIL 在色块角落标编号（GLSL 画字很麻烦，这里走 2D 叠加）。"""
    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        print("[warn] 未安装 pillow，跳过 --labels")
        return None

    arr = np.round(np.clip(linear_to_srgb(img_linear), 0, 1) * 255).astype(np.uint8)
    im = Image.fromarray(arr).convert("RGB")
    draw = ImageDraw.Draw(im)
    size = max(12, int(patch_px * 0.09))
    try:
        font = ImageFont.load_default(size=size)
    except TypeError:
        font = ImageFont.load_default()

    h, w = arr.shape[:2]
    px = w // 4
    for i in range(24):
        r, c = divmod(i, 4)
        x = c * px + int(px * 0.06)
        y = r * px + int(px * 0.06)
        # 依色块亮度选黑/白字，保证可读
        lum = float(np.mean(arr[r * px + px // 2, c * px + px // 2]))
        txt = str(i + 1)
        draw.text((x + 2, y + 2), txt, fill=(0, 0, 0) if lum > 110 else (255, 255, 255), font=font)
        draw.text((x, y), txt, fill=(255, 255, 255) if lum > 110 else (0, 0, 0), font=font)
    im.save(path)
    return path


def main():
    ap = argparse.ArgumentParser(description="24 色卡生成器（OpenGL）")
    ap.add_argument("--patch-px", type=int, default=320, help="单个色块边长（像素），整卡 = 4×6 个")
    ap.add_argument("--pad", type=float, default=0.045, help="色块之间留白比例")
    ap.add_argument("--ssaa", type=int, default=4, help="超取样倍数（抗锯齿/亚像素边缘）")
    ap.add_argument("--bits", type=int, default=8, choices=[8, 16])
    ap.add_argument("--labels", action="store_true", help="额外输出一张带编号的预览")
    ap.add_argument("--out", default="output")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    img, meta = T.colorchecker(patch_px=args.patch_px, pad=args.pad, ssaa=args.ssaa)

    srgb8 = os.path.join(args.out, "colorchecker24_srgb8.png")
    lin16 = os.path.join(args.out, "colorchecker24_linear16.png")
    T.save(img, srgb8, bit_depth=8, encode="srgb", dpi=300)
    T.save(img, lin16, bit_depth=16, encode="linear", dpi=300)
    T.save_meta(srgb8, meta)

    print("GPU: %s" % T.renderer().renderer_name)
    print("尺寸: %dx%d  (单块 %d px)" % (meta["size"][0], meta["size"][1], args.patch_px))
    print("已输出:", srgb8)
    print("已输出:", lin16, "(16bit 线性，供量测/RAW 模拟)")
    if args.labels:
        print("已输出:", add_labels(img, args.patch_px, os.path.join(args.out, "colorchecker24_labeled.png")))

    # 自我检查：色块中心应还原标称 sRGB 值
    px = args.patch_px
    vals = []
    for i in range(24):
        r, c = divmod(i, 4)
        v = np.round(np.clip(linear_to_srgb(img[r * px + px // 2, c * px + px // 2]), 0, 1) * 255)
        vals.append(tuple(int(x) for x in v))
    ok = all(max(abs(a - b) for a, b in zip(vals[i], COLORCHECKER_24[i][1])) <= 1 for i in range(24))
    print("色彩自检:", "通过（与标称值差 ≤1 LSB）" if ok else "偏差过大")


if __name__ == "__main__":
    main()

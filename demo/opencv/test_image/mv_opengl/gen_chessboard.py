# -*- coding: utf-8 -*-
"""生成棋盘格标定板（相机内参 / 畸变标定）——OpenGL 离屏渲染。

方格边长以像素计，所以输出图与 OpenCV 的 findChessboardCornersSB 完美对齐：
内角点数 = (cols-1, rows-1)。

范例
----
    python gen_chessboard.py                              # 10x7 方格, 边长 120px
    python gen_chessboard.py --cols 12 --rows 9 --square-px 80
    python gen_chessboard.py --invert --bits 16            # 左上角改为白色
"""
import argparse
import os

import mvgl.targets as T


def main():
    ap = argparse.ArgumentParser(description="棋盘格标定板生成器（OpenGL）")
    ap.add_argument("--cols", type=int, default=10, help="横向方格数")
    ap.add_argument("--rows", type=int, default=7, help="纵向方格数")
    ap.add_argument("--square-px", type=int, default=120, help="每个方格边长（像素）")
    ap.add_argument("--margin", type=int, default=1, help="四周白边宽度（以方格数计）")
    ap.add_argument("--invert", action="store_true", help="左上角方格改为白色")
    ap.add_argument("--ssaa", type=int, default=4)
    ap.add_argument("--bits", type=int, default=8, choices=[8, 16])
    ap.add_argument("--out", default="output")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    img, meta = T.chessboard(cols=args.cols, rows=args.rows, square_px=args.square_px,
                             margin_squares=args.margin, ssaa=args.ssaa, invert=args.invert)

    name = "chessboard_%dx%d_sq%d%s.png" % (args.cols, args.rows, args.square_px,
                                            "_invert" if args.invert else "")
    path = os.path.join(args.out, name)
    T.save(img, path, bit_depth=args.bits, encode="srgb", dpi=300)
    T.save_meta(path, meta)

    print("尺寸: %dx%d px, 内角点 %dx%d" % (meta["size"][0], meta["size"][1],
                                            meta["inner_corners"][0], meta["inner_corners"][1]))
    print("每格物理尺寸若为 %.1f mm，则整板 %.1f x %.1f mm（不含白边）"
          % (10.0, args.cols * 10.0, args.rows * 10.0))
    print("已输出:", path)


if __name__ == "__main__":
    main()

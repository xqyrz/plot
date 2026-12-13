# -*- coding: utf-8 -*-
"""离屏 OpenGL 渲染核心（moderngl，不开视窗，纯 GPU 光栅化）。

设计要点
--------
* 使用 fullscreen triangle，图案几何完全在 fragment shader 中以解析式生成，
  因此分辨率任意、边缘相位精确（对标定靶非常关键）。
* 先以 ssaa 倍超取样渲染到 float32 FBO，再盒式降采样，
  得到接近“理想标靶”的抗锯齿边缘，而不是被平滑糊掉的边。
* 一律输出线性光（linear RGB），转 sRGB / 位元量化交给下游处理。
"""
import numpy as np

try:
    import moderngl
except ImportError as e:  # pragma: no cover
    raise SystemExit("需要 moderngl：pip install moderngl") from e

_FULLSCREEN_VS = """#version 330 core
void main() {
    // 不带 VBO，用 gl_VertexID 直接铺一个覆盖整个视口的大三角形
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
"""


class GLRenderer:
    """单例式离屏渲染器（一个进程内共用一个 GL context）。"""

    def __init__(self, require: int = 330):
        self.ctx = moderngl.create_standalone_context(require=require)
        self.renderer_name = self.ctx.info.get("GL_RENDERER", "unknown")
        self._cache = {}

    def _program(self, fs_src: str):
        key = hash(fs_src)
        if key not in self._cache:
            self._cache[key] = self.ctx.program(vertex_shader=_FULLSCREEN_VS, fragment_shader=fs_src)
        return self._cache[key]

    @staticmethod
    def _set(prog, name, value):
        u = prog[name]
        if isinstance(value, np.ndarray):
            data = np.ascontiguousarray(value, dtype="f4")
            u.write(data.tobytes())
        elif isinstance(value, (tuple, list)) and len(value) > 4:
            u.write(np.ascontiguousarray(value, dtype="f4").tobytes())
        else:
            u.value = value

    def render(self, fs_src, uniforms=None, size=(1024, 1024), ssaa=4):
        """渲染并回传 (H,W,3) float32 线性影像，y 轴向下（图像座标）。"""
        w, h = int(size[0]), int(size[1])
        W, H = w * ssaa, h * ssaa

        tex = self.ctx.texture((W, H), 4, dtype="f4")
        fbo = self.ctx.framebuffer(color_attachments=[tex])
        try:
            prog = self._program(fs_src)
            # u_res / u_ssaa 由渲染器权威设定：shader 内一律以“最终图像像素”为座标单位
            caller = dict(uniforms or {})
            caller.pop("u_res", None)
            caller.pop("u_ssaa", None)
            caller["u_res"] = (float(W), float(H))
            caller["u_ssaa"] = float(ssaa)
            for k, v in caller.items():
                try:
                    self._set(prog, k, v)
                except KeyError:
                    pass  # shader 中被最佳化掉的 uniform
                except Exception as e:
                    raise RuntimeError("设定 uniform %s 失败: %s" % (k, e))

            fbo.use()
            fbo.clear(0.0, 0.0, 0.0, 1.0)
            vao = self.ctx.vertex_array(prog, [])
            vao.render(moderngl.TRIANGLES, vertices=3)
            vao.release()

            raw = fbo.read(components=3, dtype="f4")
            img = np.frombuffer(raw, dtype="f4").reshape(H, W, 3)[::-1]  # GL 是 y 向上
        finally:
            fbo.release()
            tex.release()

        if ssaa > 1:
            img = img.reshape(h, ssaa, w, ssaa, 3).mean(axis=(1, 3))
        return np.ascontiguousarray(img)

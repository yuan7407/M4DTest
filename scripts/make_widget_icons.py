#!/usr/bin/env python3
"""生成 M4D Widget 控件图标。

为什么需要这个脚本:
    Pilot 的 PSDK 浮窗面板只渲染图标, 不显示 app.json / widget_config.json 里的
    widget_name 文字。因此控件含义必须直接画进图标, 否则操作员看到的是一排
    无法分辨的图形 —— 2026-08-05 实机就因此误按了"立即停止"。

设计原则:
    - 颜色编码状态: 灰=未武装, 琥珀=已武装, 蓝=动作, 红=停止
    - 文字尽量大, 每个图标不超过 2 个汉字
    - 停止键用八边形, 形状上就与其他键不同, 不依赖颜色辨认

用法:
    python3 scripts/make_widget_icons.py m5_takeoff_land/widget_file

环境:
    - 需要 Pillow: python3 -m pip install Pillow
    - 字体路径是 macOS 的, 所以这是一个 Mac 侧工具, 在妙算 3 上跑不了。
      图标是构建输入而不是运行产物, 生成后随源码提交即可。
    - 会直接覆盖目标目录下同名 PNG。
    - 改完图标记得提 app.json 与 main.c 里的 firmware_version ——
      版本不变时 Pilot 会用缓存, 新图标不会生效。
"""

import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    sys.exit("需要 Pillow: python3 -m pip install Pillow")

SIZE = 96          # 与官方样例图标一致
MARGIN = 4

FONT_CANDIDATES = [
    ("/Library/Fonts/Arial Unicode.ttf", None),
    ("/System/Library/Fonts/Hiragino Sans GB.ttc", 0),
    ("/System/Library/Fonts/PingFang.ttc", 0),
]


def load_font(px):
    for path, index in FONT_CANDIDATES:
        if os.path.exists(path):
            try:
                if index is None:
                    return ImageFont.truetype(path, px)
                return ImageFont.truetype(path, px, index=index)
            except Exception:
                continue
    raise SystemExit("找不到可用的中文字体")


def centered(draw, text, font, fill, dy=0):
    box = draw.textbbox((0, 0), text, font=font)
    w = box[2] - box[0]
    h = box[3] - box[1]
    x = (SIZE - w) / 2 - box[0]
    y = (SIZE - h) / 2 - box[1] + dy
    draw.text((x, y), text, font=font, fill=fill)


def octagon(cx, cy, r):
    # 正八边形顶点
    import math
    pts = []
    for i in range(8):
        a = math.radians(22.5 + i * 45)
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


# 各语言的图标文字。主标题最多 2 个汉字, 否则 96px 下会看不清。
TEXT = {
    "cn_big_screen": {"unlock": "解锁", "motor": "电机", "motor_sub": "测试", "stop": "停"},
    "en_big_screen": {"unlock": "UNLK", "motor": "MOTOR", "motor_sub": "TEST", "stop": "STOP"},
}


def make_unlock(on, t):
    img = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    box = [MARGIN, MARGIN, SIZE - MARGIN, SIZE - MARGIN]
    main = load_font(34 if len(t["unlock"]) <= 2 else 26)

    if on:
        # 已解锁: 实心琥珀, 高对比, 一眼看出"当前允许动作"
        d.rounded_rectangle(box, radius=18, fill=(255, 176, 0, 255),
                            outline=(255, 214, 102, 255), width=3)
        centered(d, t["unlock"], main, (28, 20, 0, 255), dy=-8)
        centered(d, "ON", load_font(18), (60, 44, 0, 255), dy=26)
    else:
        # 未解锁: 空心深灰, 视觉上"静默"
        d.rounded_rectangle(box, radius=18, fill=(38, 42, 48, 255),
                            outline=(120, 130, 140, 255), width=3)
        centered(d, t["unlock"], main, (170, 180, 190, 255), dy=-8)
        centered(d, "OFF", load_font(18), (130, 140, 150, 255), dy=26)
    return img


def make_motor(t):
    img = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    box = [MARGIN, MARGIN, SIZE - MARGIN, SIZE - MARGIN]
    d.rounded_rectangle(box, radius=18, fill=(0, 122, 204, 255),
                        outline=(102, 187, 255, 255), width=3)
    centered(d, t["motor"], load_font(36 if len(t["motor"]) <= 2 else 22),
             (255, 255, 255, 255), dy=-9)
    centered(d, t["motor_sub"], load_font(22 if len(t["motor_sub"]) <= 2 else 18),
             (214, 236, 255, 255), dy=25)
    return img


def make_stop(t):
    img = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    cx = cy = SIZE / 2
    # 八边形: 即使看不清颜色, 形状也与其他按钮不同
    d.polygon(octagon(cx, cy, SIZE / 2 - MARGIN), fill=(200, 30, 30, 255),
              outline=(255, 140, 140, 255))
    d.polygon(octagon(cx, cy, SIZE / 2 - MARGIN - 3), outline=(255, 190, 190, 255))
    centered(d, t["stop"], load_font(50 if len(t["stop"]) <= 1 else 24),
             (255, 255, 255, 255), dy=-2)
    return img


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    root = sys.argv[1]

    for lang in ("cn_big_screen", "en_big_screen"):
        t = TEXT[lang]
        icons = {
            "icon_arm_off.png": make_unlock(False, t),
            "icon_arm_on.png": make_unlock(True, t),
            "icon_motor_test.png": make_motor(t),
            "icon_stop.png": make_stop(t),
        }
        outdir = os.path.join(root, lang)
        os.makedirs(outdir, exist_ok=True)
        for name, img in icons.items():
            path = os.path.join(outdir, name)
            img.save(path, "PNG")
            print("%-52s %s" % (path, img.size))


if __name__ == "__main__":
    main()

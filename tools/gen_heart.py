#!/usr/bin/env python3
"""生成心形图标（红/黄/绿三色 + alpha，LVGL TRUE_COLOR_ALPHA）。

颜色直接烘进像素（LVGL 8.3 的 lv_img 不消费 IMG_RECOLOR 样式）。

输出：components/ui/heart_img.c
"""

import math
import os

from PIL import Image, ImageDraw

SIZE = 22
SS = 4  # 超采样
canvas = SIZE * SS

img = Image.new("L", (canvas, canvas), 0)
draw = ImageDraw.Draw(img)

# 心形参数方程
pts = []
for i in range(0, 3600):
    a = math.radians(i / 10.0)
    x = 16 * math.sin(a) ** 3
    y = 13 * math.cos(a) - 5 * math.cos(2 * a) - 2 * math.cos(3 * a) - math.cos(4 * a)
    pts.append((x, y))

minx = min(p[0] for p in pts)
maxx = max(p[0] for p in pts)
miny = min(p[1] for p in pts)
maxy = max(p[1] for p in pts)
margin = 2 * SS
scale = (canvas - 2 * margin) / max(maxx - minx, maxy - miny)

mapped = [(margin + (x - minx) * scale, margin + (maxy - y) * scale) for x, y in pts]
draw.polygon(mapped, fill=255)

small = img.resize((SIZE, SIZE), Image.LANCZOS)

# 去掉参数方程在底部产生的细尾巴（宽度 <= 3 的行清零）
px = small.load()
for y in range(SIZE):
    xs = [x for x in range(SIZE) if px[x, y] > 60]
    if xs and (max(xs) - min(xs) + 1) <= 3:
        for x in range(SIZE):
            px[x, y] = 0

# ASCII 预览
print("ASCII preview:")
for y in range(SIZE):
    print("".join("#" if small.getpixel((x, y)) > 110 else "." for x in range(SIZE)))

COLORS = [("red", 0xF800), ("yellow", 0xFFE0), ("green", 0x07E0)]

lines = ["/* 自动生成：tools/gen_heart.py，请勿手改 */", '#include "lvgl.h"', ""]
for name, c565 in COLORS:
    lo = c565 & 0xFF
    hi = (c565 >> 8) & 0xFF
    data = []
    for y in range(SIZE):
        for x in range(SIZE):
            data.extend([lo, hi, small.getpixel((x, y))])
    lines.append("static const uint8_t heart_%s_map[%d] = {" % (name, SIZE * SIZE * 3))
    for i in range(0, len(data), 12):
        lines.append("    " + ", ".join("0x%02x" % v for v in data[i:i + 12]) + ",")
    lines.append("};")
    lines.append("")

for name, c565 in COLORS:
    lines.append("const lv_img_dsc_t heart_%s_icon = {" % name)
    lines.append("    .header = { .cf = LV_IMG_CF_TRUE_COLOR_ALPHA, .w = %d, .h = %d }," % (SIZE, SIZE))
    lines.append("    .data = heart_%s_map," % name)
    lines.append("    .data_size = sizeof(heart_%s_map)," % name)
    lines.append("};")
    lines.append("")

os.makedirs("components/ui", exist_ok=True)
with open("components/ui/heart_img.c", "w") as f:
    f.write("\n".join(lines) + "\n")
print("c array -> components/ui/heart_img.c")

#!/usr/bin/env python3
"""Generate the 1280x720 FH1-Switch '由 ArakiW 敬献' boot splash PNG
(matching the signature RealRacing3-switch splash_arakiw.png aesthetic)
and emit projects/switch-platform/src/fh1_boot_splash_data.h."""

import math
import pathlib
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = pathlib.Path(r"E:\AI\FH1_SWITCH")
OUT_PNG = ROOT / "projects" / "switch-platform" / "assets" / "splash_arakiw.png"
REL_PNG = ROOT / "out" / "fh1-switch-v0.9.5" / "splash_arakiw.png"
OUT_H = ROOT / "projects" / "switch-platform" / "src" / "fh1_boot_splash_data.h"
FONTS = pathlib.Path(r"C:\Windows\Fonts")

W, H = 1280, 720
S = 2  # 2x supersampling for crisp anti-aliased diagonal slashes & typography


def load_font(candidates: list[str], size: int) -> ImageFont.FreeTypeFont:
    for name in candidates:
        p = FONTS / name
        if p.exists():
            return ImageFont.truetype(str(p), size)
    return ImageFont.load_default()


def draw_tracked_text(draw: ImageDraw.ImageDraw, cx: float, y: float, text: str,
                      font: ImageFont.FreeTypeFont, fill: tuple, tracking: float) -> None:
    widths = [draw.textlength(ch, font=font) for ch in text]
    total = sum(widths) + tracking * max(0, len(text) - 1)
    x = cx - total * 0.5
    for ch, w in zip(text, widths):
        draw.text((x, y), ch, font=font, fill=fill)
        x += w + tracking


def generate_splash() -> Image.Image:
    # 1. Base background + soft warm radial crimson/amber glow at 1x, then scale to 2x
    bg = Image.new("RGB", (W, H), (13, 15, 20))
    px = bg.load()
    cx0, cy0 = W * 0.5, H * 0.49
    rx, ry = 460.0, 235.0
    for y in range(H):
        dy = (y - cy0) / ry
        dy2 = dy * dy
        if dy2 >= 1.8:
            continue
        for x in range(W):
            dx = (x - cx0) / rx
            d2 = dx * dx + dy2
            if d2 < 1.8:
                t = math.exp(-d2 * 2.15)
                r = min(255, int(13 + 42 * t))
                g = min(255, int(15 + 17 * t))
                b = min(255, int(20 + 22 * t))
                px[x, y] = (r, g, b)

    img = bg.resize((W * S, H * S), Image.Resampling.BILINEAR).convert("RGBA")
    draw = ImageDraw.Draw(img)

    # 2. Diagonal racing slash polygons (top-left & bottom-right) with metallic gold edge
    slash_fill = (47, 18, 24, 255)
    stripe_fill = (94, 77, 48, 255)

    # Top-left slash
    draw.polygon(
        [(0, 0), (318 * S, 0), (148 * S, 260 * S), (0, 260 * S)],
        fill=slash_fill,
    )
    draw.polygon(
        [(318 * S, 0), (332 * S, 0), (162 * S, 260 * S), (148 * S, 260 * S)],
        fill=stripe_fill,
    )

    # Bottom-right slash (180-deg rotational symmetry)
    draw.polygon(
        [(W * S, H * S), ((W - 318) * S, H * S),
         ((W - 148) * S, (H - 260) * S), (W * S, (H - 260) * S)],
        fill=slash_fill,
    )
    draw.polygon(
        [((W - 318) * S, H * S), ((W - 332) * S, H * S),
         ((W - 162) * S, (H - 260) * S), ((W - 148) * S, (H - 260) * S)],
        fill=stripe_fill,
    )

    # 3. Crisp thin outer white frame + warm gold L-shaped corner brackets
    bx0, by0 = 38 * S, 34 * S
    bx1, by1 = (W - 38) * S, (H - 34) * S
    draw.rectangle([bx0, by0, bx1, by1], outline=(232, 235, 242, 230), width=S)

    gold = (218, 174, 92, 255)
    arm = 28 * S
    bw = 2 * S
    # Top-left bracket
    draw.rectangle([bx0, by0, bx0 + arm, by0 + bw], fill=gold)
    draw.rectangle([bx0, by0, bx0 + bw, by0 + arm], fill=gold)
    # Top-right bracket
    draw.rectangle([bx1 - arm, by0, bx1, by0 + bw], fill=gold)
    draw.rectangle([bx1 - bw, by0, bx1, by0 + arm], fill=gold)
    # Bottom-left bracket
    draw.rectangle([bx0, by1 - bw, bx0 + arm, by1], fill=gold)
    draw.rectangle([bx0, by1 - arm, bx0 + bw, by1], fill=gold)
    # Bottom-right bracket
    draw.rectangle([bx1 - arm, by1 - bw, bx1, by1], fill=gold)
    draw.rectangle([bx1 - bw, by1 - arm, bx1, by1], fill=gold)

    # 4. Divider bars (matching splash_arakiw.png y=264 & y=424)
    red = (216, 36, 48, 255)
    # Top divider: white hairline + crimson center accent
    draw.rectangle([420 * S, 264 * S, 860 * S, 265 * S], fill=(210, 214, 222, 235))
    draw.rectangle([570 * S, 263 * S, 710 * S, 266 * S], fill=red)
    # Bottom divider: gold hairline + crimson center accent
    draw.rectangle([460 * S, 424 * S, 820 * S, 425 * S], fill=gold)
    draw.rectangle([612 * S, 422 * S, 668 * S, 427 * S], fill=red)

    # 5. Typography
    f_eyebrow = load_font(["bahnschrift.ttf", "seguisb.ttf", "arial.ttf"], 24 * S)
    f_hero = load_font(["msyh.ttc", "Deng.ttf", "simhei.ttf"], 72 * S)
    f_sub = load_font(["msyh.ttc", "Deng.ttf", "simhei.ttf"], 22 * S)
    f_footer = load_font(["bahnschrift.ttf", "segoeui.ttf", "arial.ttf"], 16 * S)

    # Eyebrow: FORZA HORIZON  ·  NINTENDO SWITCH
    draw_tracked_text(
        draw, W * S * 0.5, 212 * S,
        "FORZA HORIZON  ·  NINTENDO SWITCH",
        f_eyebrow, (218, 222, 230, 255), tracking=2.6 * S,
    )

    # Hero title with soft crimson-white ambient glow: 由 ArakiW 敬献
    hero_text = "由 ArakiW 敬献"
    hb = draw.textbbox((0, 0), hero_text, font=f_hero)
    hw, hh = hb[2] - hb[0], hb[3] - hb[1]
    hx = W * S * 0.5 - hw * 0.5 - hb[0]
    hy = 342 * S - hh * 0.5 - hb[1]

    glow_layer = Image.new("RGBA", img.size, (0, 0, 0, 0))
    gdraw = ImageDraw.Draw(glow_layer)
    gdraw.text((hx, hy), hero_text, font=f_hero, fill=(216, 70, 82, 115))
    glow_layer = glow_layer.filter(ImageFilter.GaussianBlur(radius=10 * S))
    img = Image.alpha_composite(img, glow_layer)
    draw = ImageDraw.Draw(img)
    draw.text((hx, hy), hero_text, font=f_hero, fill=(252, 252, 255, 255))

    # Chinese loading subtitle
    sub_text = "正在初始化渲染引擎与着色器，请稍候..."
    sb = draw.textbbox((0, 0), sub_text, font=f_sub)
    sw, sh = sb[2] - sb[0], sb[3] - sb[1]
    sx = W * S * 0.5 - sw * 0.5 - sb[0]
    sy = 482 * S - sh * 0.5 - sb[1]
    draw.text((sx, sy), sub_text, font=f_sub, fill=(162, 166, 176, 255))

    # Bottom technical footer
    draw_tracked_text(
        draw, W * S * 0.5, 641 * S,
        "NATIVE STATIC RECOMP  ·  DEKO3D / LIBNX",
        f_footer, (132, 138, 150, 255), tracking=2.2 * S,
    )

    # Lanczos downsample 2560x1440 -> 1280x720 RGB
    return img.convert("RGB").resize((W, H), Image.Resampling.LANCZOS)


def emit_header(png_bytes: bytes) -> None:
    lines = [
        "// SPDX-License-Identifier: BSD-3-Clause",
        "// AUTO-GENERATED by projects/switch-platform/tools/gen_splash_arakiw.py.",
        "// Embedded 1280x720 PNG boot splash ('由 ArakiW 敬献').",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace fh1::switch_platform {",
        "",
        f"inline constexpr size_t kBootSplashPngSize = {len(png_bytes)}u;",
        "inline constexpr uint8_t kBootSplashPngData[] = {",
    ]
    for i in range(0, len(png_bytes), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in png_bytes[i:i + 16])
        lines.append(f"  {chunk},")
    lines.extend([
        "};",
        "",
        "}  // namespace fh1::switch_platform",
        "",
    ])
    OUT_H.write_text("\n".join(lines), encoding="utf-8")


def main() -> None:
    OUT_PNG.parent.mkdir(parents=True, exist_ok=True)
    REL_PNG.parent.mkdir(parents=True, exist_ok=True)
    im = generate_splash()
    im.save(OUT_PNG, format="PNG", optimize=True)
    im.save(REL_PNG, format="PNG", optimize=True)
    png_bytes = OUT_PNG.read_bytes()
    emit_header(png_bytes)
    print(f"OK splash_arakiw.png: {im.size[0]}x{im.size[1]} ({len(png_bytes):,d} B)")
    print(f"   Asset:   {OUT_PNG}")
    print(f"   Release: {REL_PNG}")
    print(f"   Header:  {OUT_H}")


if __name__ == "__main__":
    main()

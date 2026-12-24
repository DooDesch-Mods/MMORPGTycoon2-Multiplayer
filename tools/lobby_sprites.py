"""Draws the lobby sprites in assets/ui/lobby. Run it after changing a shape or color.

The native window cannot move or tint a control, so every visual state of the lobby is its own image
and the plugin animates by swapping image paths. Sizes match the widgets in lobby_layout.h.
"""
from __future__ import annotations

import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

OUT = Path(__file__).resolve().parents[1] / "assets/ui/lobby"
SCALE = 4  # supersampling for smooth edges

CARD = (432, 72)
AVATAR_BOX = (10, 6, 70, 66)
BADGE = (394, 36)  # centre of the state badge on a card
LOAD_STEPS = 10
FLASH_FRAMES = 4
SPIN_FRAMES = 12
BAR_STEPS = 20
GLOW_FRAMES = 6

BLUE = (92, 180, 255)
GOLD = (255, 201, 87)
GREEN = (92, 232, 146)
RED = (255, 110, 96)
GREY = (150, 176, 200)


def canvas(size):
    return Image.new("RGBA", (size[0] * SCALE, size[1] * SCALE), (0, 0, 0, 0))


def s(*values):
    return [v * SCALE for v in values]


def cut_shape(size, cut=10, inset=0.5):
    """The game's panel outline: the top left and bottom right corners are cut."""
    w, h = size
    points = [(inset + cut, inset), (w - inset, inset), (w - inset, h - inset - cut),
              (w - inset - cut, h - inset), (inset, h - inset), (inset, inset + cut)]
    return [(x * SCALE, y * SCALE) for x, y in points]


def gradient(size, left, right):
    w, h = size[0] * SCALE, size[1] * SCALE
    strip = Image.new("RGBA", (w, 1))
    strip.putdata([tuple(round(a + (b - a) * x / max(1, w - 1)) for a, b in zip(left, right)) for x in range(w)])
    return strip.resize((w, h))


def fill_shape(image, size, left, right):
    mask = Image.new("L", image.size, 0)
    ImageDraw.Draw(mask).polygon(cut_shape(size), fill=255)
    layer = Image.new("RGBA", image.size, (0, 0, 0, 0))
    layer.paste(gradient(size, left, right), (0, 0), mask)
    image.alpha_composite(layer)


def outline(image, size, color, width=1, inset=0.5):
    points = cut_shape(size, inset=inset)
    ImageDraw.Draw(image).line(points + points[:1], fill=color, width=width * SCALE, joint="curve")


def glow(image, draw_shape, color, radius=5):
    layer = Image.new("RGBA", image.size, (0, 0, 0, 0))
    draw_shape(ImageDraw.Draw(layer), color)
    image.alpha_composite(layer.filter(ImageFilter.GaussianBlur(radius * SCALE)))


def stroke(draw, points, color, width):
    """A Lucide style stroke: round joints and round ends."""
    scaled = [(x * SCALE, y * SCALE) for x, y in points]
    draw.line(scaled, fill=color, width=round(width * SCALE), joint="curve")
    radius = width * SCALE / 2
    for x, y in (scaled[0], scaled[-1]):
        draw.ellipse((x - radius, y - radius, x + radius, y + radius), fill=color)


def lucide(points, centre, size):
    """Maps points of a 24x24 Lucide icon around a centre."""
    return [(centre[0] + (x - 12) * size / 24, centre[1] + (y - 12) * size / 24) for x, y in points]


def check_badge(image, color):
    draw = ImageDraw.Draw(image)
    cx, cy = BADGE
    glow(image, lambda d, c: d.ellipse(s(cx - 16, cy - 16, cx + 16, cy + 16), fill=c), color + (130,), 6)
    draw.ellipse(s(cx - 14, cy - 14, cx + 14, cy + 14), fill=color + (255,))
    stroke(draw, lucide([(20, 6), (9, 17), (4, 12)], BADGE, 20), (6, 40, 22, 255), 3)


def waiting_badge(image):
    draw = ImageDraw.Draw(image)
    cx, cy = BADGE
    for i in range(10):
        draw.arc(s(cx - 13, cy - 13, cx + 13, cy + 13), i * 36, i * 36 + 20, fill=GREY + (200,), width=2 * SCALE)
    stroke(draw, lucide([(12, 6), (12, 12), (16, 14)], BADGE, 20), GREY + (220,), 2)


def cross_badge(image):
    draw = ImageDraw.Draw(image)
    cx, cy = BADGE
    draw.ellipse(s(cx - 14, cy - 14, cx + 14, cy + 14), fill=RED + (255,))
    for a, b in (((18, 6), (6, 18)), ((6, 6), (18, 18))):
        stroke(draw, lucide([a, b], BADGE, 18), (60, 8, 4, 255), 3)


def crown_badge(image):
    draw = ImageDraw.Draw(image)
    cx, cy = BADGE
    glow(image, lambda d, c: d.ellipse(s(cx - 15, cy - 15, cx + 15, cy + 15), fill=c), GOLD + (90,), 7)
    crown = [(2, 6), (7, 11), (12, 3), (17, 11), (22, 6), (20, 18), (4, 18), (2, 6)]
    draw.polygon([(x * SCALE, y * SCALE) for x, y in lucide(crown, BADGE, 28)], fill=GOLD + (255,))
    stroke(draw, lucide([(5, 22), (19, 22)], BADGE, 28), GOLD + (255,), 2.5)


def avatar_frame(image, color):
    draw = ImageDraw.Draw(image)
    draw.rectangle(s(*AVATAR_BOX), fill=(0, 14, 30, 200), outline=color + (230,), width=2 * SCALE)


def card(fill_left, fill_right, edge, frame, accent=None):
    image = canvas(CARD)
    fill_shape(image, CARD, fill_left, fill_right)
    outline(image, CARD, edge)
    if accent:
        ImageDraw.Draw(image).rectangle(s(1, 10, 4, CARD[1] - 2), fill=accent + (255,))
    avatar_frame(image, frame)
    return image


def card_empty():
    image = canvas(CARD)
    fill_shape(image, CARD, (0, 22, 44, 90), (0, 22, 44, 50))
    draw = ImageDraw.Draw(image)
    for x in range(12, CARD[0] - 14, 14):
        draw.line(s(x, 1, x + 7, 1), fill=GREY + (110,), width=SCALE)
        draw.line(s(x - 4, CARD[1] - 1, x + 3, CARD[1] - 1), fill=GREY + (110,), width=SCALE)
    for y in range(14, CARD[1] - 6, 12):
        draw.line(s(1, y, 1, y + 6), fill=GREY + (110,), width=SCALE)
        draw.line(s(CARD[0] - 1, y - 6, CARD[0] - 1, y), fill=GREY + (110,), width=SCALE)
    for x in range(AVATAR_BOX[0], AVATAR_BOX[2] - 4, 12):
        for y in (AVATAR_BOX[1], AVATAR_BOX[3]):
            draw.line(s(x, y, x + 6, y), fill=GREY + (120,), width=SCALE)
    for y in range(AVATAR_BOX[1], AVATAR_BOX[3] - 4, 12):
        for x in (AVATAR_BOX[0], AVATAR_BOX[2]):
            draw.line(s(x, y, x, y + 6), fill=GREY + (120,), width=SCALE)
    stroke(draw, [(40, 28), (40, 44)], GREY + (170,), 2.5)
    stroke(draw, [(32, 36), (48, 36)], GREY + (170,), 2.5)
    return image


def card_player():
    return card((8, 74, 130, 220), (4, 44, 84, 190), BLUE + (110,), BLUE)


def card_host():
    image = card((30, 80, 122, 230), (44, 52, 62, 200), GOLD + (150,), GOLD, GOLD)
    crown_badge(image)
    return image


def card_ready():
    image = card((8, 92, 96, 230), (4, 56, 66, 200), GREEN + (210,), GREEN, GREEN)
    glow(image, lambda d, c: d.line(cut_shape(CARD, inset=2), fill=c, width=3 * SCALE), GREEN + (110,), 4)
    check_badge(image, GREEN)
    return image


def card_waiting():
    image = card_player()
    waiting_badge(image)
    return image


def card_failed():
    image = card((88, 30, 40, 230), (50, 18, 30, 200), RED + (210,), RED, RED)
    cross_badge(image)
    return image


def card_ended():
    """The one card of a session that is over: no player, so an unplugged plug takes the avatar's place."""
    image = canvas(CARD)
    fill_shape(image, CARD, (88, 30, 40, 230), (50, 18, 30, 200))
    outline(image, CARD, RED + (210,))
    ImageDraw.Draw(image).rectangle(s(1, 10, 4, CARD[1] - 2), fill=RED + (255,))
    centre = ((AVATAR_BOX[0] + AVATAR_BOX[2]) / 2, (AVATAR_BOX[1] + AVATAR_BOX[3]) / 2)
    glow(image, lambda d, c: d.ellipse(s(centre[0] - 20, centre[1] - 20, centre[0] + 20, centre[1] + 20), fill=c),
         RED + (90,), 9)
    draw = ImageDraw.Draw(image)
    # Lucide "unplug".
    for points in (
            [(19, 5), (22, 2)],
            [(2, 22), (5, 19)],
            [(6.3, 20.3), (7.1, 20.8), (8, 21), (8.9, 20.8), (9.7, 20.3), (12, 18), (6, 12), (3.7, 14.3),
             (3.2, 15.1), (3, 16), (3.2, 16.9), (3.7, 17.7), (6.3, 20.3)],
            [(7.5, 13.5), (10, 11)],
            [(10.5, 16.5), (13, 14)],
            [(12, 6), (18, 12), (20.3, 9.7), (20.8, 8.9), (21, 8), (20.8, 7.1), (20.3, 6.3), (17.7, 3.7),
             (16.9, 3.2), (16, 3), (15.1, 3.2), (14.3, 3.7), (12, 6)]):
        stroke(draw, lucide(points, centre, 36), (255, 178, 168, 255), 2.5)
    return image


def card_loading(step):
    image = card_player()
    draw = ImageDraw.Draw(image)
    left, right, top = 84, 376, 57
    draw.rounded_rectangle(s(left, top, right, top + 8), radius=4 * SCALE, fill=(0, 12, 26, 220))
    if step:
        end = left + (right - left) * step / LOAD_STEPS
        glow(image, lambda d, c: d.ellipse(s(end - 9, top - 5, end + 9, top + 13), fill=c), BLUE + (170,), 4)
        draw.rounded_rectangle(s(left, top, max(left + 8, end), top + 8), radius=4 * SCALE, fill=BLUE + (255,))
        draw.rounded_rectangle(s(left + 2, top + 1, max(left + 6, end - 2), top + 3), radius=SCALE,
                               fill=(210, 240, 255, 190))
    return image


def card_flash(frame):
    """A light sweeping over the card while a player joins."""
    image = card_player()
    centre = CARD[0] * (frame + 0.5) / FLASH_FRAMES
    strength = [200, 190, 150, 90][frame]
    band = Image.new("RGBA", image.size, (0, 0, 0, 0))
    ImageDraw.Draw(band).polygon([(x * SCALE, y * SCALE) for x, y in
                                  [(centre - 20, 0), (centre + 46, 0), (centre + 16, CARD[1]), (centre - 50, CARD[1])]],
                                 fill=(190, 232, 255, strength))
    mask = Image.new("L", image.size, 0)
    ImageDraw.Draw(mask).polygon(cut_shape(CARD), fill=255)
    clipped = Image.new("RGBA", image.size, (0, 0, 0, 0))
    clipped.paste(band.filter(ImageFilter.GaussianBlur(8 * SCALE)), (0, 0), mask)
    image.alpha_composite(clipped)
    outline(image, CARD, (200, 236, 255, strength), 2, 1)
    return image


def spinner(frame):
    image = canvas((48, 48))
    draw = ImageDraw.Draw(image)
    for dot in range(8):
        age = (frame * 8 / SPIN_FRAMES - dot) % 8
        alpha = round(255 - age * 27)
        angle = dot * math.tau / 8 - math.tau / 4
        x, y, radius = 24 + 17 * math.cos(angle), 24 + 17 * math.sin(angle), 4.6 - age * 0.3
        draw.ellipse(s(x - radius, y - radius, x + radius, y + radius), fill=(170, 220, 255, alpha))
    return image


def bar(step):
    size = (392, 14)
    image = canvas(size)
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle(s(0.5, 1.5, size[0] - 0.5, 12.5), radius=5 * SCALE, fill=(0, 12, 26, 230),
                           outline=BLUE + (110,), width=SCALE)
    if step:
        end = max(12, size[0] * step / BAR_STEPS)
        glow(image, lambda d, c: d.ellipse(s(end - 14, -4, end + 6, 18), fill=c), BLUE + (200,), 4)
        draw.rounded_rectangle(s(2, 3, end - 2, 11), radius=4 * SCALE, fill=BLUE + (255,))
        draw.rounded_rectangle(s(5, 4, end - 5, 6), radius=SCALE, fill=(220, 244, 255, 200))
    return image


def button_glow(frame):
    """A green halo around the primary button; the frames breathe in and out."""
    size = (280, 68)
    image = canvas(size)
    strength = round(70 + 185 * (0.5 - 0.5 * math.cos(frame * math.tau / GLOW_FRAMES)))
    glow(image, lambda d, c: d.rounded_rectangle(s(3, 3, size[0] - 3, size[1] - 3), radius=8 * SCALE, outline=c, width=7 * SCALE),
         GREEN + (strength,), 2)
    ImageDraw.Draw(image).rectangle(s(6, 6, size[0] - 6, size[1] - 6), outline=GREEN + (strength,), width=2 * SCALE)
    return image


def sprites():
    yield "card_empty", card_empty()
    yield "card_player", card_player()
    yield "card_host", card_host()
    yield "card_ready", card_ready()
    yield "card_waiting", card_waiting()
    yield "card_failed", card_failed()
    yield "card_ended", card_ended()
    for step in range(LOAD_STEPS + 1):
        yield f"card_load_{step:02}", card_loading(step)
    for frame in range(FLASH_FRAMES):
        yield f"card_flash_{frame}", card_flash(frame)
    for frame in range(SPIN_FRAMES):
        yield f"spin_{frame:02}", spinner(frame)
    for step in range(BAR_STEPS + 1):
        yield f"bar_{step:02}", bar(step)
    for frame in range(GLOW_FRAMES):
        yield f"glow_{frame}", button_glow(frame)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    count = total = 0
    for name, image in sprites():
        target = OUT / f"{name}.png"
        image.resize((image.width // SCALE, image.height // SCALE), Image.LANCZOS).save(target, optimize=True)
        count += 1
        total += target.stat().st_size
    print(f"info: wrote {count} sprites, {total} bytes, to {OUT}")


if __name__ == "__main__":
    main()

"""
Tower Dash - procedural pixel-art asset generator.

Run:  python generate_assets.py
Writes every PNG the game needs into assets/textures/.

Everything is drawn pixel-by-pixel with Pillow using small palettes, shading,
noise and a 1px dark outline pass, so the results look like hand-made pixel
art rather than flat boxes. All randomness is seeded -> output is deterministic.
"""
import math
import os
import random

from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "textures")
os.makedirs(OUT, exist_ok=True)

TILE = 32
OUTLINE = (22, 16, 24, 255)


# --------------------------------------------------------------------------- #
# Small drawing helpers
# --------------------------------------------------------------------------- #
def C(r, g, b, a=255):
    return (int(r), int(g), int(b), int(a))


def shade(c, f, a=None):
    return C(min(255, max(0, c[0] * f)), min(255, max(0, c[1] * f)),
             min(255, max(0, c[2] * f)), c[3] if a is None else a)


def mix(c1, c2, t, a=None):
    return C(c1[0] + (c2[0] - c1[0]) * t, c1[1] + (c2[1] - c1[1]) * t,
             c1[2] + (c2[2] - c1[2]) * t, (c1[3] + (c2[3] - c1[3]) * t) if a is None else a)


def new(w, h, col=(0, 0, 0, 0)):
    return Image.new("RGBA", (w, h), col)


def px(img, x, y, c):
    if 0 <= x < img.width and 0 <= y < img.height:
        img.putpixel((int(x), int(y)), c)


def blend_px(img, x, y, c):
    """Alpha-blend colour c onto the pixel."""
    if not (0 <= x < img.width and 0 <= y < img.height):
        return
    x, y = int(x), int(y)
    d = img.getpixel((x, y))
    a = c[3] / 255.0
    na = a + d[3] / 255.0 * (1 - a)
    if na <= 0:
        return
    out = [(c[i] * a + d[i] * d[3] / 255.0 * (1 - a)) / na for i in range(3)]
    img.putpixel((x, y), C(out[0], out[1], out[2], na * 255))


def rect(img, x0, y0, x1, y1, c):
    """Filled rectangle, inclusive coordinates."""
    if x1 < x0 or y1 < y0:
        return
    ImageDraw.Draw(img).rectangle([x0, y0, x1, y1], fill=c)


def hline(img, x0, x1, y, c):
    rect(img, x0, y, x1, y, c)


def vline(img, x, y0, y1, c):
    rect(img, x, y0, x, y1, c)


def line(img, p0, p1, c, w=1):
    ImageDraw.Draw(img).line([p0, p1], fill=c, width=w)


def disc(img, cx, cy, r, c):
    ImageDraw.Draw(img).ellipse([cx - r, cy - r, cx + r, cy + r], fill=c)


def noise_rect(img, x0, y0, x1, y1, base, amt, rng, alpha=255):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            f = 1.0 + rng.uniform(-amt, amt)
            px(img, x, y, shade(base, f, alpha))


def glow(img, cx, cy, r, c, strength=0.55):
    """Soft radial additive-ish glow (alpha blended)."""
    for y in range(int(cy - r), int(cy + r) + 1):
        for x in range(int(cx - r), int(cx + r) + 1):
            d = math.hypot(x - cx, y - cy) / r
            if d < 1:
                a = (1 - d) ** 2 * strength
                blend_px(img, x, y, C(c[0], c[1], c[2], a * 255))


def outline_region(img, x0, y0, w, h, col=OUTLINE, min_alpha=200):
    """1px outline around opaque pixels, confined to a frame region."""
    src = img.crop((x0, y0, x0 + w, y0 + h))
    pix = src.load()
    out = []
    for y in range(h):
        for x in range(w):
            if pix[x, y][3] != 0:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < w and 0 <= ny < h and pix[nx, ny][3] >= min_alpha:
                    out.append((x, y))
                    break
    for x, y in out:
        img.putpixel((x0 + x, y0 + y), col)


def rivet(img, x, y, base):
    px(img, x, y, shade(base, 1.5))
    px(img, x + 1, y, shade(base, 1.1))
    px(img, x, y + 1, shade(base, 0.9))
    px(img, x + 1, y + 1, shade(base, 0.55))


def save(img, name):
    path = os.path.join(OUT, name)
    img.save(path)
    print(f"  wrote {name:28s} {img.width}x{img.height}")


# --------------------------------------------------------------------------- #
# The SteamMan player character (48x48 frames, feet on row 46)
# --------------------------------------------------------------------------- #
PAL = dict(
    coat=C(122, 74, 38), coat_d=C(84, 48, 24), coat_l=C(164, 106, 58),
    pants=C(62, 54, 74), pants_d=C(42, 36, 52),
    boot=C(48, 32, 24), boot_l=C(92, 64, 44),
    skin=C(234, 186, 142), skin_d=C(196, 140, 100),
    hat=C(42, 38, 48), hat_l=C(70, 64, 80), band=C(156, 42, 42),
    brass=C(204, 162, 66), brass_d=C(140, 100, 38), brass_l=C(252, 218, 124),
    lens=C(96, 226, 236), glove=C(92, 62, 40), hair=C(70, 44, 28),
    stache=C(110, 70, 40),
)


def limb(img, p0, p1, p2, c, w):
    line(img, p0, p1, c, w)
    line(img, p1, p2, c, w)
    disc(img, p1[0], p1[1], (w - 1) / 2, c)


def draw_leg(img, ox, oy, hip, foot, front=True):
    hx, hy = hip
    fx, fy = foot
    # knee bends forward (to the right) proportional to how short the leg is
    length = math.hypot(fx - hx, fy - hy)
    bend = max(0.0, (13 - length)) * 0.9 + 1
    kx = (hx + fx) / 2 + bend
    ky = (hy + fy) / 2
    col = PAL["pants"] if front else PAL["pants_d"]
    limb(img, (ox + hx, oy + hy), (ox + kx, oy + ky), (ox + fx, oy + fy - 2), col, 4)
    # boot: toe points right
    bc = PAL["boot"] if front else shade(PAL["boot"], 0.8)
    rect(img, ox + fx - 2, oy + fy - 3, ox + fx + 3, oy + fy, bc)
    hline(img, ox + fx - 2, ox + fx + 2, oy + fy - 3, PAL["boot_l"])
    px(img, ox + fx + 3, oy + fy - 1, PAL["boot_l"])


def draw_arm(img, ox, oy, shoulder, hand, front=True):
    sx, sy = shoulder
    hx, hy = hand
    ex = (sx + hx) / 2 - 1
    ey = (sy + hy) / 2 + 1
    col = PAL["coat"] if front else PAL["coat_d"]
    limb(img, (ox + sx, oy + sy), (ox + ex, oy + ey), (ox + hx, oy + hy), col, 3)
    rect(img, ox + hx - 1, oy + hy - 1, ox + hx + 1, oy + hy + 1, PAL["glove"])


def draw_man(img, ox, oy, pose):
    """Side view, facing right. pose keys: bob, crouch, lean, feet, hands, back."""
    bob = pose.get("bob", 0)
    cr = pose.get("crouch", 0)
    lean = pose.get("lean", 0)
    feet = pose.get("feet", [(21, 46), (27, 46)])
    hands = pose.get("hands", [(20, 33), (28, 33)])
    if pose.get("back"):
        return draw_man_back(img, ox, oy, pose)

    hip_y = 34 + cr
    sh_y = 23 + bob + cr
    head_t = 13 + bob + cr
    bx = 24 + lean  # upper body x centre

    # back arm (behind everything)
    draw_arm(img, ox, oy, (bx - 2, sh_y + 2), hands[0], front=False)

    # backpack boiler
    pk = bx - 10
    rect(img, ox + pk, oy + sh_y, ox + pk + 5, oy + sh_y + 10, PAL["brass"])
    vline(img, ox + pk, oy + sh_y, oy + sh_y + 10, PAL["brass_l"])
    vline(img, ox + pk + 5, oy + sh_y, oy + sh_y + 10, PAL["brass_d"])
    hline(img, ox + pk, ox + pk + 5, oy + sh_y + 4, PAL["brass_d"])
    rivet(img, ox + pk + 2, oy + sh_y + 7, PAL["brass"])
    # exhaust pipe
    vline(img, ox + pk + 1, oy + sh_y - 5, oy + sh_y - 1, PAL["brass_d"])
    vline(img, ox + pk + 2, oy + sh_y - 5, oy + sh_y - 1, PAL["brass_l"])
    hline(img, ox + pk, ox + pk + 3, oy + sh_y - 6, PAL["brass_d"])

    # back leg then torso then front leg
    draw_leg(img, ox, oy, (22 + lean // 2, hip_y), feet[0], front=False)

    # coat (torso + tails)
    top = sh_y
    for y in range(top, hip_y + 4):
        t = (y - top) / max(1, hip_y + 3 - top)
        half = 5 + int(t * 2)
        x_shift = int((1 - t) * lean)
        for x in range(24 - half + x_shift, 24 + half + x_shift + 1):
            c = PAL["coat"]
            if x <= 24 - half + x_shift + 1:
                c = PAL["coat_d"]
            elif x >= 24 + half + x_shift - 1:
                c = PAL["coat_l"]
            px(img, ox + x, oy + y, c)
    # lapel, buttons, belt
    vline(img, ox + bx + 2, oy + top + 1, oy + hip_y - 2, PAL["coat_d"])
    px(img, ox + bx + 3, oy + top + 4, PAL["brass_l"])
    px(img, ox + bx + 3, oy + top + 7, PAL["brass_l"])
    hline(img, ox + 19 + lean // 2, ox + 29 + lean // 2, oy + hip_y - 1, PAL["boot"])
    rect(img, ox + 24 + lean // 2, oy + hip_y - 2, ox + 25 + lean // 2, oy + hip_y, PAL["brass"])
    # backpack strap
    line(img, (ox + bx - 4, oy + top), (ox + bx - 1, oy + hip_y - 2), PAL["boot"])

    draw_leg(img, ox, oy, (25 + lean // 2, hip_y), feet[1], front=True)

    # head
    hx0 = bx - 4
    rect(img, ox + hx0, oy + head_t, ox + hx0 + 8, oy + head_t + 8, PAL["skin"])
    vline(img, ox + hx0, oy + head_t, oy + head_t + 8, PAL["skin_d"])
    rect(img, ox + hx0, oy + head_t, ox + hx0 + 2, oy + head_t + 3, PAL["hair"])  # hair at back
    px(img, ox + hx0 + 6, oy + head_t + 3, OUTLINE)  # eye
    px(img, ox + hx0 + 9, oy + head_t + 4, PAL["skin_d"])  # nose
    hline(img, ox + hx0 + 5, ox + hx0 + 8, oy + head_t + 6, PAL["stache"])
    px(img, ox + hx0 + 4, oy + head_t + 7, PAL["stache"])
    # collar
    hline(img, ox + hx0 + 1, ox + hx0 + 7, oy + head_t + 9, PAL["coat_d"])

    # top hat
    rect(img, ox + hx0 - 2, oy + head_t - 2, ox + hx0 + 10, oy + head_t - 1, PAL["hat"])
    rect(img, ox + hx0, oy + head_t - 9, ox + hx0 + 8, oy + head_t - 3, PAL["hat"])
    vline(img, ox + hx0 + 7, oy + head_t - 9, oy + head_t - 3, PAL["hat_l"])
    hline(img, ox + hx0, ox + hx0 + 8, oy + head_t - 4, PAL["band"])
    # goggles strapped on the hat
    rect(img, ox + hx0 + 4, oy + head_t - 7, ox + hx0 + 7, oy + head_t - 4, PAL["brass"])
    rect(img, ox + hx0 + 5, oy + head_t - 6, ox + hx0 + 6, oy + head_t - 5, PAL["lens"])
    px(img, ox + hx0 + 5, oy + head_t - 6, C(220, 255, 255))

    # front arm last
    draw_arm(img, ox, oy, (bx + 1, sh_y + 2), hands[1], front=True)


def draw_man_back(img, ox, oy, pose):
    """Back view used for ladder climbing."""
    bob = pose.get("bob", 0)
    feet = pose.get("feet", [(20, 46), (28, 46)])
    hands = pose.get("hands", [(17, 14), (31, 14)])
    hip_y = 34
    sh_y = 23 + bob
    head_t = 13 + bob
    # arms behind torso edges
    for i, sx in enumerate((19, 29)):
        draw_arm(img, ox, oy, (sx, sh_y + 2), hands[i], front=True)
    # legs
    for i, hx in enumerate((21, 27)):
        fx, fy = feet[i]
        line(img, (ox + hx, oy + hip_y), (ox + fx, oy + fy - 2), PAL["pants"], 4)
        rect(img, ox + fx - 2, oy + fy - 3, ox + fx + 2, oy + fy, PAL["boot"])
        hline(img, ox + fx - 2, ox + fx + 2, oy + fy - 3, PAL["boot_l"])
    # coat back
    for y in range(sh_y, hip_y + 4):
        t = (y - sh_y) / max(1, hip_y + 3 - sh_y)
        half = 5 + int(t * 2)
        for x in range(24 - half, 24 + half + 1):
            c = PAL["coat"]
            if x <= 24 - half:
                c = PAL["coat_d"]
            elif x >= 24 + half:
                c = PAL["coat_l"]
            px(img, ox + x, oy + y, c)
    vline(img, ox + 24, oy + hip_y - 3, oy + hip_y + 3, PAL["coat_d"])  # coat split
    # big backpack boiler centred
    rect(img, ox + 19, oy + sh_y + 1, ox + 29, oy + sh_y + 11, PAL["brass"])
    vline(img, ox + 19, oy + sh_y + 1, oy + sh_y + 11, PAL["brass_l"])
    vline(img, ox + 29, oy + sh_y + 1, oy + sh_y + 11, PAL["brass_d"])
    hline(img, ox + 19, ox + 29, oy + sh_y + 4, PAL["brass_d"])
    hline(img, ox + 19, ox + 29, oy + sh_y + 9, PAL["brass_d"])
    disc(img, ox + 24, oy + sh_y + 7, 1, PAL["lens"])
    for rx in (20, 28):
        rivet(img, ox + rx, oy + sh_y + 2, PAL["brass"])
    vline(img, ox + 21, oy + sh_y - 4, oy + sh_y, PAL["brass_d"])
    vline(img, ox + 27, oy + sh_y - 4, oy + sh_y, PAL["brass_d"])
    # head (back of)
    rect(img, ox + 20, oy + head_t, ox + 28, oy + head_t + 8, PAL["hair"])
    rect(img, ox + 21, oy + head_t + 6, ox + 27, oy + head_t + 8, PAL["skin_d"])
    rect(img, ox + 18, oy + head_t - 2, ox + 30, oy + head_t - 1, PAL["hat"])
    rect(img, ox + 20, oy + head_t - 9, ox + 28, oy + head_t - 3, PAL["hat"])
    hline(img, ox + 20, ox + 28, oy + head_t - 4, PAL["band"])
    hline(img, ox + 20, ox + 28, oy + head_t - 6, PAL["brass_d"])  # goggle strap


def steam_puff(img, cx, cy, r, alpha):
    for y in range(int(cy - r), int(cy + r) + 1):
        for x in range(int(cx - r), int(cx + r) + 1):
            d = math.hypot(x - cx, y - cy)
            if d <= r:
                shade_f = 0.85 + 0.15 * (1 - (y - (cy - r)) / (2 * r + 1))
                blend_px(img, x, y, C(235 * shade_f, 240 * shade_f, 245 * shade_f, alpha))


def sheet(frames, poses, name, outline=True, post=None):
    img = new(48 * frames, 48)
    for i, pose in enumerate(poses):
        draw_man(img, i * 48, 0, pose)
        if outline:
            outline_region(img, i * 48, 0, 48, 48)
        if post:
            post(img, i)
    save(img, name)


def gen_player():
    # Idle: subtle breathing bob
    idle = []
    for b in (0, 0, 1, 1):
        idle.append(dict(bob=b, feet=[(21, 46), (27, 46)], hands=[(20, 33 + b), (28, 33 + b)]))
    sheet(4, idle, "SteamMan_idle.png")

    # Run: 6-frame cycle, legs and arms swing in opposition
    run = []
    for i in range(6):
        ph = i / 6 * 2 * math.pi
        fa = (24 + 8 * math.sin(ph), 46 - max(0, 4 * math.cos(ph)))
        fb = (24 + 8 * math.sin(ph + math.pi), 46 - max(0, 4 * math.cos(ph + math.pi)))
        ha = (24 - 6 * math.sin(ph), 31 + abs(2 * math.cos(ph)))
        hb = (24 + 6 * math.sin(ph), 31 + abs(2 * math.cos(ph)))
        bob = 1 if i in (1, 4) else 0
        run.append(dict(bob=bob, lean=1, feet=[(round(fa[0]), round(fa[1])), (round(fb[0]), round(fb[1]))],
                        hands=[(round(ha[0]), round(ha[1])), (round(hb[0]), round(hb[1]))]))
    sheet(6, run, "SteamMan_run.png")

    # Jump: crouch/launch, rise, apex, landing
    jump = [
        dict(crouch=3, feet=[(20, 46), (28, 46)], hands=[(17, 34), (22, 35)]),
        dict(bob=-1, feet=[(21, 44), (27, 41)], hands=[(19, 19), (31, 17)]),
        dict(feet=[(19, 42), (29, 44)], hands=[(15, 26), (34, 25)]),
        dict(crouch=2, feet=[(19, 46), (29, 46)], hands=[(21, 36), (31, 34)]),
    ]
    sheet(4, jump, "SteamMan_jump.png")

    # Climb (back view): alternating hands and knees
    climb = [
        dict(back=True, hands=[(17, 11), (31, 20)], feet=[(20, 42), (28, 46)]),
        dict(back=True, bob=1, hands=[(17, 15), (31, 15)], feet=[(20, 44), (28, 44)]),
        dict(back=True, hands=[(17, 20), (31, 11)], feet=[(20, 46), (28, 42)]),
        dict(back=True, bob=1, hands=[(17, 15), (31, 15)], feet=[(20, 44), (28, 44)]),
    ]
    sheet(4, climb, "SteamMan_climb.png")

    # Dash: strong lean, speed streaks
    def streaks(img, i):
        for k, y in enumerate((24, 30, 36, 41)):
            x0 = i * 48 + 1 + (k % 2) * 3 + i * 2
            for x in range(x0, x0 + 9 - k):
                blend_px(img, x, y, C(160, 240, 255, 200 - (x - x0) * 12))
    dash = [
        dict(lean=3, crouch=1, feet=[(15, 45), (33, 46)], hands=[(14, 28), (17, 31)]),
        dict(lean=3, crouch=1, feet=[(16, 44), (34, 46)], hands=[(13, 27), (18, 30)]),
    ]
    sheet(2, dash, "SteamMan_dash.png", post=streaks)

    # Wall slide: pressed against a wall on the right
    wall = [
        dict(lean=2, feet=[(24, 46), (33, 41)], hands=[(33, 15), (31, 27)]),
        dict(lean=2, bob=1, feet=[(24, 46), (33, 42)], hands=[(33, 17), (31, 28)]),
    ]
    sheet(2, wall, "SteamMan_wall.png")

    # Death: body bursts into steam
    img = new(48 * 4, 48)
    rng = random.Random(7)
    for i in range(4):
        tmp = new(48, 48)
        draw_man(tmp, 0, 0, dict(crouch=i, feet=[(20, 46), (28, 46)], hands=[(15 - i, 24 - i * 2), (33 + i, 22 - i * 2)]))
        outline_region(tmp, 0, 0, 48, 48)
        if i > 0:
            alpha = [255, 190, 110, 30][i]
            a = tmp.getchannel("A").point(lambda v, al=alpha: v * al // 255)
            tmp.putalpha(a)
        img.alpha_composite(tmp, (i * 48, 0))
        for _ in range(3 + i * 5):
            cx = i * 48 + 24 + rng.uniform(-6 - i * 4, 6 + i * 4)
            cy = 30 + rng.uniform(-10 - i * 3, 12)
            steam_puff(img, cx, cy, 2 + i + rng.random() * 2, 120 + i * 30)
    save(img, "SteamMan_death.png")


# --------------------------------------------------------------------------- #
# Tilesets (32x32 tiles, 8 columns x 5 rows) - one per theme
# --------------------------------------------------------------------------- #
THEMES = {
    "factory": dict(
        wall=C(66, 76, 62), wall_d=C(48, 56, 46), seam=C(36, 42, 36),
        metal=C(118, 126, 134), metal_l=C(176, 184, 192), metal_d=C(68, 72, 82),
        accent=C(90, 240, 214), hazard=C(232, 190, 44), rust=C(140, 74, 42),
        pipe=C(104, 116, 98), deco=C(60, 200, 120), solid=C(84, 88, 80),
    ),
    "foundry": dict(
        wall=C(86, 58, 46), wall_d=C(62, 40, 32), seam=C(44, 28, 22),
        metal=C(126, 108, 98), metal_l=C(184, 162, 146), metal_d=C(74, 60, 54),
        accent=C(255, 150, 40), hazard=C(240, 170, 30), rust=C(164, 70, 30),
        pipe=C(130, 90, 70), deco=C(255, 120, 30), solid=C(96, 70, 60),
    ),
    "server": dict(
        wall=C(34, 44, 72), wall_d=C(24, 30, 54), seam=C(16, 20, 38),
        metal=C(96, 108, 138), metal_l=C(156, 170, 204), metal_d=C(56, 62, 86),
        accent=C(80, 170, 255), hazard=C(250, 210, 60), rust=C(70, 60, 110),
        pipe=C(70, 86, 120), deco=C(60, 255, 140), solid=C(58, 66, 96),
    ),
}


def t_origin(idx):
    return (idx % 8) * TILE, (idx // 8) * TILE


def wall_panel(img, ox, oy, T, rng, variant):
    noise_rect(img, ox, oy, ox + 31, oy + 31, T["wall"], 0.06, rng)
    # vertical plate seams + horizontal seam
    hline(img, ox, ox + 31, oy + 15, T["seam"])
    hline(img, ox, ox + 31, oy + 16, shade(T["wall"], 1.12))
    vline(img, ox + 31, oy, oy + 31, T["seam"])
    vline(img, ox, oy, oy + 31, shade(T["wall"], 1.1))
    for (rx, ry) in ((3, 3), (27, 3), (3, 19), (27, 19)):
        rivet(img, ox + rx, oy + ry, T["wall"])
    if variant == 1:  # grime / rust streaks
        for _ in range(4):
            x = ox + rng.randint(4, 27)
            y0 = oy + rng.randint(0, 12)
            for y in range(y0, y0 + rng.randint(6, 16)):
                blend_px(img, x, y, shade(T["rust"], 1, 90))
                blend_px(img, x + 1, y, shade(T["rust"], 0.8, 50))
    elif variant == 2:  # vent slats
        rect(img, ox + 8, oy + 20, ox + 23, oy + 28, T["seam"])
        for y in range(21, 28, 2):
            hline(img, ox + 9, ox + 22, oy + y, T["wall_d"])
    elif variant == 3:  # caution placard
        rect(img, ox + 9, oy + 4, ox + 22, oy + 12, T["hazard"])
        for k in range(0, 14, 4):
            line(img, (ox + 9 + k, oy + 12), (ox + 13 + k, oy + 4), OUTLINE)
        rect(img, ox + 9, oy + 4, ox + 22, oy + 4, shade(T["hazard"], 1.2))


def gen_tileset(name, T):
    rng = random.Random(sum(ord(ch) for ch in name))  # deterministic (str hash is salted)
    img = new(8 * TILE, 5 * TILE)

    # 0..2 plain wall variants, 7 placard
    for idx, var in ((0, 0), (1, 1), (2, 2), (7, 3)):
        ox, oy = t_origin(idx)
        wall_panel(img, ox, oy, T, rng, var)

    # 3 ceiling light bar
    ox, oy = t_origin(3)
    wall_panel(img, ox, oy, T, rng, 0)
    rect(img, ox + 2, oy, ox + 29, oy + 4, T["metal_d"])
    rect(img, ox + 4, oy + 5, ox + 27, oy + 7, T["accent"])
    hline(img, ox + 4, ox + 27, oy + 5, C(240, 255, 255))
    for y in range(8, 32):
        a = max(0, 120 - (y - 8) * 6)
        for x in range(ox + 2 + (y - 8) // 4, ox + 30 - (y - 8) // 4):
            blend_px(img, x, oy + y, shade(T["accent"], 1, a))

    # 4 horizontal pipe, 5 vertical pipe
    ox, oy = t_origin(4)
    wall_panel(img, ox, oy, T, rng, 0)
    for y in range(8, 18):
        t = (y - 8) / 9
        hline(img, ox, ox + 31, oy + y, shade(T["pipe"], 1.35 - t * 0.8))
    rect(img, ox + 12, oy + 6, ox + 17, oy + 19, shade(T["pipe"], 0.8))
    vline(img, ox + 13, oy + 6, oy + 19, shade(T["pipe"], 1.3))
    blend_px(img, ox + 20, oy + 16, shade(T["rust"], 1, 160))
    ox, oy = t_origin(5)
    wall_panel(img, ox, oy, T, rng, 1)
    for x in range(10, 20):
        t = (x - 10) / 9
        vline(img, ox + x, oy, oy + 31, shade(T["pipe"], 1.35 - t * 0.8))
    rect(img, ox + 8, oy + 12, ox + 21, oy + 16, shade(T["pipe"], 0.75))
    hline(img, ox + 8, ox + 21, oy + 12, shade(T["pipe"], 1.2))
    disc(img, ox + 15, oy + 23, 3, T["rust"])  # valve wheel
    disc(img, ox + 15, oy + 23, 1, T["pipe"])

    # 6 theme machine (terminal / crucible / server rack) on the floor
    ox, oy = t_origin(6)
    wall_panel(img, ox, oy, T, rng, 0)
    if name == "server":
        rect(img, ox + 4, oy + 2, ox + 27, oy + 31, C(20, 24, 34))
        for k in range(6):
            y = oy + 4 + k * 5
            rect(img, ox + 6, y, ox + 25, y + 3, C(40, 46, 64))
            for j in range(4):
                c = [C(60, 255, 140), C(80, 170, 255), C(255, 80, 80), C(60, 255, 140)][(k + j) % 4]
                px(img, ox + 8 + j * 3, y + 1, c)
            hline(img, ox + 20, ox + 24, y + 2, C(70, 80, 100))
    elif name == "foundry":
        rect(img, ox + 6, oy + 14, ox + 25, oy + 31, T["metal_d"])
        rect(img, ox + 4, oy + 12, ox + 27, oy + 14, T["metal"])
        rect(img, ox + 9, oy + 18, ox + 22, oy + 27, C(40, 20, 10))
        rect(img, ox + 10, oy + 20, ox + 21, oy + 26, C(255, 120, 20))
        hline(img, ox + 10, ox + 21, oy + 20, C(255, 220, 90))
        glow(img, ox + 16, oy + 22, 12, C(255, 140, 40), 0.35)
    else:
        rect(img, ox + 6, oy + 12, ox + 25, oy + 31, T["metal_d"])
        rect(img, ox + 8, oy + 14, ox + 23, oy + 23, C(10, 30, 20))
        for k in range(4):
            hline(img, ox + 9, ox + 9 + rng.randint(5, 13), oy + 15 + k * 2, T["deco"])
        rect(img, ox + 8, oy + 25, ox + 23, oy + 28, T["metal"])
        for k in range(4):
            px(img, ox + 10 + k * 4, oy + 26, C(255, 200, 60) if k % 2 else C(255, 70, 70))
        glow(img, ox + 16, oy + 18, 10, T["deco"], 0.3)

    # 8 beam top (hazard stripe band + rivets), 9 beam body
    for idx in (8, 9):
        ox, oy = t_origin(idx)
        noise_rect(img, ox, oy, ox + 31, oy + 31, T["metal"], 0.05, rng)
        hline(img, ox, ox + 31, oy + 31, T["metal_d"])
        vline(img, ox + 31, oy, oy + 31, T["metal_d"])
        if idx == 8:
            hline(img, ox, ox + 31, oy, T["metal_l"])
            rect(img, ox, oy + 2, ox + 31, oy + 7, T["hazard"])
            for k in range(-8, 40, 8):
                for d in range(4):
                    for y in range(2, 8):
                        px(img, ox + k + d + (7 - y), oy + y, OUTLINE) if 0 <= k + d + (7 - y) < 32 else None
            hline(img, ox, ox + 31, oy + 8, T["metal_d"])
            for rx in (4, 14, 24):
                rivet(img, ox + rx, oy + 14, T["metal"])
            hline(img, ox, ox + 31, oy + 22, T["metal_d"])
        else:
            for rx in (4, 14, 24):
                rivet(img, ox + rx, oy + 6, T["metal"])
                rivet(img, ox + rx, oy + 24, T["metal"])
            hline(img, ox, ox + 31, oy + 15, T["metal_d"])

    # 10 solid block (heavy riveted plates)
    ox, oy = t_origin(10)
    noise_rect(img, ox, oy, ox + 31, oy + 31, T["solid"], 0.07, rng)
    rect(img, ox, oy, ox + 31, oy + 1, shade(T["solid"], 1.3))
    vline(img, ox, oy, oy + 31, shade(T["solid"], 1.2))
    hline(img, ox, ox + 31, oy + 31, shade(T["solid"], 0.55))
    vline(img, ox + 31, oy, oy + 31, shade(T["solid"], 0.55))
    hline(img, ox, ox + 31, oy + 16, shade(T["solid"], 0.7))
    vline(img, ox + 16, oy + 2, oy + 15, shade(T["solid"], 0.7))
    for (rx, ry) in ((3, 4), (27, 4), (3, 21), (27, 21), (12, 26), (20, 10)):
        rivet(img, ox + rx, oy + ry, T["solid"])

    # 11 catwalk (grating on top, open below)
    ox, oy = t_origin(11)
    rect(img, ox, oy, ox + 31, oy + 5, T["metal"])
    hline(img, ox, ox + 31, oy, T["metal_l"])
    for x in range(1, 32, 3):
        vline(img, ox + x, oy + 1, oy + 4, T["metal_d"])
    hline(img, ox, ox + 31, oy + 6, OUTLINE)
    # truss underneath
    for k in range(0, 32, 16):
        line(img, (ox + k, oy + 7), (ox + k + 8, oy + 13), T["metal_d"], 2)
        line(img, (ox + k + 8, oy + 13), (ox + k + 16, oy + 7), T["metal_d"], 2)

    # 12/13 ladder halves, 14/15 breaking ladder halves, 16/17 electrified ladder
    def ladder(idx_l, rail, rung, rung_d, broken=False, electric=False):
        for half in (0, 1):
            ox, oy = t_origin(idx_l + half)
            rx = 2 if half == 0 else 26
            for y in range(32):
                for x in range(rx, rx + 4):
                    f = 1.25 if x == rx else (0.7 if x == rx + 3 else 1.0)
                    px(img, ox + x, oy + y, shade(rail, f))
            for ry in (4, 12, 20, 28):
                if broken and half == 1 and ry == 20:
                    continue
                x0, x1 = (6, 31) if half == 0 else (0, 25)
                if broken and half == 0 and ry == 12:
                    x1 = 20
                hline(img, ox + x0, ox + x1, oy + ry, rung)
                hline(img, ox + x0, ox + x1, oy + ry + 1, rung_d)
            if electric:
                cx = 4 if half == 0 else 28
                for y in range(0, 32, 2):
                    px(img, ox + cx - 1 + (y // 2) % 2, oy + y, C(90, 180, 255))
                for y in (8, 24):
                    rect(img, ox + rx, oy + y, ox + rx + 3, oy + y + 2, C(240, 200, 60))
            if broken:
                for _ in range(10):
                    px(img, ox + rng.randint(0, 31), oy + rng.randint(0, 31), shade(rail, 0.5))
    ladder(12, C(150, 104, 58), C(176, 126, 72), C(110, 74, 40))
    ladder(14, C(112, 80, 48), C(132, 96, 60), C(84, 58, 34), broken=True)
    ladder(16, T["metal"], T["metal_l"], T["metal_d"], electric=True)

    # 18 cracked wall (dash-breakable)
    ox, oy = t_origin(18)
    noise_rect(img, ox, oy, ox + 31, oy + 31, shade(T["solid"], 0.95), 0.1, rng)
    rect(img, ox, oy, ox + 31, oy + 1, shade(T["solid"], 1.2))
    hline(img, ox, ox + 31, oy + 31, shade(T["solid"], 0.55))
    for (a, b) in [((6, 2), (13, 11)), ((13, 11), (9, 19)), ((13, 11), (22, 15)), ((22, 15), (27, 26)),
                   ((9, 19), (15, 29)), ((22, 15), (29, 6))]:
        line(img, (ox + a[0], oy + a[1]), (ox + b[0], oy + b[1]), OUTLINE)
        line(img, (ox + a[0] + 1, oy + a[1]), (ox + b[0] + 1, oy + b[1]), shade(T["solid"], 1.35))
    for _ in range(3):
        px(img, ox + rng.randint(4, 28), oy + rng.randint(4, 28), T["accent"])

    # 19 crumbling floor
    ox, oy = t_origin(19)
    noise_rect(img, ox, oy, ox + 31, oy + 31, shade(T["metal"], 0.85), 0.12, rng)
    hline(img, ox, ox + 31, oy, T["metal_l"])
    for k in range(0, 32, 8):
        line(img, (ox + k, oy + 1), (ox + k + 5, oy + 31), OUTLINE)
    for _ in range(14):
        px(img, ox + rng.randint(0, 31), oy + rng.randint(2, 31), shade(T["metal"], 0.5))
    hline(img, ox, ox + 31, oy + 31, T["metal_d"])

    # 20/21 conveyor frames (chevrons scroll right)
    for f in (0, 1):
        ox, oy = t_origin(20 + f)
        noise_rect(img, ox, oy, ox + 31, oy + 31, T["metal_d"], 0.05, rng)
        rect(img, ox, oy, ox + 31, oy + 7, C(40, 40, 44))
        hline(img, ox, ox + 31, oy, C(90, 90, 96))
        for k in range(-8, 40, 8):
            x = k + f * 4
            for d in range(4):
                px(img, ox + x + d, oy + 2 + d, T["hazard"]) if 0 <= x + d < 32 else None
                px(img, ox + x + d, oy + 6 - d, T["hazard"]) if 0 <= x + d < 32 else None
        for cx in (8, 24):
            disc(img, ox + cx, oy + 18, 6, T["metal"])
            disc(img, ox + cx, oy + 18, 2, T["metal_d"])
            ang = f * math.pi / 4
            line(img, (ox + cx - 5 * math.cos(ang), oy + 18 - 5 * math.sin(ang)),
                 (ox + cx + 5 * math.cos(ang), oy + 18 + 5 * math.sin(ang)), T["metal_d"])

    # 22/23 molten metal frames
    for f in (0, 1):
        ox, oy = t_origin(22 + f)
        for y in range(32):
            for x in range(32):
                w = math.sin((x + f * 8) * 0.4) * 2 + math.sin((x * 0.9 - f * 5) * 0.3) * 1.5
                if y < 4 + w:
                    continue
                t = (y - 4) / 28
                c = mix(C(255, 236, 120), C(200, 50, 10), min(1, t * 1.4))
                if rng.random() < 0.05:
                    c = C(255, 250, 200)
                px(img, ox + x, oy + y, c)

    # 24,25,32,33 window 2x2 with translucent glass (parallax city shows through)
    wx, wy = t_origin(24)
    for (idx, dx, dy) in ((24, 0, 0), (25, 32, 0), (32, 0, 32), (33, 32, 32)):
        ox, oy = t_origin(idx)
        wall_panel(img, ox, oy, T, rng, 0)
    win = new(64, 64)
    rect(win, 0, 0, 63, 63, T["metal_d"])
    rect(win, 1, 1, 62, 62, T["metal"])
    hline(win, 1, 62, 1, T["metal_l"])
    rect(win, 5, 5, 58, 58, C(0, 0, 0, 0))
    # tinted glass
    for y in range(5, 59):
        for x in range(5, 59):
            win.putpixel((x, y), C(40, 70, 130, 55))
    for k in range(8, 56, 1):  # glass reflection diagonal
        if 5 <= k < 59 and 5 <= 60 - k < 59:
            win.putpixel((k, 60 - k), C(200, 230, 255, 70))
            if 5 <= 61 - k < 59:
                win.putpixel((k, 61 - k), C(200, 230, 255, 40))
    rect(win, 30, 5, 33, 58, T["metal_d"])  # mullions
    rect(win, 5, 30, 58, 33, T["metal_d"])
    hline(win, 30, 33, 30, T["metal_l"])
    for (rx, ry) in ((2, 2), (60, 2), (2, 60), (60, 60)):
        rivet(win, rx, ry, T["metal"])
    # paste window over the 4 wall tiles
    for (idx, dx, dy) in ((24, 0, 0), (25, 32, 0), (32, 0, 32), (33, 32, 32)):
        ox, oy = t_origin(idx)
        part = win.crop((dx, dy, dx + 32, dy + 32))
        # glass replaces wall (not blended) so the parallax shows through
        base = img.crop((ox, oy, ox + 32, oy + 32))
        pb, pp = base.load(), part.load()
        for y in range(32):
            for x in range(32):
                if pp[x, y][3] == 255:
                    pb[x, y] = pp[x, y]
                elif pp[x, y][3] > 0:
                    pb[x, y] = pp[x, y]
        img.paste(base, (ox, oy))

    # 26 lit sign / extra pipe junction deco
    ox, oy = t_origin(26)
    wall_panel(img, ox, oy, T, rng, 0)
    rect(img, ox + 6, oy + 6, ox + 25, oy + 25, T["seam"])
    rect(img, ox + 8, oy + 8, ox + 23, oy + 23, shade(T["deco"], 0.4))
    for k in range(3):
        hline(img, ox + 10, ox + 21 - k * 3, oy + 11 + k * 4, T["deco"])
    glow(img, ox + 16, oy + 16, 14, T["deco"], 0.25)

    save(img, f"tiles_{name}.png")


# --------------------------------------------------------------------------- #
# Parallax night city
# --------------------------------------------------------------------------- #
def gen_city():
    W, H = 640, 360
    rng = random.Random(42)
    img = new(W, H)
    for y in range(H):
        t = y / H
        c = mix(C(8, 10, 30), C(52, 30, 78), t ** 1.4)
        hline(img, 0, W - 1, y, c)
    for _ in range(140):
        x, y = rng.randint(0, W - 1), rng.randint(0, 180)
        b = rng.randint(120, 255)
        px(img, x, y, C(b, b, min(255, b + 30)))
    disc(img, 520, 60, 18, C(230, 230, 210))
    disc(img, 526, 55, 15, C(210, 210, 190))
    glow(img, 520, 60, 46, C(200, 200, 255), 0.18)

    def layer(base_y, hmin, hmax, wmin, wmax, col, win_col, win_p):
        x = 0
        while x < W:
            w = rng.randint(wmin, wmax)
            h = rng.randint(hmin, hmax)
            top = base_y - h
            for xx in range(x, x + w):
                vline(img, xx % W, top, H - 1, col)
            if rng.random() < 0.35:  # antenna / spire
                ax = x + w // 2
                vline(img, ax % W, top - rng.randint(6, 20), top, col)
                px(img, ax % W, top - 20, C(255, 60, 60))
            for wy in range(top + 4, H - 4, 6):
                for wx in range(x + 3, x + w - 3, 5):
                    if rng.random() < win_p:
                        c = win_col if rng.random() < 0.85 else C(120, 220, 255)
                        rect(img, wx % W, wy, (wx % W) + 1, wy + 2, c)
            if rng.random() < 0.25:  # neon strip
                nc = rng.choice([C(255, 60, 160), C(60, 240, 255), C(255, 200, 60)])
                ny = top + rng.randint(8, 30)
                for xx in range(x + 2, x + w - 2):
                    px(img, xx % W, ny, nc)
            x += w + rng.randint(0, 4)

    layer(250, 60, 140, 24, 50, C(26, 24, 52), C(120, 110, 70), 0.10)
    layer(300, 60, 160, 30, 60, C(18, 16, 38), C(200, 170, 90), 0.16)
    layer(360, 40, 130, 34, 70, C(10, 10, 22), C(255, 210, 110), 0.22)
    save(img, "bg_city.png")


# --------------------------------------------------------------------------- #
# Props, hazards, items
# --------------------------------------------------------------------------- #
def gen_spikes():
    img = new(48, 24)
    rect(img, 0, 19, 47, 23, C(70, 74, 84))
    hline(img, 0, 47, 19, C(150, 156, 170))
    hline(img, 0, 47, 23, C(40, 42, 50))
    for k in range(4):
        cx = 6 + k * 12
        for y in range(2, 19):
            half = (y - 2) * 5 // 16 + 1
            for x in range(cx - half, cx + half + 1):
                f = 1.35 if x < cx else (1.0 if x == cx else 0.65)
                px(img, x, y, shade(C(170, 176, 190), f))
        px(img, cx, 2, C(255, 255, 255))
        px(img, cx, 3, C(230, 236, 245))
    for rx in (3, 15, 27, 39):
        rivet(img, rx, 20, C(90, 94, 104))
    outline_region(img, 0, 0, 48, 24)
    save(img, "spikes.png")


def gen_doors():
    # Exit door 64x96 with green indicator
    img = new(64, 96)
    rect(img, 0, 0, 63, 95, C(60, 64, 72))
    rect(img, 2, 2, 61, 95, C(96, 102, 112))
    hline(img, 2, 61, 2, C(150, 156, 168))
    rect(img, 6, 12, 57, 95, C(40, 42, 48))
    for half, x0 in ((0, 7), (1, 33)):
        noise_rect(img, x0, 13, x0 + 23, 95, C(126, 134, 146), 0.04, random.Random(3 + half))
        vline(img, x0, 13, 95, C(170, 178, 190))
        vline(img, x0 + 23, 13, 95, C(80, 84, 94))
        for ry in (18, 54, 88):
            for rx in (x0 + 3, x0 + 19):
                rivet(img, rx, ry, C(126, 134, 146))
        rect(img, x0 + 6, 26, x0 + 17, 30, C(30, 32, 40))  # window slit
        hline(img, x0 + 6, x0 + 17, 26, C(120, 200, 220))
        for k in range(0, 24, 6):  # hazard chevrons at the bottom
            rect(img, x0 + k, 80, x0 + k + 2, 84, C(232, 190, 44))
    vline(img, 31, 13, 95, C(20, 20, 24))
    vline(img, 32, 13, 95, C(20, 20, 24))
    rect(img, 26, 3, 37, 9, C(30, 32, 36))
    rect(img, 28, 4, 35, 8, C(60, 255, 120))
    hline(img, 28, 35, 4, C(200, 255, 220))
    glow(img, 32, 6, 14, C(60, 255, 120), 0.5)
    save(img, "door_closed.png")

    # Locked blast doors 32x96 x3 (red / blue / yellow)
    img = new(96, 96)
    for i, col in enumerate((C(230, 60, 60), C(70, 140, 255), C(250, 210, 50))):
        ox = i * 32
        rect(img, ox, 0, ox + 31, 95, C(54, 56, 64))
        noise_rect(img, ox + 3, 0, ox + 28, 95, C(110, 116, 128), 0.05, random.Random(9 + i))
        vline(img, ox + 3, 0, 95, C(160, 166, 180))
        for y in range(0, 96, 12):
            hline(img, ox + 3, ox + 28, y, C(70, 74, 84))
            rivet(img, ox + 6, y + 4, C(110, 116, 128))
            rivet(img, ox + 24, y + 4, C(110, 116, 128))
        for y in range(36, 60, 4):
            rect(img, ox + 6, y, ox + 25, y + 1, col)
        rect(img, ox + 11, 42, ox + 20, 53, C(30, 30, 36))
        rect(img, ox + 13, 44, ox + 18, 51, col)
        px(img, ox + 14, 45, C(255, 255, 255))
        glow(img, ox + 15, 47, 10, col, 0.4)
    save(img, "door_locked.png")


def gen_enemies():
    # Patrol bot 2 frames
    img = new(64, 32)
    for f in range(2):
        ox = f * 32
        # treads
        rect(img, ox + 4, 24, ox + 27, 30, C(40, 40, 46))
        for x in range(4, 28, 4):
            rect(img, ox + x + f * 2, 25, ox + x + f * 2 + 1, 29, C(90, 90, 100))
        disc(img, ox + 7, 27, 2, C(70, 70, 80))
        disc(img, ox + 24, 27, 2, C(70, 70, 80))
        # body dome
        for y in range(8, 24):
            for x in range(6, 26):
                if (x - 16) ** 2 / 100 + (y - 20) ** 2 / 144 <= 1:
                    f_ = 1.3 - (x - 6) / 20 * 0.6
                    px(img, ox + x, y, shade(C(196, 120, 40), f_))
        hline(img, ox + 6, ox + 25, 22, C(90, 50, 20))
        rect(img, ox + 9, 13, ox + 24, 17, C(30, 20, 24))
        for x in range(10, 24):
            px(img, ox + x, 15, C(255, 60, 50) if (x + f * 3) % 7 < 4 else C(160, 20, 20))
        vline(img, ox + 16, 3, 8, C(120, 120, 130))
        px(img, ox + 16, 2, C(255, 80, 80) if f == 0 else C(120, 30, 30))
        rivet(img, ox + 9, 19, C(196, 120, 40))
        rivet(img, ox + 22, 19, C(196, 120, 40))
        outline_region(img, ox, 0, 32, 32)
    save(img, "patrol_bot.png")

    # Drone 2 frames
    img = new(64, 32)
    for f in range(2):
        ox = f * 32
        rect(img, ox + 15, 6, ox + 16, 11, C(70, 70, 80))
        if f == 0:
            hline(img, ox + 3, ox + 28, 5, C(200, 210, 220))
            hline(img, ox + 6, ox + 25, 4, C(140, 150, 160))
        else:
            for x in range(4, 28):
                blend_px(img, ox + x, 5, C(200, 210, 230, 110))
            hline(img, ox + 12, ox + 19, 4, C(200, 210, 220))
        for y in range(11, 26):
            for x in range(7, 25):
                if (x - 16) ** 2 / 81 + (y - 18) ** 2 / 49 <= 1:
                    px(img, ox + x, y, shade(C(90, 100, 120), 1.3 - (y - 11) / 15 * 0.6))
        disc(img, ox + 16, 18, 4, C(30, 20, 30))
        disc(img, ox + 16, 18, 2, C(255, 60, 60))
        px(img, ox + 15, 17, C(255, 220, 220))
        for x in (9, 23):
            vline(img, ox + x, 24, 28, C(70, 74, 84))
        outline_region(img, ox, 0, 32, 32)
    save(img, "drone.png")

    # Turret (mounted on a wall on its left, barrel pointing right)
    img = new(64, 32)
    for f in range(2):
        ox = f * 32
        rect(img, ox, 4, ox + 5, 27, C(80, 84, 96))
        vline(img, ox, 4, 27, C(140, 146, 160))
        for y in (7, 15, 23):
            rivet(img, ox + 2, y, C(80, 84, 96))
        disc(img, ox + 13, 16, 8, C(120, 126, 140))
        disc(img, ox + 12, 14, 4, C(170, 176, 190))
        rect(img, ox + 18, 13, ox + 28, 18, C(70, 74, 86))
        hline(img, ox + 18, ox + 28, 13, C(150, 156, 170))
        disc(img, ox + 13, 16, 2, C(255, 60, 50))
        if f == 1:
            disc(img, ox + 29, 15, 3, C(255, 220, 120))
            glow(img, ox + 29, 15, 7, C(255, 160, 60), 0.7)
        outline_region(img, ox, 0, 32, 32)
    save(img, "turret.png")

    img = new(16, 8)
    for x in range(16):
        for y in range(8):
            d = math.hypot((x - 10) / 6, (y - 3.5) / 3.5)
            if d < 1:
                px(img, x, y, mix(C(255, 255, 220), C(255, 110, 30), d))
    for x in range(0, 6):
        blend_px(img, x, 3, C(255, 160, 60, 40 + x * 30))
        blend_px(img, x, 4, C(255, 160, 60, 40 + x * 30))
    save(img, "bolt.png")

    # Fireball for the furnace guardian 2 frames 16x16
    img = new(32, 16)
    for f in range(2):
        for y in range(16):
            for x in range(16):
                d = math.hypot(x - 8, y - 8 + (1 if f else 0)) / 7
                d += 0.15 * math.sin((x + y + f * 3) * 1.3)
                if d < 1:
                    px(img, f * 16 + x, y, mix(C(255, 250, 200), C(220, 60, 10), d))
    save(img, "fireball.png")

    # Steam vent: 4 frames of 32x128, grate at the bottom 32px
    img = new(128, 128)
    rng = random.Random(11)
    for f in range(4):
        ox = f * 32
        rect(img, ox + 2, 118, ox + 29, 127, C(70, 74, 84))
        hline(img, ox + 2, ox + 29, 118, C(150, 156, 170))
        for x in range(5, 28, 3):
            vline(img, ox + x, 120, 125, C(30, 30, 36))
        rect(img, ox + 6, 112, ox + 25, 117, C(90, 94, 104))
        hline(img, ox + 6, ox + 25, 112, C(160, 166, 180))
        px(img, ox + 15, 114, C(255, 80, 60) if f >= 1 else C(80, 30, 30))
        if f == 0:
            for _ in range(2):
                steam_puff(img, ox + 16 + rng.uniform(-4, 4), 108 - rng.uniform(0, 6), 2, 90)
        elif f == 1:
            for _ in range(6):
                steam_puff(img, ox + 16 + rng.uniform(-6, 6), 106 - rng.uniform(0, 14), 3, 140)
        else:
            for k in range(26):
                y = 110 - k * 4 + rng.uniform(-2, 2)
                r = 5 + (110 - y) / 16 + rng.uniform(-1, 1) + (f - 2) * 1.5
                steam_puff(img, ox + 16 + rng.uniform(-3, 3), y, min(r, 13), 200)
    save(img, "steam_vent.png")

    # Crusher: head 64x32 at x0, shaft 16x32 at x64, mount 16x32 at x80
    img = new(96, 32)
    noise_rect(img, 0, 0, 63, 23, C(110, 114, 124), 0.05, random.Random(5))
    hline(img, 0, 63, 0, C(170, 176, 190))
    rect(img, 0, 24, 63, 31, C(232, 190, 44))
    for k in range(-8, 72, 8):
        for d in range(4):
            for y in range(24, 32):
                x = k + d + (31 - y)
                if 0 <= x < 64:
                    px(img, x, y, OUTLINE)
    for x in range(0, 64, 8):  # teeth
        for y in range(28, 32):
            pass
    for rx in (4, 20, 40, 56):
        rivet(img, rx, 6, C(110, 114, 124))
        rivet(img, rx, 16, C(110, 114, 124))
    rect(img, 26, 4, 37, 12, C(40, 40, 50))
    rect(img, 28, 6, 35, 10, C(255, 80, 60))
    for x in range(64, 80):
        f = 1.3 - (x - 64) / 16 * 0.7
        vline(img, x, 0, 31, shade(C(150, 156, 170), f))
    for y in range(0, 32, 8):
        hline(img, 64, 79, y, C(90, 94, 104))
    rect(img, 80, 0, 95, 31, C(60, 62, 70))
    rect(img, 82, 2, 93, 29, C(90, 94, 104))
    rivet(img, 84, 4, C(90, 94, 104))
    rivet(img, 90, 24, C(90, 94, 104))
    save(img, "crusher.png")

    # Electric fence: emitter base, two lightning frames
    img = new(96, 32)
    rect(img, 8, 20, 23, 31, C(70, 74, 84))
    hline(img, 8, 23, 20, C(150, 156, 170))
    rect(img, 12, 14, 19, 19, C(240, 200, 60))
    disc(img, 15, 13, 3, C(80, 170, 255))
    px(img, 15, 12, C(230, 250, 255))
    rng = random.Random(13)
    for f in (1, 2):
        ox = f * 32
        x = 16
        for y in range(32):
            x += rng.choice((-1, 0, 1))
            x = max(11, min(20, x))
            blend_px(img, ox + x - 2, y, C(80, 150, 255, 90))
            blend_px(img, ox + x + 2, y, C(80, 150, 255, 90))
            px(img, ox + x - 1, y, C(120, 190, 255))
            px(img, ox + x, y, C(240, 250, 255))
            px(img, ox + x + 1, y, C(120, 190, 255))
    save(img, "electric_fence.png")

    # Flood textures 128x64 (top edge wave + body)
    for name, top_c, body_c, deep_c in (("steam_flood.png", C(240, 244, 250), C(190, 200, 214, 225), C(120, 130, 150, 240)),
                                        ("molten_flood.png", C(255, 240, 150), C(250, 120, 20, 240), C(170, 40, 10, 250))):
        img = new(128, 64)
        rng = random.Random(len(name))
        for x in range(128):
            wave = 6 + 3 * math.sin(x / 128 * 2 * math.pi * 3) + 1.5 * math.sin(x / 128 * 2 * math.pi * 7)
            for y in range(64):
                if y < wave:
                    continue
                t = (y - wave) / (64 - wave)
                c = top_c if y < wave + 2 else mix(body_c, deep_c, t)
                if rng.random() < 0.03:
                    c = shade(c, 1.15)
                px(img, x, y, c)
        save(img, name)

    # Moving platform 96x16
    img = new(96, 16)
    rect(img, 0, 0, 95, 9, C(110, 116, 128))
    hline(img, 0, 95, 0, C(180, 186, 200))
    hline(img, 0, 95, 9, C(60, 62, 72))
    for side in (0, 84):
        rect(img, side, 1, side + 11, 8, C(232, 190, 44))
        for k in range(0, 12, 4):
            line(img, (side + k, 8), (side + k + 3, 1), OUTLINE)
    for rx in range(16, 80, 12):
        rivet(img, rx, 4, C(110, 116, 128))
    for tx in (20, 72):
        rect(img, tx, 10, tx + 5, 13, C(70, 74, 84))
        rect(img, tx + 1, 14, tx + 4, 15, C(90, 220, 255))
    outline_region(img, 0, 0, 96, 16)
    save(img, "moving_platform.png")

    # Debris chunks 2 variants
    img = new(64, 32)
    rng = random.Random(17)
    for f in range(2):
        ox = f * 32
        pts = []
        for k in range(8):
            a = k / 8 * 2 * math.pi
            r = rng.uniform(9, 14)
            pts.append((ox + 16 + r * math.cos(a), 16 + r * math.sin(a)))
        ImageDraw.Draw(img).polygon(pts, fill=C(110, 100, 96) if f == 0 else C(96, 104, 116))
        for _ in range(30):
            px(img, ox + 16 + rng.randint(-8, 8), 16 + rng.randint(-8, 8), C(70, 64, 60))
        line(img, (ox + 8, 12), (ox + 22, 18), C(150, 140, 136))
        outline_region(img, ox, 0, 32, 32)
    save(img, "debris.png")

    # Golem shockwave 2 frames 32x24
    img = new(64, 24)
    for f in range(2):
        for x in range(32):
            h = int(18 * math.sin(x / 31 * math.pi) * (0.8 + 0.2 * f))
            for y in range(24 - h, 24):
                t = (y - (24 - h)) / max(1, h)
                px(img, f * 32 + x, y, mix(C(255, 255, 255, 230), C(140, 200, 255, 160), t))
    save(img, "shockwave.png")


def gen_items():
    # Cog 4 frames 16x16
    img = new(64, 16)
    for f in range(4):
        ox = f * 16
        rot = f * (math.pi / 4) / 4
        for y in range(16):
            for x in range(16):
                dx, dy = x - 7.5, y - 7.5
                r = math.hypot(dx, dy)
                a = math.atan2(dy, dx) - rot
                tooth = (math.cos(a * 8) > 0.3)
                outer = 7.4 if tooth else 5.8
                if 2.2 < r <= outer:
                    lit = 1.3 - (dx + dy + 16) / 32 * 0.7
                    px(img, ox + x, y, shade(C(220, 176, 70), lit))
        disc(img, ox + 7.5, 7.5, 1, C(120, 80, 30))
        outline_region(img, ox, 0, 16, 16)
    save(img, "cog.png")

    # Keycards 16x16 x3
    img = new(48, 16)
    for i, col in enumerate((C(230, 60, 60), C(70, 140, 255), C(250, 210, 50))):
        ox = i * 16
        rect(img, ox + 1, 3, ox + 14, 12, C(230, 232, 240))
        rect(img, ox + 1, 3, ox + 14, 5, col)
        rect(img, ox + 3, 7, ox + 6, 10, C(200, 170, 60))
        hline(img, ox + 8, ox + 13, 8, C(120, 124, 140))
        hline(img, ox + 8, ox + 11, 10, C(120, 124, 140))
        outline_region(img, ox, 0, 16, 16)
    save(img, "keycard.png")

    # Checkpoint valve 32x32 x2 (off / on)
    img = new(64, 32)
    for f in range(2):
        ox = f * 32
        rect(img, ox + 13, 10, ox + 18, 31, C(110, 116, 128))
        vline(img, ox + 13, 10, 31, C(170, 176, 190))
        rect(img, ox + 8, 26, ox + 23, 31, C(80, 84, 96))
        hline(img, ox + 8, ox + 23, 26, C(150, 156, 170))
        ImageDraw.Draw(img).ellipse([ox + 7, 12, ox + 24, 22], outline=C(200, 60, 50) if f == 0 else C(60, 220, 110))
        line(img, (ox + 8, 17), (ox + 23, 17), C(150, 156, 170))
        line(img, (ox + 15, 12), (ox + 15, 22), C(150, 156, 170))
        lamp = C(120, 30, 30) if f == 0 else C(80, 255, 140)
        disc(img, ox + 15.5, 5, 3, lamp)
        px(img, ox + 14, 4, C(255, 255, 255) if f else C(200, 120, 120))
        if f:
            glow(img, ox + 15.5, 5, 12, C(80, 255, 140), 0.5)
        outline_region(img, ox, 0, 32, 32, min_alpha=250)
    save(img, "checkpoint.png")

    # Ability pickups 24x24 x2 frames
    img = new(48, 24)
    for f in range(2):
        ox = f * 24
        glow(img, ox + 12, 12, 11, C(90, 230, 255), 0.5 + f * 0.25)
        disc(img, ox + 12, 12, 5, C(120, 240, 255))
        disc(img, ox + 11, 11, 2, C(240, 255, 255))
        for a in range(0, 360, 60):
            r = math.radians(a + f * 30)
            line(img, (ox + 12 + 6 * math.cos(r), 12 + 6 * math.sin(r)),
                 (ox + 12 + 9 * math.cos(r), 12 + 9 * math.sin(r)), C(210, 170, 70), 2)
    save(img, "dash_core.png")

    img = new(48, 24)
    for f in range(2):
        ox = f * 24
        glow(img, ox + 12, 12, 11, C(255, 200, 90), 0.4 + f * 0.25)
        for gx in (4, 13):
            rect(img, ox + gx, 8, ox + gx + 6, 17, C(110, 70, 44))
            rect(img, ox + gx, 6, ox + gx + 6, 8, C(210, 170, 70))
            for k in range(3):
                vline(img, ox + gx + 1 + k * 2, 3, 6, C(230, 230, 240))
            hline(img, ox + gx, ox + gx + 6, 15, C(210, 170, 70))
        outline_region(img, ox, 0, 24, 24)
    save(img, "wall_gloves.png")

    # Medals 24x24 x4 (bronze, silver, gold, developer)
    img = new(96, 24)
    for i, col in enumerate((C(205, 127, 60), C(200, 206, 220), C(255, 210, 60), C(190, 90, 255))):
        ox = i * 24
        ImageDraw.Draw(img).polygon([(ox + 7, 0), (ox + 11, 0), (ox + 13, 8), (ox + 9, 8)], fill=C(60, 90, 200))
        ImageDraw.Draw(img).polygon([(ox + 13, 0), (ox + 17, 0), (ox + 15, 8), (ox + 11, 8)], fill=C(200, 50, 60))
        disc(img, ox + 12, 15, 7, shade(col, 0.7))
        disc(img, ox + 12, 15, 6, col)
        disc(img, ox + 11, 14, 2, shade(col, 1.3))
        star = []
        for k in range(10):
            r = 4 if k % 2 == 0 else 1.8
            a = -math.pi / 2 + k * math.pi / 5
            star.append((ox + 12 + r * math.cos(a), 15 + r * math.sin(a)))
        ImageDraw.Draw(img).polygon(star, fill=shade(col, 0.6))
        outline_region(img, ox, 0, 24, 24)
    save(img, "medal.png")

    # Lever 32x32 x2 (up=off, down=pulled)
    img = new(64, 32)
    for f in range(2):
        ox = f * 32
        rect(img, ox + 6, 22, ox + 25, 31, C(80, 84, 96))
        hline(img, ox + 6, ox + 25, 22, C(150, 156, 170))
        rect(img, ox + 9, 25, ox + 13, 28, C(255, 70, 60) if f == 0 else C(70, 255, 120))
        a = math.radians(-60 if f == 0 else 60)
        tip = (ox + 16 + 14 * math.sin(a), 22 - 14 * math.cos(a))
        line(img, (ox + 16, 22), tip, C(170, 176, 190), 3)
        disc(img, tip[0], tip[1], 3, C(200, 60, 50))
        outline_region(img, ox, 0, 32, 32)
    save(img, "lever.png")

    # HUD icons 16x16: skull, clock, dash, gloves
    img = new(64, 16)
    disc(img, 7.5, 6.5, 6, C(236, 232, 220))
    rect(img, 4, 10, 11, 14, C(236, 232, 220))
    rect(img, 4, 5, 6, 8, OUTLINE)
    rect(img, 9, 5, 11, 8, OUTLINE)
    vline(img, 6, 12, 14, OUTLINE)
    vline(img, 9, 12, 14, OUTLINE)
    disc(img, 23.5, 7.5, 7, C(220, 220, 230))
    disc(img, 23.5, 7.5, 5, C(40, 44, 60))
    line(img, (23.5, 7.5), (23.5, 3.5), C(255, 255, 255))
    line(img, (23.5, 7.5), (26.5, 8.5), C(255, 200, 60))
    disc(img, 39.5, 7.5, 5, C(120, 240, 255))
    disc(img, 38.5, 6.5, 2, C(240, 255, 255))
    rect(img, 50, 5, 61, 12, C(110, 70, 44))
    rect(img, 50, 3, 61, 5, C(210, 170, 70))
    outline_region(img, 0, 0, 64, 16)
    save(img, "icons.png")


# --------------------------------------------------------------------------- #
# Bosses
# --------------------------------------------------------------------------- #
def gen_bosses():
    # Steam golem 96x96 x4: idle, raise, slam, core exposed
    img = new(384, 96)
    rng = random.Random(21)
    body = C(150, 98, 52)
    for f in range(4):
        ox = f * 96
        sq = 4 if f == 2 else 0
        top = 22 + sq
        # chimney
        rect(img, ox + 58, top - 16, ox + 66, top, C(70, 66, 72))
        hline(img, ox + 56, ox + 68, top - 16, C(110, 106, 114))
        for k in range(3):
            steam_puff(img, ox + 62 + rng.uniform(-3, 3), top - 20 - k * 5, 3 + k, 150)
        # boiler body
        for y in range(top, 80):
            for x in range(20, 76):
                if ((x - 48) / 28) ** 2 + ((y - 52 - sq / 2) / (30 - sq / 2)) ** 2 <= 1:
                    px(img, ox + x, y, shade(body, 1.35 - (x - 20) / 56 * 0.75))
        for y in range(top + 6, 80, 10):
            for x in range(24, 74):
                if ((x - 48) / 28) ** 2 + ((y - 52) / 30) ** 2 <= 0.95:
                    px(img, ox + x, y, shade(body, 0.6))
        for (rx, ry) in ((30, 40), (66, 40), (30, 64), (66, 64), (48, 30)):
            rivet(img, ox + rx, ry + sq, body)
        # eyes
        eye_c = C(255, 220, 80) if f != 3 else C(255, 80, 60)
        rect(img, ox + 36, top + 10, ox + 43, top + 13, eye_c)
        rect(img, ox + 53, top + 10, ox + 60, top + 13, eye_c)
        glow(img, ox + 40, top + 11, 6, eye_c, 0.5)
        glow(img, ox + 57, top + 11, 6, eye_c, 0.5)
        # chest plate / core
        if f == 3:
            rect(img, ox + 38, 46, ox + 58, 66, C(40, 30, 30))
            disc(img, ox + 48, 56, 8, C(120, 240, 255))
            disc(img, ox + 46, 54, 3, C(255, 255, 255))
            glow(img, ox + 48, 56, 20, C(120, 240, 255), 0.7)
            rect(img, ox + 60, 44, ox + 70, 68, C(110, 110, 120))  # open hatch
        else:
            rect(img, ox + 38, 46 + sq, ox + 58, 66 + sq, C(100, 104, 114))
            hline(img, ox + 38, ox + 58, 46 + sq, C(170, 176, 190))
            for k in range(4):
                hline(img, ox + 41, ox + 55, 50 + k * 4 + sq, C(60, 62, 70))
        # legs
        for lx in (30, 56):
            rect(img, ox + lx, 76, ox + lx + 10, 95, C(80, 80, 90))
            rect(img, ox + lx - 2, 90, ox + lx + 12, 95, C(60, 60, 70))
            hline(img, ox + lx, ox + lx + 10, 76, C(130, 130, 140))
        # arms
        if f == 1:
            arm_pts = [((22, 44), (12, 20)), ((74, 44), (84, 20))]
        elif f == 2:
            arm_pts = [((22, 50), (8, 88)), ((74, 50), (88, 88))]
        else:
            arm_pts = [((22, 46), (10, 70)), ((74, 46), (86, 70))]
        for (a, b) in arm_pts:
            line(img, (ox + a[0], a[1] + sq), (ox + b[0], b[1]), C(90, 90, 100), 9)
            disc(img, ox + b[0], b[1], 7, C(70, 70, 80))
            disc(img, ox + b[0] - 2, b[1] - 2, 3, C(140, 140, 150))
        outline_region(img, ox, 0, 96, 96)
    save(img, "boss_golem.png")

    # Furnace guardian 128x96 x3: idle, spit, hurt
    img = new(384, 96)
    for f in range(3):
        ox = f * 128
        base = C(96, 70, 62) if f != 2 else C(150, 70, 62)
        noise_rect(img, ox + 10, 10, ox + 117, 95, base, 0.06, random.Random(30 + f))
        rect(img, ox + 10, 10, ox + 117, 14, shade(base, 1.4))
        for x in range(14, 116, 12):
            for y in range(20, 92, 12):
                rivet(img, ox + x, y, base)
        # eyes
        for ex in (34, 84):
            rect(img, ox + ex, 26, ox + ex + 12, 36, C(30, 16, 14))
            rect(img, ox + ex + 2, 28, ox + ex + 10, 34, C(255, 200, 60))
            glow(img, ox + ex + 6, 31, 12, C(255, 140, 40), 0.5)
        # grille mouth
        mo = 14 if f == 1 else 6
        rect(img, ox + 30, 52, ox + 98, 60 + mo, C(30, 14, 10))
        for y in range(54, 58 + mo):
            for x in range(32, 97):
                t = (y - 54) / (4 + mo)
                px(img, ox + x, y, mix(C(255, 240, 140), C(220, 60, 10), t))
        for x in range(32, 98, 8):
            rect(img, ox + x, 52, ox + x + 2, 60 + mo, C(60, 50, 50))
        glow(img, ox + 64, 58, 34, C(255, 120, 30), 0.45)
        # horns / smokestacks
        for sx in (14, 104):
            rect(img, ox + sx, 0, ox + sx + 9, 10, C(70, 60, 60))
            hline(img, ox + sx, ox + sx + 9, 0, C(130, 120, 120))
        outline_region(img, ox, 0, 128, 96)
    save(img, "boss_furnace.png")

    # Drill bits 64x64 x2
    img = new(128, 64)
    for f in range(2):
        ox = f * 64
        for y in range(64):
            half = int(y / 63 * 30) + 1
            for x in range(32 - half, 32 + half):
                band = ((y + (x - 32) * 0.5 + f * 8) // 8) % 2
                base = C(170, 176, 190) if band else C(110, 116, 128)
                lit = 1.2 - (x - (32 - half)) / (2 * half) * 0.6
                px(img, ox + x, y, shade(base, lit))
        outline_region(img, ox, 0, 64, 64)
    save(img, "boss_drill.png")


def main():
    print("Generating Tower Dash textures ->", OUT)
    gen_player()
    for name, T in THEMES.items():
        gen_tileset(name, T)
    gen_city()
    gen_spikes()
    gen_doors()
    gen_enemies()
    gen_items()
    gen_bosses()
    print("done.")


if __name__ == "__main__":
    main()

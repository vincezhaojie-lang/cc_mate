#!/usr/bin/env python3
"""Generate 96x96 B&W icon designs for CC_Mate states."""
from PIL import Image, ImageDraw
import os

OUT = os.path.join(os.path.dirname(__file__), "icons_preview")
os.makedirs(OUT, exist_ok=True)

SZ = 96

def new_img():
    return Image.new("1", (SZ, SZ), 0)  # 1-bit, black background

# === IDLE: concentric rings with center dot ===
def draw_idle():
    img = new_img()
    d = ImageDraw.Draw(img)
    cx, cy = 48, 48
    # Outer ring
    d.ellipse([cx-40, cy-40, cx+40, cy+40], outline=1, width=3)
    # Middle ring
    d.ellipse([cx-26, cy-26, cx+26, cy+26], outline=1, width=2)
    # Inner ring
    d.ellipse([cx-12, cy-12, cx+12, cy+12], outline=1, width=2)
    # Center dot
    d.ellipse([cx-4, cy-4, cx+4, cy+4], fill=1)
    # 4 small decorative dots at cardinal points
    for dx, dy in [(0,-34),(0,34),(-34,0),(34,0)]:
        d.ellipse([cx+dx-2, cy+dy-2, cx+dx+2, cy+dy+2], fill=1)
    img.save(os.path.join(OUT, "idle.png"))
    return img

# === WORKING: detailed gear with trapezoidal teeth ===
def draw_working():
    img = new_img()
    d = ImageDraw.Draw(img)
    cx, cy = 48, 48
    import math
    # Gear body (filled circle)
    d.ellipse([cx-24, cy-24, cx+24, cy+24], fill=1)
    # Hollow center
    d.ellipse([cx-14, cy-14, cx+14, cy+14], fill=0)
    # Center axle dot
    d.ellipse([cx-5, cy-5, cx+5, cy+5], fill=1)
    # 10 trapezoidal teeth
    r_inner = 22  # base of tooth (on body)
    r_outer = 33  # tip of tooth
    w_inner = 8   # half-width at base
    w_outer = 5   # half-width at tip
    for i in range(10):
        a = i * 36 * math.pi / 180
        # tangent direction
        tx = -math.sin(a)
        ty = math.cos(a)
        # 4 corners of trapezoid
        p1 = (cx + r_inner*math.cos(a) - w_inner*tx, cy + r_inner*math.sin(a) - w_inner*ty)
        p2 = (cx + r_inner*math.cos(a) + w_inner*tx, cy + r_inner*math.sin(a) + w_inner*ty)
        p3 = (cx + r_outer*math.cos(a) + w_outer*tx, cy + r_outer*math.sin(a) + w_outer*ty)
        p4 = (cx + r_outer*math.cos(a) - w_outer*tx, cy + r_outer*math.sin(a) - w_outer*ty)
        d.polygon([p1, p2, p3, p4], fill=1)
    img.save(os.path.join(OUT, "working.png"))
    return img

# === EXECUTING: terminal window with command ===
def draw_executing():
    img = new_img()
    d = ImageDraw.Draw(img)
    # Window frame
    d.rectangle([8, 12, 88, 84], outline=1, width=2)
    # Title bar
    d.line([8, 24, 88, 24], fill=1, width=2)
    # Title bar dots (close/minimize/maximize)
    for dx in [18, 30, 42]:
        d.ellipse([dx-3, 15, dx+3, 21], fill=1)
    # Terminal cursor (blinking block)
    d.rectangle([16, 34, 24, 46], fill=1)
    # Command prompt "> "
    d.text((16, 50), "> ls -la", fill=1)
    # Output lines
    d.line([16, 64, 70, 64], fill=1, width=1)
    d.line([16, 72, 55, 72], fill=1, width=1)
    img.save(os.path.join(OUT, "executing.png"))
    return img

# === WAITING: hourglass with flowing sand ===
def draw_waiting():
    img = new_img()
    d = ImageDraw.Draw(img)
    cx, cy = 48, 48
    # Top bar
    d.rectangle([20, 10, 76, 15], fill=1)
    # Bottom bar
    d.rectangle([20, 81, 76, 86], fill=1)
    # Top triangle (filled)
    d.polygon([(24, 18), (72, 18), (cx, cy-2)], fill=1)
    # Hollow out top triangle center
    d.polygon([(32, 22), (64, 22), (cx, cy-10)], fill=0)
    # Bottom triangle (filled)
    d.polygon([(24, 78), (72, 78), (cx, cy+2)], fill=1)
    # Hollow out bottom triangle center
    d.polygon([(32, 74), (64, 74), (cx, cy+10)], fill=0)
    # Sand grains falling (small dots in the middle)
    for dy in range(-6, 8, 3):
        d.ellipse([cx-1, cy+dy-1, cx+1, cy+dy+1], fill=1)
    # Sand pile at bottom
    d.ellipse([cx-8, cy+10, cx+8, cy+16], fill=1)
    img.save(os.path.join(OUT, "waiting.png"))
    return img

if __name__ == "__main__":
    draw_idle()
    draw_working()
    draw_executing()
    draw_waiting()
    print(f"Saved to {OUT}/")
    print("  idle.png, working.png, executing.png, waiting.png")

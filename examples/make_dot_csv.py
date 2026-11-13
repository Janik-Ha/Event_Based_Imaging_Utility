import math, sys
W, H, R = 160, 120, 10
def pixels(cx, cy):
    s = set()
    for y in range(int(cy) - R - 1, int(cy) + R + 2):
        for x in range(int(cx) - R - 1, int(cx) + R + 2):
            if 0 <= x < W and 0 <= y < H and (x - cx) ** 2 + (y - cy) ** 2 <= R * R:
                s.add((x, y))
    return s
prev = pixels(20, 60)
print("timestamp,x,y,polarity")
for step in range(1, 121):
    cx, cy = 20 + step, 60 + 25 * math.sin(step / 20)
    cur = pixels(cx, cy)
    t = step * 1000
    for (x, y) in sorted(cur - prev):
        print(f"{t},{x},{y},1")
    for (x, y) in sorted(prev - cur):
        print(f"{t},{x},{y},0")
    prev = cur

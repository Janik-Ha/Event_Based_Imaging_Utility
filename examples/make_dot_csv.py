import math, random
W, H, R = 160, 120, 10
DURATION_US, STEP_US = 120000, 100
BACKGROUND, DISC, EDGE = 50, 130, 1.0
THRESHOLD, THRESHOLD_SPREAD = 0.3, 0.03
REFRACTORY_US, NOISE_HZ = 100, 0.1
rng = random.Random(1)
def centre(t):
    return 20 + t / 1000, 60 + 25 * math.sin(t / 1000 / 20)
def log_brightness(x, y, t):
    cx, cy = centre(t)
    inside = min(max((R - math.hypot(x - cx, y - cy)) / EDGE + 0.5, 0.0), 1.0)
    return math.log(BACKGROUND + (DISC - BACKGROUND) * inside)
class Pixel:
    def __init__(self, x, y):
        self.threshold = max(rng.gauss(THRESHOLD, THRESHOLD_SPREAD), 0.01)
        self.value = self.reference = log_brightness(x, y, 0)
        self.ready_at = 0
    def step(self, t0, new_value):
        old_value, self.value = self.value, new_value
        slope = (new_value - old_value) / STEP_US
        t = t0
        while self.ready_at <= t0 + STEP_US:
            if self.ready_at > t:
                t = self.ready_at
                self.reference = old_value + slope * (t - t0)
            if abs(new_value - self.reference) < self.threshold:
                return
            p = 1 if new_value > self.reference else 0
            self.reference += self.threshold if p else -self.threshold
            t = max(t, t0 + (self.reference - old_value) / slope)
            self.ready_at = t + REFRACTORY_US
            yield t, p
events = []
pixels = {}
for t0 in range(0, DURATION_US, STEP_US):
    cx, cy = centre(t0)
    for y in range(max(int(cy) - R - 3, 0), min(int(cy) + R + 4, H)):
        for x in range(max(int(cx) - R - 3, 0), min(int(cx) + R + 4, W)):
            if (x, y) not in pixels:
                pixels[x, y] = Pixel(x, y)
            for t, p in pixels[x, y].step(t0, log_brightness(x, y, t0 + STEP_US)):
                events.append((int(t), x, y, p))
t = rng.expovariate(NOISE_HZ * W * H / 1e6)
while t < DURATION_US:
    events.append((int(t), rng.randrange(W), rng.randrange(H), rng.randrange(2)))
    t += rng.expovariate(NOISE_HZ * W * H / 1e6)
print("timestamp,x,y,polarity")
for (t, x, y, p) in sorted(events):
    print(f"{t},{x},{y},{p}")

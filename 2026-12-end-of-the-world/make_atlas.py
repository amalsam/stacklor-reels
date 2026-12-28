"""Builds assets.bin for reel.cpp: a JetBrains Mono glyph atlas and a loudness curve.
usage: python3 make_atlas.py [music.wav]   (your own mono 16-bit WAV makes the lights pulse; optional)
Set FONT to use another monospace font file."""
import os, sys, wave
import numpy as np
from PIL import Image, ImageDraw, ImageFont
W, H, FPS, N = 128, 256, 60, 1792
f = ImageFont.truetype(os.environ.get('FONT', '/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-ExtraBold.ttf'), 213)
asc = f.getmetrics()[0]
with open('assets.bin', 'wb') as o:
    for c in range(32, 127):
        im = Image.new('L', (W, H)); ImageDraw.Draw(im).text((0, 200 - asc), chr(c), 255, font=f, features=['-liga', '-calt']); o.write(im.tobytes())
    env = np.zeros(N, 'f4')
    if len(sys.argv) > 1:
        w = wave.open(sys.argv[1]); sr = w.getframerate(); x = np.frombuffer(w.readframes(1 << 30), '<i2') / 32768
        r = np.array([np.sqrt((x[int(i/FPS*sr):int(i/FPS*sr)+sr//30]**2).mean()) if int(i/FPS*sr) < len(x) else 0 for i in range(N)])
        slow = np.convolve(np.pad(r, 30, 'edge'), np.ones(61)/61, 'valid'); hit = np.maximum(r - slow, 0); v = 0
        for i in range(N): v = max(hit[i], v*.90); env[i] = v
        env /= env.max() + 1e-9
    o.write(env.astype('<f4').tobytes())

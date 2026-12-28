# A whole world made of code characters

A line gets typed into an editor, the letters burst out, and the same 38,000 characters become the sun, a sea, the moon, a city, the Earth and a breaking heart, then fall back into the editor so the video loops. Every surface is covered in the program's own source code. No game engine, no graphics library, no AI video.

**Watch:** [Instagram](https://instagram.com/stacklor.dev) · [YouTube](https://youtube.com/@DeveloperAmal)

## Run it

Needs a C++17 compiler, Python 3 and the [JetBrains Mono](https://www.jetbrains.com/lp/mono/) font. Run everything from this folder.

```bash
pip install -r requirements.txt
python3 make_atlas.py          # or: FONT=/path/to/font.ttf python3 make_atlas.py
g++ -O3 -march=native -ffast-math -std=c++17 -pthread reel.cpp -o reel
./reel still 4.5 sun.ppm       # one frame, 4.5 seconds in
```

The whole 30 seconds as a video (needs ffmpeg):

```bash
./reel video 0 1792 2 | ffmpeg -f rawvideo -pix_fmt rgb24 -s 1080x1920 -r 60 -i - -pix_fmt yuv420p world.mp4
```

A frame takes about 0.4 s on one core of a 2.1 GHz Xeon, so this is around 12 minutes. To go faster, run a few frame ranges at once.

## Change it

- `words.txt` holds all the big words: text, timing, position, colour and effect. The words here are placeholders, because the ones in the reel are a song's lyrics.
- `python3 make_atlas.py music.wav` makes the lights pulse with your own mono 16-bit WAV.
- `CUTS` in `reel.cpp` sets when one scene turns into the next.

## How it works

- Each scene is a function that says where character number `i` should be at time `t`: `poseBall`, `poseSea`, `poseCity`, `poseGlobe`, `poseHeart`, `poseIde`.
- Between scenes, `blend` moves every character from its old place to its new one.
- `draw` projects a character to the screen and paints it from a font atlas, far ones first. Bloom and tone mapping are added at the end.

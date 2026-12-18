# Boot logo

At power-up the timer shows a logo for 3 seconds, then the build label
(`fw r<N>` and the rotation), then the normal screen. The logo follows the
saved display rotation.

- Skip it once: press BOOT, button A/B or the encoder while it shows.
- Turn it off or on: USB serial console (9600 baud), type `splash off` or
  `splash on`. It is saved straight away and kept across updates.
- Change how long it shows: `SPLASH_MS` in `include/config.h`.
- Change its colour (the bright parts): `LOGO_COLOR` in `include/config.h`.

## Use a different logo

The picture is stored in `include/logo.h` as 240x240 pixels, 16 shades of
grey (about 28 KB of flash). Make a new one from any JPG or PNG:

```
pip install pillow numpy
python tools/make_logo.py my-logo.jpg --preview preview.png
```

The script crops around the bright part of the picture, scales it to fit the
round screen and masks off the corners. It expects a light logo on a dark
background; add `--invert` for a dark logo on white.

# Flashing the CYD shot timer

Downloads: the newest **cyd-r<N>** pre-release on
https://github.com/1leetadmin/profitec-go-waterlevel-shottimer/releases

| File | What it's for |
|---|---|
| `e61-shottimer-cyd-full.bin` | first flash over USB (address 0x0) |
| `e61-shottimer-cyd-ota.bin` | later updates over Wi-Fi |

## First time: USB, in the browser

1. Use **Chrome or Edge** on your PC.
2. Plug the CYD into the PC (micro-USB or USB-C; if one doesn't show up, try
   the other socket). The CYD's USB chip is a **CH340**. If Windows shows no
   new COM port, install the CH340 driver from the chip maker (WCH, "CH341SER").
3. Open https://espressif.github.io/esptool-js/
4. Baudrate **921600** (drop to 460800 or 115200 if it fails), click
   **Connect**, pick the CH340 / USB-SERIAL port.
   * If it can't connect: hold the **BOOT** button on the CYD, click Connect,
     release BOOT when it connects.
5. Flash Address **0x0**, choose `e61-shottimer-cyd-full.bin`, click
   **Program**. Takes about a minute.
6. Press **RST** (or unplug and replug). The boot logo shows with
   "fw cyd-r<N>" at the bottom.

If the screen stays white or dark: the firmware runs but the panel type may be
wrong. Use the USB console (esptool-js has a Console tab, 115200 baud) and type
`panel 0`, `panel 1` or `panel 2` until the picture is right.

## Later: over Wi-Fi

Web page (http://e61timer.local or the IP on the Wi-Fi tab), **System**,
**Firmware update**, choose `e61-shottimer-cyd-ota.bin`. The screen shows the
progress; don't unplug until it restarts.

The browser asks for a user name and password first: user `admin`, password as
shown on the timer's **Wi-Fi** tab (or your own web password, if you set one).
Firmware for another board, and the `-full.bin` file, are refused and the timer
keeps running its current firmware. Updating this way keeps all settings.

Flashing `-full.bin` over USB erases the settings, touch calibration and shot
log. Download a backup first (web page, **System**).

## Building it yourself

```
cd cyd && pio run -e cyd
tools/merge_bin.sh "python -m esptool" e61-shottimer-cyd-full.bin   # one file for 0x0
```

GitHub builds every push to a `feat/cyd...` branch and publishes it as a
`cyd-r<N>` pre-release (workflow `.github/workflows/build-cyd.yml`).

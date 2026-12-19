# Flashing the CYD shot timer

Downloads: the newest **cyd-r<N>** pre-release on
https://github.com/1leetadmin/profitec-go-waterlevel-shottimer/releases

| File | What it's for |
|---|---|
| `e61-shottimer-cyd-full.bin` | first flash over USB (address 0x0) |
| `e61-shottimer-cyd-ota.bin` | later updates over Wi-Fi |
| `e61-cyd-sensor-node.uf2` | the RP2040 sensor node (option B only) |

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

## RP2040 sensor node (only for wiring option B)

1. Unplug the round RP2040-LCD-1.28 board.
2. Hold its **BOOT** button and plug it into the PC. A drive called
   **RPI-RP2** appears.
3. Drag `e61-cyd-sensor-node.uf2` onto that drive. The board restarts by
   itself; the dead screen stays off.
4. Optional check: open its USB serial port at 115200 baud. Every 2 s it
   prints `sensor node: IMU OK, ... frames sent`. Type `v` to see live
   vibration numbers (tap the board and they jump).

This replaces the shot-timer firmware on that board. To go back, flash the old
`e61-shottimer.uf2` the same way.

## Building it yourself

```
cd cyd && pio run -e cyd             # CYD timer
cd cyd/sensor-node && pio run -e node   # RP2040 sensor node
```

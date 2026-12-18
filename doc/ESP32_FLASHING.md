# Putting the firmware on the ESP32 (Windows)

You only need USB once. After that, updates go over Wi-Fi from the timer's web page.

## 1. Download the file

Open the releases page of the fork and find the newest release whose name starts
with **ESP32 firmware** (tag `esp32-r…`):

https://github.com/1leetadmin/profitec-go-waterlevel-shottimer/releases

Download **e61-shottimer-esp32-full.bin**.

## 2. Flash it from the browser (easiest)

1. Plug the ESP32 into the PC with a USB **data** cable (some cables only charge).
2. Open **https://espressif.github.io/esptool-js/** in **Chrome** or **Edge**
   (Firefox can't do this). It is Espressif's own flasher.
3. Under **Program**, leave the baud rate at 921600 and click **Connect**. Pick the
   port that says *CP210x*, *CH340* or *USB Serial*, then click Connect in the pop-up.
   * No port in the list? Install the USB driver for the chip on your board:
     *CP210x* (Silicon Labs) or *CH340* (WCH), then try again.
   * "Failed to connect"? Hold the **BOOT** button on the ESP32, click Connect,
     and let go once it starts talking.
4. In **Flash Address** type **0x0** and pick the downloaded
   `e61-shottimer-esp32-full.bin`.
5. Click **Program** and wait for 100 %. Then press **EN** (reset) on the ESP32 or
   unplug and replug it.

## Option: command line

If you prefer, in a Command Prompt (Python installed):

```
pip install esptool
esptool --chip esp32 --port COM5 --baud 460800 write-flash 0x0 e61-shottimer-esp32-full.bin
```

Replace COM5 with your port (Device Manager, "Ports (COM & LPT)").

## 3. Join your Wi-Fi

1. On first start the timer makes a hotspot called **E61-Timer**, password
   **espresso**. The screen's Wi-Fi page shows this too (turn the knob).
2. Join it on your phone. The setup page should open by itself; if not, open
   **http://192.168.4.1**.
3. Tap **Scan**, pick your home network, type its password, **Save & restart**.
4. The timer shows its address on the Home page (bottom line) and on the Wi-Fi
   page. Open that address, or **http://e61timer.local**, on your phone or PC.

The ESP32 only does 2.4 GHz Wi-Fi.

## Later updates (no USB)

Download **e61-shottimer-esp32-ota.bin** from the newest ESP32 release, open the
timer's web page, **System** tab, **Firmware update**, pick the file, **Upload**.

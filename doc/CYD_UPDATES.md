# Updating the CYD timer, screen safety and themes

## Why the screen can go white, and what the timer does about it

A white screen means the backlight is on but the screen chip was never set
up correctly. The usual cause is the wrong **panel type** for the board. The
CYD is sold with two different screen chips (ILI9341 and ST7789) that look
identical from the outside, and the chip doesn't reliably report which one
it is.

Since cyd-r8 (tightened in cyd-r9) the timer protects against this in three ways:

1. **Every screen change has to be confirmed.** Panel, invert, swap red/blue
   and rotation all count, whether you change them on the screen, on the web
   page or over USB. After a change a black-on-white box asks "Can you read
   this?". If you don't tap **Keep** twice within 15 seconds, the old setting
   comes back by itself. A setting you can't see therefore never sticks.
   Touches only count once the finger that made the change has lifted and a
   second has passed. Keep also needs two separate taps. That way a finger
   still on the screen, or one stray touch on an unreadable screen, can't
   accept it.
2. **Screen rescue with no screen at all.** Press **RST** three times in a
   row (or unplug and replug three times), each within 8 seconds of the last
   start. The timer then tries the next panel type: ILI9341, then ST7789,
   then ST7789 alt. It also resets invert and swap. It shows the same "Can
   you read this?" box. Tap **Keep** twice to keep it. If nobody taps within
   15 s, it goes back to the last setting that was confirmed, so stray resets
   (a power flicker, a PC tool resetting the board) can't leave a good board
   on a white screen. Still white? Do the three resets again, before the 15 s
   run out, to try the type after that.
   The last confirmed setting is stored apart from the other settings. A
   change that wasn't confirmed before a restart asks again at the next
   start.
3. **USB console**: `panel 0`, `panel 1` or `panel 2` (115200 baud) sets it
   directly.

The hotspot password is shown only on the timer's Wi-Fi tab. It is never
printed over USB and is left out of backup files.

A missing GY-521 is retried once a second, so the USB log stays readable.
The timer goes back to full speed as soon as the sensor answers.

A restored backup keeps this board's own screen settings, so a backup from
the other timer can't blank this one.

The timer doesn't use the BOOT button (GPIO0) for anything, so the PC's
serial auto-reset can't change its settings. That fault was in a test file,
not in the timer.

Default panel (cyd-r10 on): **ILI9341** (panel 0: ILI9341 start-up, no
inversion, landscape MADCTL 0x28). All colours were confirmed correct on
Peter's two-USB board. cyd-r8 and cyd-r9 defaulted to panel 1 (inverted), so
after a full flash of those, colours look like a negative: choose Setup >
Panel > ILI9341 or type `panel 0`. If a board is white on first start, use
the screen rescue.

## Firmware updates over Wi-Fi (OTA)

1. Download `e61-shottimer-cyd-ota.bin` from the newest `cyd-r` release:
   https://github.com/1leetadmin/profitec-go-waterlevel-shottimer/releases
2. Open the timer's web page: `http://e61-rocket.local` or
   `http://e61-vbm.local`, or the IP on the Wi-Fi tab, or scan the QR code
   there.
3. **System > Firmware update**: choose the `-ota.bin` file and press Upload.
   The timer refuses an update during a shot.
4. It restarts on the new version. If the new firmware doesn't stay up for
   60 seconds, the timer goes back to the previous version by itself
   (rollback).

Settings, calibrations, the shot log and the extra themes are all kept.
Only the `-full.bin` file, flashed at 0x0 over USB, wipes everything.

## Extra themes over Wi-Fi (no firmware update)

1. Write a themes file, or start from `doc/themes/example-themes.json`. It
   is a list of up to 40 looks, each with a name and ten colours:

   ```json
   [{"name": "Brass", "bg": "#0C0A06", "fg": "#F4E7C8", "dim": "#9C8A68",
     "accent": "#C9A04A", "green": "#7CC36A", "orange": "#E0A040",
     "red": "#D85040", "track": "#2E2818", "button": "#463C28",
     "ink": "#0C0A06", "flags": 0}]
   ```

   * `bg` background, `fg` text, `dim` secondary text, `accent` highlights.
   * `green`, `orange` and `red` are the timing zones.
   * `track` is the empty part of the ring and the tab bar, `button` is the
     button colour, and `ink` is text on accent-coloured buttons.
   * `flags`: 0 = normal, 1 = one colour (no zones), 2 = progress bar
     instead of the ring.
   * Names are up to 15 characters.
2. On the web page: **System > Extra themes > Upload themes**. The timer
   checks the file first. A mistake is reported (for example "Brass: "red"
   needs a colour like "#1A2B3C"") and nothing changes.
3. Pick the look in **Setup > Theme** (or on the web page). Extra themes come
   after the built-in ones. Uploading a new file replaces the extra themes;
   the built-in ones never move.

The screen uses 8-bit colour, so colours that are close can come out the
same.

#!/bin/sh
# Make one file that flashes at address 0x0 (bootloader + partitions + app).
# Usage: tools/merge_bin.sh <esptool command> <output.bin>
set -e
B=.pio/build/esp32
BOOT_APP0=$(ls ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin)
$1 --chip esp32 merge-bin -o "$2" --flash-mode keep --flash-freq keep --flash-size keep \
  0x1000 $B/bootloader.bin 0x8000 $B/partitions.bin 0xe000 "$BOOT_APP0" 0x10000 $B/firmware.bin

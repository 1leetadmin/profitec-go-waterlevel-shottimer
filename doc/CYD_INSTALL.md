# Fitting the CYD timer to the Rocket and the VBM

One CYD per machine, same firmware. Both are E61 machines with a vibration
pump, so the steps are the same; only the calibration differs, and each timer
keeps its own (Setup > **Machine**). **Untested on hardware**: treat the spots
below as starting points and let the signal meter decide.

## 1. Bench test first (bare board)

Before anything goes near the machine:

1. Flash it (`doc/CYD_FLASHING.md`) and power it from USB on the desk.
2. Check the screen colours (Setup > Panel) and touch (hold the screen during
   the logo to calibrate).
3. Plug in the GY-521. Home must not say "No vibration sensor".
4. Setup > **Signal meter**, tap the desk: the bar jumps. Setup > Test beep.
5. Join Wi-Fi, open the web page, download a **backup**.

## 2. Find the sensor spot (tape it on first)

Tape the GY-521 on with masking tape and try 3 or 4 spots with the pump
running (flush the group), watching Setup > **Signal meter**. The spot with
the biggest "pump/quiet x" number wins (above x6 is good). Then also run the
grinder: the bar should stay well under the orange line.

Good spots, in order:

1. Rigid metal **near the pump**: the frame or base plate next to the pump
   bracket, or a side panel's lower edge close to the pump (side panels are
   reachable from outside on both machines; the drip-tray area under the
   cup grid is also close to the pump).
2. The **frame/chassis** away from the group and boiler.

Avoid:

* The **group head and boiler**: too hot (over 90 C) for the GY-521 and tape.
* Thin, loose or rattling panels (the cup tray, the cup rail).
* Rubber feet or anything on a rubber mount: they soak up the vibration.

## 3. Fix it properly

* **Screw** it on (the GY-521 has two 3 mm holes; M3 screw and nut through a
  panel hole, or an M3 nylon standoff) or use thin **heat-rated** double-sided
  tape (acrylic VHB-type, rated to 90 C or more). Thick foam tape damps the
  signal.
* **Insulate the back**: a small piece of Kapton tape or a thin silicone pad
  between the board and warm metal stops shorts and slows heat. Keep it thin.
* The GY-521 is fine to about 85 C; if the spot gets too hot to hold a hand
  on, pick another.

## 4. Cable

* **Solder** the four wires to the GY-521 (no loose Dupont jumpers: they
  shake loose on a vibrating machine). Heat-shrink each joint.
* Keep it **short** (under 1 m) and away from the mains cable, the pump and
  the heating element wiring.
* **Strain relief**: tape or clip the cable to the frame 5 cm from the
  sensor, so pulls don't reach the solder joints. A drip loop stops water
  running down the cable into the CYD.

## 5. Power

* A separate **USB phone charger** (5 V, 1 A or more) in a wall socket. Not a
  supply inside the machine: the machine's insides are mains and hot.
* **USB-A to USB-C** (or micro-USB) cable to the CYD. A right-angle plug
  helps in a tight space.

## 6. Speaker

An **8 ohm**, 0.5 to 1 W speaker, **20 mm round**, on the SPEAK socket. The
case has four small pegs on the inside of the floor that hold it over the
grille; a dab of glue keeps it there.

## 7. Case and mount

The printable case is a 3D Builds design: https://claude.ai/artifact/Pq1oobTAovMZSWJSRa9RSV
(export STL or 3MF from Share > Export there). It has two printed parts plus
the board:

* **Case**: closed top and sides, a brow with a drip edge over the screen,
  screen window with a chamfer, 4 mm light-sensor hole next to the screen,
  USB opening in the right end, microSD slot in the left end, speaker grille,
  LED glow slit, CN1 cable notch and two drain holes in the floor. The board
  screws onto four standoffs from behind (M3 x 6 self-tapping screws into
  the 2.5 mm pilots), with the glass resting on the front wall.
* **Magnetic wedge**: tips the screen back 15 degrees so it reads from
  standing. Four tabs reach into the case; four **M3 x 8** self-tapping screws go through
  the case's top and bottom into them. The back has pockets for four
  **10 x 3 mm** neodymium disc magnets (glue them in, same pole out), two
  4.5 mm screw holes as a fallback, and two pin holes for **BOOT** and
  **RESET**: lift the timer off the machine and press through the back.
* **Important: the side panels of the Rocket and the VBM are most likely
  stainless steel, which magnets barely stick to.** Test with a fridge magnet
  first. If it doesn't hold, stick a thin steel plate (a self-adhesive
  "magnet mount plate" or a 90 x 70 mm piece of mild steel with heat-rated
  VHB) on the panel and let the magnets hold onto that. The 3D design shows
  it this way. You can still lift the timer off for cleaning.
* Print in **PETG or ASA** (PLA softens near a warm machine), 3 walls,
  20 % infill, case printed face down, wedge on its flat back.
* **Measure your board before printing.** The board size (86 x 50), the
  screw-hole spacing, the screen window, the light-sensor, USB and microSD
  positions are all settings in the design, set from typical CYD drawings.
  Change them in the design if yours differ.

Keep it to the side of the machine, away from the steam wand and the cup
area, not on top of the hot cup tray. Have someone qualified look over the
design and the mounting before you rely on it near a hot, mains-powered
machine.

## 8. Calibrate

Setup > **Machine** (Rocket or VBM), then Setup > **Auto-calibrate** with the
sensor in its final place. Pull a few shots, check the Log, and correct any
wrong ones (Make flush / Make shot) so refill learning starts.

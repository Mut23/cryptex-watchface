# Cryptex

A Pebble watchface made of block digits, like the rings of a cryptex. The middle row is the
time; the rows either side show the date, battery, temperature or steps; the top and bottom rows
are random digits. Each column spins like a ring, neighbouring columns in opposite directions.

- **Grid:** four columns by five rows of block digits. Glyphs are as wide as the gaps between
  them, and every cell is full. The three middle rows are white; the top and bottom rows are
  grey random digits hanging off the screen.
- **Rows:** the rows above and below the time can each be weekday and day (`FR27`), date
  (`11 27`), year, battery and temperature together (`8541`), temperature, battery, steps,
  random digits or blank. Battery digits are yellow, or orange at 30% and below (white on
  black-and-white watches).
- **Look:** the time row can be left plain or marked with a solid bar or an outline in a colour
  of your choice. The spinning animation can be switched off.
- **Industrial backdrop:** one continuous brushed metal plate behind the digits, with four
  vertical tread tracks marked out by machined left/right rails, punched sprocket holes at a
  fixed pitch, roller seams at the row boundaries and rivets at the ends. There are no slot
  fills, tile faces or digit backplates: the digits sit directly on the plate, so no black
  blocks appear in front of the industrial background. On colour watches the plate has a fine
  dithered vertical grain; on black-and-white watches the rails and texture are dithered
  throughout. Toggle "Industrial column backdrop" in the settings page to return to the
  original plain black face.
- **Etched digits:** on colour watches the numerals can be drawn as inlays cut into the plate
  instead of flat printed blocks: a dark upper-left wall, a lit lower-right lip and faint
  tooling marks inside the coloured inlay, so they read as etched machinery. The existing colour
  coding (white digits, yellow/orange battery, accent time row) is unchanged, and spinning,
  clipping and Quiet Time logic are untouched. "Inlay shade" drops every colour channel one step
  on the watch's 2-bit-per-channel palette (white becomes light grey, yellow a deeper brass), so
  the inlay sits deeper in the metal while keeping its hue; "Bright" restores the original
  colour. "Etched-in digits" in the settings page turns the effect off; it only applies while the
  industrial backdrop is on. Black-and-white watches have no grey levels for a bevel and keep
  their original flat glyphs.
- **Mechanical sound:** on watches with a speaker (Pebble Time 2 / Pebble 2 Duo, PebbleOS 4.9+),
  a spin is accompanied by a rolling belt loop, an escapement gear loop and a crisp locking click,
  mixed through the Speaker API for exactly as long as the rings turn. The settings page has an
  on/off switch (off = completely silent), a **when to play** condition — every spin (once a
  minute, the default), on the hour only, or on the hour within a chosen range of hours
  (inclusive start and end hour; a range that wraps past midnight is allowed) — and a volume
  slider (5–100%, default 20%). Both hourly conditions play only on the one spin that rolls the
  hour over, never on the minute spins in between; the range simply limits which of those hourly
  spins are audible. Quiet Time always mutes it, whatever the condition. Watches without a
  speaker carry no audio code or resources and show no sound options.
- **Phone link:** when the phone disconnects the watch buzzes and the row above the time reads `NOBT`.
- **Temperature:** from [Open-Meteo](https://open-meteo.com) using the phone's location, refreshed
  every 30 minutes. Location and weather are only looked up when a row shows the temperature.
- The digits are drawn in code, so there are no font resources and it scales to every Pebble.

## Build and install

    python3 tools/generate_audio.py       # optional: regenerate the three mechanical PCM clips
    pebble build
    pebble install --emulator emery        # Time 2 emulator
    pebble install --adb <device-serial>   # watch, through a USB-connected Android phone

## Credits

The design follows [Slides of Time](https://apps.repebble.com/slides-of-time_555283c7efff0cc8e50000b0)
by Morris, itself based on the Enigma watchface by Alex Kirov and Neal Patel shown during the
Pebble Time Kickstarter. The code and glyphs here are written from scratch.

The mechanical sound design follows [Logograph](https://github.com/ping840907/Logograph) by
Sloth8497 (MIT): the PCM clips in `resources/data/` come from `tools/generate_audio.py`, with its
frequency-band separation, coprime loop lengths and peak-headroom budget, and are played back
through the Pebble Speaker API. The industrial backdrop takes the same project's brushed chassis,
recessed vertical tread tracks, punched sprocket holes, machined rails and rivets as its design
reference; the drawing code here is written from scratch for this watchface.

## Licence

MIT; see `LICENSE`.

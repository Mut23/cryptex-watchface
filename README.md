# Mut's Slides Time

A Pebble watchface made of block digits, like the numbered rings of a combination lock. The
middle row is the time; the rows either side show the date, battery, temperature or steps; the
top and bottom bands carry no digits. Each column slides like a ring, neighbouring columns in
opposite directions.

- **Grid:** four columns, five row bands. Glyphs are as wide as the gaps between them, and
  every visible cell is full. Only the three middle rows show digits; the top and bottom bands
  are empty of digits (on the industrial plate they are warning tape). Random digits still fill
  the spinning strips behind the scenes so the rings keep their sliding motion.
- **Rows:** the rows above and below the time can each be weekday and day (`FR27`), date
  (`11 27`), year, battery and temperature together (`8541`), temperature, battery, steps,
  random digits or blank. Battery digits are yellow, or orange at 30% and below (white on
  black-and-white watches).
- **Look:** the time row can be left plain or marked with a solid bar or an outline in a colour
  of your choice. The spinning animation can be switched off.
- **Background styles:** the "Background style" setting offers three faces behind the digits.
  *Plain black* is the original. *Industrial plate* is one continuous brushed metal plate with
  four vertical tread tracks closed on both edges by the same continuous 1 px line (black on
  colour watches, white on black-and-white), a bright rail on the left and matching 4 x 4
  sprocket holes punched through both edges, spaced by their own size and the track width,
  plus a fine dithered vertical grain on colour watches. The topmost and bottommost row bands
  are trimmed with yellow/black 45-degree diagonal caution stripes as a warning decoration and
  show no random digits; only the narrow margins beyond the two outer track lines carry the
  same tape, so the digit columns stay plate grey while all four sides still form one frame
  with clean corners. The closed lines, rail and holes
  are drawn over them so they stay unbroken, and even a spinning glyph never crosses the tape.
  Black-and-white watches use white in place of yellow. It has no 2 px dark borders, corner rivets, horizontal
  seams, slot fills, tile faces or digit backplates, so no black blocks appear in front of it. *Dark obsidian* is a second, quieter face: charcoal-grey frosted glass
  (a fine 5/16 dither of dark grey over black, since the watch palette has no grey between the
  two) and a 1 px dark-grey closed line on both edges of each column, with no rails, sprocket
  holes, seams or rivets. Digits sit directly on either plate, and the colour coding plus the
  time-row bar or outline are unchanged on all three.
- **Etched digits:** on colour watches the numerals can be drawn as inlays cut into the plate
  instead of flat printed blocks, in three clean layers: a black groove wall 1 px up-left, a
  light-grey lit lip 1 px down-right, and the coloured inlay at its true position. There are no
  tooling marks inside the groove. The inlay always uses its original colour, so the existing
  colour coding (white digits, yellow/orange battery, accent time row) is unchanged; spinning,
  clipping and Quiet Time logic are untouched. "Etched-in digits" in the settings page turns the
  effect off; it only applies with the Industrial plate background. Black-and-white watches have
  no grey levels for a bevel and keep their original flat glyphs.
- **Mechanical sound:** on watches with a speaker (Pebble Time 2 / Pebble 2 Duo, PebbleOS 4.9+),
  a spin is accompanied by a pure escapement tick-tock (four clean "tick / tock" impulses every
  500 ms, alternating timbres) played as a single Speaker API track for exactly as long as the
  rings turn, followed by one crisp detent click when the last ring locks in. There is no noise
  bed, no rolling friction loop and no filter tail between ticks — the gaps are digital silence.
  The settings page has an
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
Sloth8497 (MIT): the PCM clips in `resources/data/` are generated by `tools/generate_audio.py`
and played back through the Pebble Speaker API. That project's multi-track frequency-band
separation has since been simplified here to one pure escapement impulse track, with the rolling
noise bed removed. The industrial backdrop takes the same project's brushed chassis,
recessed vertical tread tracks, punched sprocket holes and machined rails as its design
reference; the drawing code here is written from scratch for this watchface.

## Licence

MIT; see `LICENSE`.

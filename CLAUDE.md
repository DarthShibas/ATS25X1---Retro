# MIKA for the ATS25X1 receiver: how to work here

- Everything is in `src/main.cpp`. The version is `FW_VERSION` there. There are no transmitter, channels or KITSUNE CPS here, so the
  part about radios that transmit doesn't apply
- GitHub builds and releases by itself on every push that changes more than `.md` files, and the radios find that release with
  FW UPDATE. Raise `FW_VERSION` with every such push. For a push without a new version, put `[skip ci]` in the message, or the release
  of the same version is made again
- There is no emulator yet, so no pictures. Photos of a real screen are welcome: no WiFi names, addresses or places in them

<!-- shared: the text below is the same in every MIKA and KITSUNE repository. Change it in all of them. -->
## The front page is part of every update

An update isn't finished until GitHub shows it. With **every** change that reaches a radio:

1. Raise the version in the source, build, test, and put the new firmware file in place of the old one.
2. `README.md` describes what the current version does, as a whole. Change Highlights, keys, settings, power, limits and install steps
   wherever the update made them different. Nothing outdated stays.
3. `README.md` has one "New in" section, for the current version. The one before moves to the top of `CHANGELOG.md`, which has them all.
4. Take new pictures from the released firmware if a screen has changed. Then set `pictures` in `tools/page.json`.
5. `python3 tools/check_page.py` must say ok.
6. Fetch first, because other chats push here too, and keep their changes. Then push to `main`.
7. If the radio is in KITSUNE CPS, its firmware goes there too, with a new version of the program (`cps/release.py` in KITSUNE-RT-4D), and
   the tables on that page are brought up to date.

Order of the page: icon, title with the version, what it is and that it is unofficial, how far it is tested, pictures, **Highlights** with
the best first, **New in**, **Install** (update mode, broken-off update, going back), **Buttons and settings**, **Transmit power**, **When it
transmits**, **What it can't do**, **Build**, **The other radios**, **License**. A receiver leaves out the two about transmitting.

## The same on every radio that transmits

- **Buttons:** upper side key power, held spectrum. Lower side key weather, held monitor. EXIT goes back, and on the main screen
  switches A/B. `*` scans, held it locks the keys, unless the lock is printed on another key. `#` channels or VFO, in FM the list or
  the frequency. Held digits: 0 FM broadcast, 1 scan, 2 A/B, 3 channels or VFO, 4 copy frequency, 5 weather, 6 power, 7 VOX, 8 reverse
- **Power:** Low 1 W, Medium about half of High but 2.5 to 4.5 W, High all the radio has. No others. GMRS 8 to 14: half a watt, narrow
- **FM broadcast:** 40 stations with names, RDS where the chip has it
- **Update mode:** hold PTT and switch on. The maker's own loader is never overwritten
- **Lamp:** green while a computer reads, red while it writes, flashing during an update and while scanning ("Scan lamp", on as standard)
- **Standard settings:** transmit limit 3 minutes, light 30 seconds, dual watch, key beep, quiet tail and battery saver on, scan goes on
  after the signal, VOX, roger beep and weather alert off
- **Every setting and button is in KITSUNE CPS too**, with the same name
- Where a radio can't do one of these, its page says so

## Always

- Plain English, for people who use radios. Say honestly what was measured, what was tried on a real radio, and what only in an emulator
- No personal data: made-up channel names and stations, no backups, no call signs, no place names of the owner
- No code or files of the makers. Keep the credits and licenses of others
<!-- end of shared -->

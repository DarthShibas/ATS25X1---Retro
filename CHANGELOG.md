# Release notes

Each new version appears on the Releases page. Older versions are not kept.

## 6.41
- The screensaver shows the battery: a symbol and the percent under the weather, with the green bolt while charging.

## 6.40
- Touching the frequency or the dial now acts when you let go: a tap tunes (or opens the keypad), a hold of about a second saves the station or rescans the graph. Before, the touch tuned the moment the finger landed, so holding still changed the frequency.

## 6.39
- The green RDS indicator is back. Since 6.30 the volume area was cleared too far to the left and wiped the RDS label each time the top bar was redrawn. (The 6.38 change to the RDS set-up is harmless and stays.)

## 6.38
- RDS: the chip's RDS decoder is now switched on again after the chip has settled, at power-on and after every change to FM. A setting sent too early after a chip power-up could be lost, which would leave the green RDS indicator off.

## 6.37
- Weather now refreshes every 10 minutes (it was every 30). The clock is checked at the same time. A failed update is retried after 2 minutes.

## 6.36
- A new MIKA icon, a Shiba Inu instead of the fox: on the start screens, the screensaver and the FIRMWARE UPDATE screen.

## 6.35
- Pop when switching LSB <-> USB: the chip was powered up again for every sideband change. The sideband is now simply changed in the next tune command, with no power-up.

## 6.34
- FIRMWARE UPDATE screen redesigned: MIKA fox, a title bar with the name, and text that shrinks to fit so "CHECKING FOR UPDATES ..." is no longer cut off at the edge.

## 6.33
- Long-press the band graph (the dial in GRAPH style) to scan the band again right away. It is silent while it sweeps and returns to your station.

## 6.32
- The shortwave broadcast bands are now named SW (49m SW, 31m SW and so on) instead of BC. Saved frequencies for each band are kept.

## 6.31
- Pop when going from FM to a HAM band and from a HAM band back to broadcast: loading the SSB patch powers the chip up twice more, at full volume. The chip is now muted right after each of those power-ups.

## 6.30
- BFO fine tuning for SSB (ham bands and shortwave in LSB / USB): press the knob to move the focus tune -> volume -> BFO. The top bar then shows B+0 and the knob changes the BFO offset in 10 Hz steps (up to 3000 Hz either way). Tap the readout to set it back to 0. The setting is saved. Focus returns to tuning after 5 seconds.

## 6.29
- Each band now remembers the last frequency (and mode) you used on it, also after a restart. Choosing FM no longer jumps back to 98.1 MHz.

## 6.28
- Pop when selecting FM, or leaving FM for MW / LW: the chip lowers its volume gradually, and it was powered down before that finished, which cuts a loud FM signal off abruptly. The radio now waits for the mute to finish first.

## 6.27
- Remaining pops (power-on, and switching to FM / LW / MW): after each radio-chip power-up the library played the chip at its default full volume for about 10 ms before muting. That wait is now only 3 ms, and the radio tunes again after the chip has settled and before the sound fades in. The SSB patch loader keeps its normal wait.

## 6.26
- Pop when recalling MEM stations (and when changing band, mode or typing a frequency): the sound is now muted before the chip is reconfigured and fades back in once it has settled.

## 6.25
- Power-on pop: the video showed two pops about 0.3 seconds apart. The radio chip was being powered up, then powered down and up again by the library. It is now powered up once, and changing FM stations or presets no longer power-cycles it either. The hardware mute pin option did nothing on this board and is removed.

## 6.24
- TIME LEFT shows an estimate right away (starts from a typical battery and learns, remembered between restarts) instead of "MEASURING" until three battery steps had passed.
- Boot: the display starts with the backlight off and the light fades up over the boot screen. A sudden full-power backlight at power-on can make the speaker thump.

## 6.23
- FW UPDATE no longer drops your WiFi: if the radio is already connected it uses that connection and stays connected afterwards; if not, it joins, checks, and the normal background connection comes back by itself.

## 6.22
- SYSTEM screen no longer flickers: a row is redrawn only when its text changes. The charge-pin millivolt number is gone from the battery row.

## 6.21
- RDS TEST screen removed (RDS works). The SYSTEM screen keeps BACK and FW UPDATE.

## 6.20
- Menu cut down to three pages (DISPLAY, RADIO, SETTINGS) plus the WIFI menu. Removed from the menu and now automatic: SYNC EVERY (fixed at 30 minutes), SYNC NOW, BATTERY CAL, CHARGE SENSE (auto), CLOCK SYNC, TIME ZONE and AUTO LOCATION, TOUCH CAL (hold the knob while switching on), KNOB DIR and STEPS, BL POLARITY, BFO DIRECTIONS, HW MUTE PIN, SCOPE SPEED, GRAPH SCAN, RDS ACCURACY, SEEK LEVEL and FM SOUND. The rarely needed ones can still be changed on the update web page.

## 6.19
- Power-on pop: the radio chip is now started with its own start-up steps and muted within a few milliseconds. The library's start-up left it playing static for about 0.3 seconds.
- The MIKA fox on the screensaver is almost twice as big (60 pixels).

## 6.18
- The MIKA fox no longer has purple corners (the see-through colour was being drawn on the screensaver).

## 6.17
- Charging bolt: a small battery voltage step right after the radio itself changes its load (WiFi on or off, screen brightness, volume) is no longer taken for a charger, which was making the bolt appear when nothing was plugged in.
- New WiFi symbol (a dot with three arcs). A red slash means WiFi is on but not connected; the symbol is hidden while WiFi is off between syncs.
- The home-WiFi link always starts at full transmit power, and the SYSTEM screen says why WiFi is not connected (network not found, wrong password, link lost).

## 6.16
- The MIKA fox is on every boot screen (above the name) and on the screensaver next to the time and weather, with the version underneath. The boot screen no longer shows the theme character.

## 6.15
- FW UPDATE now looks for new versions in the renamed GitHub repository (MIKA-ATS25X1). Versions before 6.15 still find updates through GitHub's automatic redirect.

## 6.14
- The radio and firmware are now called MIKA ATS25X1 (boot screen, update web page, WiFi names). Its own WiFi is MIKA-ATS25X1-UPDATE and the home-WiFi address is http://mika-ats25x1.local. The "Retro" dial style is now called Classic.
- The loud pop at power-on is fixed: the chip is muted the moment it starts and the sound fades in after the tuner has settled, which also retunes the station once more so it no longer starts as static.

## 6.13
- SYSTEM screen: title line is now "MIKA ATS25X1 V" and the version. BUILD, CHIP and FLASH rows were dropped; CLOCK, WEATHER and PRESETS rows were added.

## 6.12
- Touch the big frequency on the main screen to type a frequency on a keypad.
- MENU > TOOLS > PRESET SCAN: steps through your saved presets, 6 seconds each, until you touch the screen or turn the knob.
- MENU > TOOLS > NIGHT DIM: lowers the screen brightness from 22:00 to 06:00.

## 6.11
- WiFi transmit power is lowered during updates to reduce static from the speaker. If it is still there, try MENU > SYSTEM > HW MUTE PIN (HIGH, then LOW).

## 6.10
- FIRMWARE UPDATE (check GitHub and install) is the FW UPDATE key on the SYSTEM screen (MENU > SYSTEM).
- WIFI menu is now: WIFI CHANGE (FORGET key is on its keyboard screen), BROWSER UPDATE (the old browser update), WEB PASSWORD. WIFI PAUSE was removed.

## 6.8
- Shortwave guide now also shows which bands are likely open right now (day, dawn/dusk or night, from the sun's height at your location) and whether the frequency you are on is a good or poor choice. Switch it with MENU > TOOLS > SW GUIDE.
- FIRMWARE UPDATE: the radio joins your saved home WiFi, checks the newest release of this repository and, if it is newer, downloads and installs it itself. It asks before installing. A failed download leaves the current version running.

## 6.7
- The radio is silenced while the update screen is open, so there is no static or buzzing during an update. Sound returns when you press CANCEL.

## 6.6
- Stations that cycle or scroll their name through the 8 letters (for example NORTHEAST, PUBLIC, RADIO) now show the collected words as one scrolling line instead of a label that jumps. It is detected after four name changes within 20 seconds. RDS TEST shows the collected line on the LABEL row.

## 6.5 (clean-up)
- Removed the alarm, the station log and the low-battery shutdown (and their menu rows, web page entries and saved settings). The low-battery warning message and the TIME LEFT estimate in SYSTEM INFO stay.
- Removed leftover code from earlier versions (unused helper functions, a write-only variable, an unreachable live-charge row, old setting names). Menu pages are now DISPLAY, RADIO, CLOCK, TOOLS, SYSTEM, ADVANCED and the WIFI menu.

## 6.0 - 6.4
- Themes: Default, season themes, Sunset, Night Red, Night Green, Holidays, Halloween, FRI 13, Shiba Inu and more.
- RDS TEST screen (MENU > SYSTEM > RDS TEST) shows the raw RDS data; RDS groups are now counted once each, so the quality indicator and the votes are real.
- Charging bolt detected from the battery voltage (AUTO charge sense, the default); the charge pin of this board carries no signal.
- Volume knob: press to select volume, it returns to tuning after 5 seconds (all timers are now safe against clock wrap-around).
- Removed the old audio analyzer; the dial styles are Classic, Graph (band scan) and Trend (signal strength over time).
- No built-in location or station names; weather starts once your location is found or entered.
- GitHub builds `ats25x1_update_vX.Y.bin` (browser update) and `ats25x1_full_install_vX.Y.bin` (first USB install).

## Earlier
Versions before 6.0 are summarised in this list only: first custom firmware, FM RDS with voting and station names, scope and waterfall, WIFI update page with web password, backup and restore, seek scan, shortwave guide, Halloween and FRI 13 themes, SYSTEM INFO screen.

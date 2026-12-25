# ATS-25X1 Retro Receiver (minimal firmware)

A small, flicker-free firmware for the ATS-25X1 (ESP32 + Si4732 + ILI9341 + touch + encoder).

**Features:** FM with RDS (station name, radiotext, stereo), AM (LW/MW/SW), SSB (LSB/USB),
28 bands (US-friendly FM/MW grids, SW broadcast bands, ham bands, CB), 36 memory presets,
battery readout, touch and encoder control, amber/cream/brass retro look with an analogue dial.
No WiFi in normal use (only in the optional update screen), no decoders.

> Hobby firmware written for one radio and tested on it. Keep a backup of the stock firmware before flashing (see README).

## Changes in 6.4
- XMAS is now HOLIDAYS, for Thanksgiving, Christmas and New Year: a turkey in a Santa hat whose tail bursts like fireworks, with snow and confetti falling.

## Changes in 6.3
- Themes: the same set as on the other color radios. AMBER is now AUTUMN (falling leaves), GREEN is now SPRING (flower and petals), ARCTIC is now WINTER. New: SUMMER, SUNSET, NIGHT RED and NIGHT GREEN. The night themes use one color only, so your eyes stay used to the dark. FRI 13 stays special to this radio.

## Changes in 6.2
- NEW theme DEFAULT: black, white and blue, green and red only where they mean something. The same look as the Default theme of MIKA on the RT-890. It has a little radio as its character and nothing falling. A new radio, or RESTORE DEFAULT SETTINGS, starts with it; the theme you use now stays when you update.

## Changes in 6.1
- Privacy clean-up: no built-in location or local station names anywhere in the code, web page or docs (see 6.0 notes below).

## Changes in 6.0 (clean-up release)
- No built-in location: weather starts only once your location is found automatically (or entered on the web page). Examples in the docs and web page use made-up stations and places.
- Removed all the old audio-analyzer / I2S sampling code (about 400 lines) and its menu rows and saved settings; none of it ran any more. Old saved settings from earlier versions are erased on first start.
- Every timer in the main loop now survives the "elapsed time looks huge" slip that had broken the volume knob in 5.6.
- Names fixed: the scan-based dial is called GRAPH everywhere (menu, web page), WIFI > FIRMWARE UPDATE in all messages.
- Web settings buffer made larger so the settings page can never be cut off.
- Documentation: new README (install from stock, browser update, web page), INSTALL_MAC brought up to date, GitHub now builds the .bin files.

## Changes in 5.8
- RDS: groups were being counted again and again (about 31 per second, real RDS is about 11). The radio now only takes a group when one is really waiting, so votes, quality and RDS TEST numbers are real.

## Changes in 5.7
- Fixed: pressing the knob to select volume was cancelled instantly (a timing slip in the 5-second return-to-tune check), so the knob kept tuning.

## Changes in 5.6
- Charging detect more sensitive (0.04 V step). SYSTEM INFO battery row now also shows the charge pin reading (pinNNNmV) so we can see what the hardware reports.

## Changes in 5.5
- NEW: RDS TEST screen (MENU > SYSTEM key > RDS TEST). Shows live what the chip receives: sync, groups per second, raw PI code, genre, raw station name, the name shown, call letters, label, group counts and raw radio text. Film it on a station with trouble.
- Simpler RDS timing: fewer confirmations before a name or text is accepted (names about 2x faster), label settles after 3 s instead of 6 s.
- Charging indicator: new AUTO charge-sense mode (now the default). It uses the charge pin if it goes high, and also detects the quick battery-voltage rise when USB power is plugged in. Menu > Radio/Advanced "CHARGE SENSE" still has OFF / HIGH / LOW / AUTO. (The pin turned out not to carry any charge signal on this board; the voltage detector does the work.)

## Changes in 5.4
- RDS display rework: the fixed label now shows the call letters decoded from the station's ID code, or else a station name that has stayed unchanged for 6 seconds (stations that send rotating text in the 8-letter name field, such as song fragments, no longer change the label or get saved as station names).
- The scrolling line no longer jumps back to the start each time the radio text gains or corrects a character, and text that fits on the screen stays still instead of scrolling away (this also fixes information seeming to disappear a couple of seconds after waking from the screensaver).

## Changes in 5.3
- The station name / call letters are now a fixed label at the left of the upper line and only the radio text scrolls (the call letters no longer scroll off screen). US stations send an ID code from which the radio works out the four-letter call sign (for example WMHT); if there is no usable code, the station name is shown instead. If a station sends a name different from its call letters, the name starts the scrolling text.

## Changes in 5.2
- Removed the built-in city list (the radio should not be tied to one area). Cities are now entered only on the web page's Station names box (`99.5,WXYZ,Springfield`); any cities saved by v5.1 are cleared.

## Changes in 5.1

## Changes in 5.0
- STATION LOG (MENU > TOOLS page > STATION LOG): every FM station that stays tuned for 10 s with a decent signal, or whose name the radio decodes, is logged (frequency, name, signal, time). Tap an entry to tune it. Also downloadable from the web page (station-log.csv). Keeps the newest 40.
- ALARM (MENU > ALARM page): on/off, hour, minute (5-minute steps), preset 1-36, days (daily, weekdays, weekends). It tunes the preset and raises the volume slowly over about a minute. Knob press = snooze 9 minutes, touching the screen = stop the alarm. If the radio is in sleep mode, it wakes itself shortly before the alarm time (it needs the clock to have been set).
- SEEK SCAN (MENU > TOOLS page): walks the whole FM band, stores every good station in free presets (skips ones already stored, strongest first if there are not enough free presets). Knob press cancels.
- LOW BATT OFF (TOOLS page, default on): when the battery stays under 3.25 V for 30 s and is not charging, the radio shuts down cleanly. SYSTEM info now also shows an estimated TIME LEFT (it needs a few percent of discharge to measure).
- Settings backup: the web page has DOWNLOAD BACKUP / RESTORE BACKUP (settings, presets, station names and cities in one file).
- FM SOUND has a third choice, AUTO MONO: goes mono on a weak signal, back to stereo when it improves (3 s each way).
- SW GUIDE (TOOLS page, default on): on shortwave, shows time stations (WWV/WWVH, CHU) and the broadcast-band name for the frequency.
- City names: station names on the web page can now carry a city (for example 99.5,WXYZ,Springfield). The city shows beside the station name in the scrolling line.
- Menu is now 7 pages + the WIFI sub-menu: DISPLAY, RADIO, CLOCK, ALARM, TOOLS, SYSTEM, ADVANCED.

## Changes in 4.10
- Removed the "TAP THE S-METER TO SWEEP THIS BAND" hint from the GRAPH dial (it updates by itself).

## Changes in 4.9
- Leaving the menu (BACK or knob press) now resets it to page 1.

## Changes in 4.8
- The SYSTEM info button is now a centred SYSTEM key at the bottom of the first menu page (DISPLAY). SCREENSAVER moved to the SYSTEM page.

## Changes in 4.7
- New MENU > SYSTEM page > SYSTEM INFO: firmware version and SSB status, build date, chip and speed, flash size, free memory, uptime, battery, WiFi. Refreshes every second; BACK or a knob press returns to the menu.
- Every boot screen now shows "SOFTWARE VERSION x.y" along the bottom.
- AUTO LOCATION moved off the menu (still on the web settings page) to make room.

## Changes in 4.6
- Removed the empty menu page: the menu is 5 pages (DISPLAY, RADIO, CLOCK, SYSTEM, ADVANCED).
- WIFI is back as the third key at the bottom of the menu (PAGE, SCOPE, WIFI, BACK) and opens the WIFI sub-menu; BACK in the sub-menu returns to the page you came from. AUTO LOCATION is back on the SYSTEM page.

## Changes in 4.5
- WIFI UPDATE: CANCEL now closes update mode and returns to the main screen without restarting. DONE RESTART restarts the radio.
- New WIFI sub-menu (MENU > SYSTEM page > WIFI > OPEN): WIFI SETUP, WIFI FORGET, WEB PASSWORD, WIFI PAUSE and FIRMWARE UPDATE. The old WIFI UPDATE button is gone from the menu footer (footer is now PAGE, SCOPE, DONE).
- The WAVE dial style is replaced by TREND: a scrolling 75-second graph of signal strength (amber) and quality (green) straight from the receiver chip. It does not use the audio converter, so the analyzer engine no longer runs at all.
- Battery percentage now moves one point at a time (at most every 90 s) and only in the direction the battery really goes; slower voltage averaging.
- The knob returns from VOLUME to TUNE after 5 seconds without use.
- AUTO LOCATION and WEB ADDRESS rows removed from the menu (AUTO LOCATION is still on the web settings page).

## Changes in 4.4
- Fixed: the menu freezing on page 6 (drawing BATTERY CAL tried to read the battery while the audio engine was running). The battery read now pauses the analyzer first.
- Simpler menu: 6 pages. Removed the AUDIO page, the audio-spectrum dial style, CHARGE LIVE, KNOB STEPS, SCOPE SPEED and AUTO SCAN (they keep sensible defaults).
- Dial styles are now RETRO, GRAPH and WAVE. An old audio-spectrum setting becomes WAVE.
- WAVE is more sensitive, with smooth automatic gain; the basic audio engine is the default (the timed engine gave no data on this radio).
- WIFI UPDATE screen: buttons are now CANCEL (back to the radio screen) and DONE RESTART.

## Changes in 4.3
- **Analyzer self-repair**: your video showed the timed engine running (about 39.7 kHz) but reading a flat zero. The radio now notices a flat line within a second and automatically tries the other I2S settings (shown as f0 to f4 on the dial text). If none delivers audio it switches to the BASIC engine by itself.

## Changes in 4.2
- **New audio analyzer engine**: the audio is sampled on a hardware clock (I2S + DMA at about 40 kHz) and a background task runs a 1024-point FFT on overlapping windows. 16 bands (50 Hz to 16 kHz), about 30 updates a second, no blocking of the screen, RDS or touch. The measured sample rate is used for the band edges.
- **New dial style WAVE**: a VU meter on top and the live waveform below.
- **AUDIO ENGINE** setting (MENU page AUDIO, or the web page): TIMED (default) or BASIC (the old method). If the timed engine cannot start or delivers nothing, the radio switches to BASIC by itself; the dial diagnostic then shows "BASIC*".
- While an analyzer dial is shown, battery and charge are read in a short pause every 20 seconds (the converter cannot do both at once).
- Menu: new AUDIO page (AUDIO PIN, AUDIO ENGINE).

## Changes in 4.1
- **Battery %**: no more jumping up and down. Readings now drop the highest and lowest samples (speaker and WiFi spikes), are averaged over about a minute, and the percentage only goes down while discharging and up while charging.
- **Falling things per theme**: snowflakes (XMAS, ARCTIC), blood drops (FRI 13), dog bones (SHIBA), little pumpkins (HALLOWEEN), rising embers (AMBER), phosphor rain (GREEN), sparkles (NEON). They fall across the whole screen on the screensaver and through the dial window on the main screen.
- **HALLOWEEN theme** replaces BRASS: purple-black and pumpkin orange, with a flickering jack-o-lantern that walks across the dial, boot screen and screensaver.

## Changes in 4.0
- **Seek stops on every usable signal**, with or without RDS. It steps through the FM band, checks signal strength and clean-ness, and settles on the strongest channel of a station. Press the knob to cancel. New setting SEEK LEVEL (SENSITIVE / NORMAL / STRICT).
- **Your own browser password**: MENU > WEB PASSWORD (on-screen keyboard, 8 to 20 characters) or the "Browser password" box on the web page. Sign-in name stays `radio`.
- **Audio analyzer** now uses an absolute scale, so steady music shows its real spectrum shape instead of sitting flat.
- **RDS quality** word (RDS GOOD / FAIR / WEAK) on the info line, based on how many RDS groups arrive per second.
- **Tune by name**: station names you saved on the web page become buttons that tune the radio.
- **FM SOUND** option: AUTO STEREO or always MONO (mono sounds cleaner on weak stations). The STEREO / MONO indicator no longer flickers.
- **Three new themes**: XMAS (with a blinking tree), NEON (dancing equalizer bars), ARCTIC (turning snowflake). All themes now have a character on the boot screen, dial and screensaver.
- Menu: RADIO page now holds SEEK LEVEL, FM SOUND and RDS ACCURACY.

## Changes in 3.7
- **Audio analyzer**: noise bursts were being drawn as full bars (the display jumped between all-full and flat). Each sample is now the median of three readings, each band is the median of the last three frames, the automatic gain rises in limited steps, and the treble gets a small lift.
- **RDS**: default RDS ACCURACY is now NORMAL (FAST let damaged data through, which showed up as stray characters like ";" and a station name stuck at "Q1"). Unconfirmed RadioText characters are only filled in with letters, digits and basic punctuation.

## Changes in 3.6
- **Audio analyzer**: every band is now scaled to its own recent peak, so the high bands move as much as the bass (your video showed only the low bars lighting).
- **RadioText**: characters not yet confirmed now show what was just received instead of leaving gaps, and a shorter message needs more proof before it replaces a longer one, so the scrolling text stops breaking into fragments.

## Changes in 3.5
- **Bigger boot screen**: the picture is now triple size, on every theme (tube, scope, tower, hockey mask, Shiba puppy).
- **Walking characters**: the character that walked along the dial on SHIBA now exists on every theme (AMBER tube, GREEN mini scope, BRASS tower, FRI 13 hockey mask with blood drip) and walks back and forth on the dial.
- **Bigger screensaver**: larger picture, and the theme character walks back and forth along the bottom while the clock and weather bounce around the screen.

## Changes in 3.4
- **RDS**: per-character voting for station name and RadioText, a station-name memory (the radio remembers names it decoded well), and an editable station list on the web page (`99.5,WXYZ`, one per line). Default RDS ACCURACY is now FAST; STRICT is available if you see wrong letters.
- **Audio analyzer**: the noise baseline is now learned from the live audio, so it moves with the sound on GPIO32 (where your photo showed audio present).
- **Network task**: time, location and weather are fetched in the background, so the radio never freezes while syncing.
- **Automatic location and time zone** from your internet address (AUTO LOCATION; turns itself off if you set a time zone or coordinates by hand).
- **WIFI PAUSE**: NEVER / AM-SW-SSB (quiet receiver) / BATTERY (only while charging).
- **Crash guard**: three crashes in a row make the radio start the previous firmware slot.
- **Menu regrouped** into pages: DISPLAY, RADIO, CLOCK + WIFI, WIFI + TIME, SYSTEM, ADVANCED x2.
- Web page: AUTO LOCATION, WIFI PAUSE, RDS ACCURACY, station names.

## Changes in 3.0
- If the internet time server (UDP) does not answer within 8 s, the radio reads the time from the Date header of a small web reply instead. The clock line shows NO TIME Enn only if both ways fail.
- The audio dial shows a small live reading in its top-left corner: `G32 123/6` = pin, current swing / noise swing.

## Changes in 2.9
- Joining your WiFi may take up to 30 s before it is called a failure, and the moment the link comes up the radio syncs time and weather immediately (a stale "WIFI NOT JOINED" no longer lingers).
- The weather picture now sits right after the temperature.

## Changes in 2.8
- Audio analyzer AUDIO PIN is now AUTO by default: with sound playing, the radio compares GPIO32, GPIO34 and GPIO39 with the receiver muted and unmuted and uses the pin that changes. If none does, the dial shows the three readings (and searches again every 12 s while a station is playing).

## Changes in 2.7
- MENU > RDS ACCURACY (page 7): FAST, NORMAL (default) or STRICT. Higher settings accept only cleaner RDS blocks and require more matching repeats before text is shown, so station names and radio text are right more often (slower to appear on weak stations). RDS itself cannot come from the internet; it is broadcast inside the station's signal.

## Changes in 2.6
- **Browser menu any time**: while the radio is connected to your home WiFi (CLOCK SYNC = ALWAYS) its settings page is at http://ats25x1.local (or the address under MENU > WEB ADDRESS). Sign in with user `radio` and the PIN under MENU > WEB PIN (the PIN is fixed now, not new each time). The page can change every radio setting and the home WiFi name/password. Firmware upload still needs MENU > WIFI UPDATE open on the radio.
- **Audio analyzer**: 20 kHz sampling with 512 points, 12 log-spaced bands from 63 Hz to 8 kHz, each band's own noise removed (measured with the radio muted) and faster attack.

## Changes in 2.5
- WiFi now stays connected by default (CLOCK SYNC = ALWAYS, refresh every 5 minutes; both reset to these defaults once). A watchdog rejoins your WiFi within seconds if the link drops, and WiFi modem-sleep is off in ALWAYS mode.

## Changes in 2.4
- Clock sync now waits for the internet time server's real answer (before, a saved time from before a restart could be mistaken for a fresh sync, and WiFi could switch off before the answer came). Three time servers are tried, with 12 s allowed.
- Weather fetch frees screen memory first so the secure connection fits.
- A failed sync is spelled out on the clock line: WIFI NOT JOINED, NO INTERNET TIME, or WEATHER Enn.

## Changes in 2.3
- Audio analyzer: the ADC range now adapts to the signal's DC level, the detection threshold is lower, and the "NO AUDIO" message shows avg / noise / now readings.

## Changes in 2.2
- **Home WiFi can be entered on the radio**: MENU, PAGE to 6/6, then WIFI SETUP (on-screen keyboard: name, then password). WIFI FORGET clears it.
- The clock line says NO WIFI SAVED / NO CLOCK YET, and the WiFi icon shows a red X when the clock WiFi is on but not connected.

## Changes in 2.0
- **Clock and weather come from your home WiFi only.** The station (RDS) clock was removed completely, which fixes the clock falling back to 12:00 AM. MENU > CLOCK SYNC has three modes: OFF, SYNC (joins your saved home WiFi every few minutes, then switches WiFi off) and ALWAYS (stays connected). MENU > SYNC EVERY picks 5, 10, 15, 30 or 60 minutes. Save your home WiFi once on the update page (MENU > WIFI UPDATE).
- The clock, temperature and a small weather picture (sun, moon, partly cloudy, cloud, rain, snow, storm, fog) sit under the genre line in the **same colour as the genre** on every theme.
- **WiFi signal bars** next to the battery percentage (shown while WiFi is on). The charging bolt now sits inside the battery icon.
- **Audio analyzer** now measures its input's own noise first and only moves with real sound. It keeps running when the screen dims and touching it no longer tunes. If your board does not feed audio to GPIO32 it says so on the dial (try MENU > AUDIO PIN: GPIO34 or GPIO39).
- **Screensaver** (MENU > SCREENSAVER: off, 2 to 30 min): a bouncing clock, temperature and weather with a picture per theme (tube, scope trace, radio tower, mask, running puppy). Touch or turn the knob once to wake.
- New web-page settings: clock WiFi mode, sync interval, screensaver.
- ALWAYS mode uses more battery and WiFi can add a little noise to weak stations; SYNC is the default.
- RDS: the radio cannot fetch better RDS from the internet; RDS is broadcast with the station's signal.
- USB-C to USB-C charging is a hardware matter (see the reply that came with this version); firmware cannot change it.

## Changes in 1.9
- **Silent sweeps.** The scope (and the analyzer's auto scan) now mute the receiver chip completely (hard mute) as well as turning the volume to zero, and wait a moment after the final retune before the sound returns, so the low "chirp" while stepping across a band is gone. If your amplifier still chirps, MENU page 5 (or the web page) has **HW MUTE PIN**: HIGH or LOW tells the radio to also drive the board's mute pin (GPIO27). Normal listening is not affected: if the radio goes silent after you change it, the polarity is the other one (or OFF).
- **Memory screen: hold to store.** A tap on a slot now acts when you lift your finger, so a hold (about 0.8 s) can be told apart: tap = recall that station, hold = store the current station in that slot.
- **Clock survives restarts.** The clock is kept in settings memory whenever it is trusted (internet or browser), so leaving update mode, an update, or deep sleep no longer loses it. After a real power-off it must be set again (automatic with a saved home WiFi, or use the browser button).
- **Weather.** If the first weather source fails, a second one is tried. The update page now shows the **last sync result**, the **temperature** and the **radio time with its source**, so you can see exactly what is going on (for example "no home WiFi saved" or "home WiFi not found or wrong password").
- **Battery percentage** now sits right next to the battery icon, with the charging bolt to its left.
- **RDS reworked.** The radio's raw RDS text arrives in pieces; a station name, radio text or genre is now only shown after it has been received unchanged several times in a row, so half-filled text no longer flickers. "PI" and the call letters were removed (the library returns only part of that code). The top line scrolls the station name and radio text continuously across to the genre; the lower line scrolls the genre, stereo/mono, station info and the station's own clock.
- **Dial style AUDIO** (MENU > DIAL STYLE): an old-school LED analyzer (12 bands from 100 Hz to 7.5 kHz, green / yellow / red segments, dim unlit segments, peak-hold, frequency labels) that moves with the **sound itself**, not with the radio frequency. It reads the receiver's audio on GPIO32 (the stock firmware's "audio input" pin). If no audio reaches that pin on your board, the dial says **NO AUDIO ON GPIO32 (p-p n)**; the number is the raw signal swing and should jump around when sound is playing.
- **Dial style GRAPH/BLOOD now auto-scans.** MENU > AUTO SCAN (also on the web page): OFF, ONCE per band, every 30 s, every 60 s (default) or LIVE (non-stop). The scan runs in the background with the sound muted, a bright cursor moves across the picture while it works, and it stops and returns the instant you touch or tune anything. It never starts within 3 seconds of your last touch.
- **Faster scope** (MENU > SCOPE SPEED: FINE / NORMAL / FAST), plus about 15% less overhead per sweep.
- **Shiba puppy:** on the SHIBA theme a small puppy runs back and forth along the dial (all three dial styles) and appears on the boot screen.
- **Boot screens:** FRI 13 shows a plain white hockey-style mask (generic shapes, not the film's artwork); all "edition" lines are now white; the SHIBA boot screen uses a dark cocoa panel so the white text is readable.
- **MHz / kHz label** next to the frequency is now white (dark brown on the light SHIBA theme).

## Changes in 1.7 and 1.8
- **Screen-dimming bug (fixed, 1.8).** After any touch the radio wrongly decided it had been idle for a long time and dimmed the screen straight away, so the next touch only woke it. That also swallowed the long-press. Touches, the knob and long-press now behave normally. Long-press is also steadier when the fingertip flickers.
- **Radio settings on the update page (1.7).** Open MENU > WIFI UPDATE and the page shows a **Radio settings** panel (volume, brightness, dimming, theme, dial style, AGC/attenuator, filter bandwidths, knob and backlight options, charge sense, battery adjust, clock/weather options) plus **RESTORE DEFAULT SETTINGS**. Each choice applies and saves immediately. You need version 1.7 or newer on the radio to see it.
- **Clock (1.8).** The update page has **SET RADIO CLOCK FROM THIS DEVICE**: it sends your computer's or phone's time to the radio and picks the matching US time zone, so the clock is right even with no home WiFi saved. The page also shows the radio's current time and where it came from. On the radio, the clock is **bright when it came from the internet or the browser** and **dim when it only came from the station's RDS signal** (which is often wrong). The radio has no clock battery, so after a power-off it needs the internet (automatic if a home WiFi is saved), the browser button, or an RDS clock again.
- **Sync messages (1.8).** MENU > SYNC NOW now says why a sync failed (home WiFi not found or wrong password, no internet time, or weather failed).
- Long-press to save: hold the **big frequency digits or the text lines** for about a second (not the dial or the keys).

## Changes in 1.6 (from the first test on the real radio)
**Fixed**
- **Backlight direction.** This board's backlight is active-LOW, so dimming made the screen brighter, wake-up made it dimmer, brightness 10 went black, and the first touch after a "dim" only woke the screen. Fixed (MENU > BL POLARITY if a different board ever needs the other way). Also: only the first touch after the screen has really dimmed is used up for waking.
- **Knob direction** is now clockwise = up for tuning and for volume (MENU > KNOB DIR).
- **Knob steps.** Your knob sends twice as many pulses per click as assumed, so one click moved two steps. The default is now 8 pulses per click (MENU > KNOB STEPS: 2 / 4 / 8 if it ever needs adjusting). FM tuning is **100 kHz** per click by default.
- **Volume** is now **0 to 30**, with 30 = full volume. Step 1 is the quietest usable level and every step is clearly audible. (The saved volume restarts at 18.)
- **RDS reading.** The radio chip queues about 11 RDS groups a second and each read returns only one; the old code read five a second and missed most groups, including the once-a-minute clock group. It now drains the queue about 25 times a second, so station name, radio text, genre, call letters and the clock arrive much faster and more reliably, and old data is cleared when you retune.
- **RDS clock** was stuck because it was shown only at the moment its group happened to arrive. It is now remembered and keeps counting (the RDS time is the station's own local time; some stations send it wrong).

**New**
- **Battery percentage** instead of volts, with a green **lightning bolt** while charging. Battery curve is for a 3.7 V / 2000 mAh Li-ion cell charged to 4.2 V. Voltage is still shown in MENU > BATTERY CAL.
- **Charge detection** uses the stock firmware's "battery charge" input (GPIO36). I could not see how it is wired, so MENU page 2 has CHARGE SENSE (OFF / HIGH / LOW) and a live CHARGE LIVE reading in millivolts. Plug the charger in and out and watch the number: if it goes above about 1000 mV when charging, use HIGH; if it drops below, use LOW; OFF hides the bolt.
- **Scrolling RDS.** The upper line scrolls the station name and radio text smoothly across the screen up to the genre (e.g. Top 40). The lower line scrolls extra information: call letters (decoded from the US RBDS code), PI code, stereo/mono. At the right of the lower line is the **clock and outside temperature**.
- **Clock and weather.** With a saved home WiFi (see WIFI UPDATE) the radio sets its clock from the internet and reads the outside temperature a few seconds after power-on and then every 30 minutes (WiFi is off the rest of the time). Settings are on MENU page 4: CLOCK SYNC (AUTO/OFF), SYNC NOW, TEMP UNITS (F/C), TIME ZONE (Eastern / Central / Mountain / Pacific / UTC). Your location for the weather is set on the WIFI UPDATE web page (found automatically, or entered by hand). Without WiFi the clock falls back to the RDS clock.
- **Dial style** (MENU > DIAL STYLE): RETRO (the analogue dial) or GRAPH, a spectrum-analyzer picture (graticule, bars, tuned-frequency marker, live signal level). On the **FRI 13** theme the analyzer is drawn as **dripping blood**. The analyzer shows the most recent SCOPE sweep of the band you are on (tap the S-meter to sweep) because the receiver chip cannot show a live spectrum.
- **Long-press to save.** Press and hold the frequency area (the big digits or the text lines) for about a second to store the current station in the next free memory slot. Press and hold a slot in MEM to store the current station into that slot.
- Menu now has 4 pages (PAGE key).

## Features added in 1.3
**Menu (2 pages, PAGE key switches):** page 1 = BRIGHTNESS, DIM SCREEN, SLEEP TIMER, THEME, BATTERY CAL; page 2 = FILTER BW, AGC / ATT, BFO LSB DIR, BFO USB DIR, TOUCH CAL. Footer keys: PAGE, SCOPE, WIFI UPDATE, BACK.

- **Screen dimming:** the backlight drops to about 10% after 15 s / 30 s / 1 / 2 / 5 min of no use (default 1 min, or OFF). The first touch, knob turn or press only wakes it (a wake touch is not treated as a tap). Not active in SCOPE or WIFI UPDATE.
- **Sleep timer (OFF / 15 / 30 / 60 / 90 min):** a one-minute warning, then the radio mutes, powers down the receiver chip, turns the display and backlight off and enters ESP32 deep sleep. **Press the knob to wake it** (it boots like a power-on). The timer always starts OFF after a power-up. This does not replace the POWER switch; battery use in sleep is low but not zero because the receiver board stays powered.
- **AGC / ATT:** AUTO (normal AGC) or a fixed attenuation step ATT 6 ... ATT 36 (steps are roughly dB; FM tops out at ATT 26). Useful when strong local stations overload the telescopic antenna. Re-applied automatically after band/mode changes.
- **Low battery warning:** at 15% the battery icon and voltage turn red and the icon flashes; a message shows at 15% and again at 5%. It never shuts the radio off by itself.
- **Themes (MENU > THEME, 5 to choose from):** AMBER (default), GREEN (phosphor), BRASS (cream and gold), **FRI 13** (black, bone white and blood red with a pale grey-green dial, a horror-movie VHS look; the splash screen shows a full moon with a 13 and "Friday the 13th edition"), and **SHIBA** (a bright theme in cream, shiba orange and cocoa brown with a white dial; the splash screen shows a paw print). The dial, keys, scope palette and every screen follow the theme. The FRI 13 and SHIBA themes are colour palettes and simple shapes only; no film artwork, logo or lettering is used.
- **First-run presets:** M01-M14 are filled in the first time it runs: WWV/WWVH 2.5, 5, 10, 15, 20 MHz; CHU 3.330, 7.850, 14.670 MHz; 3.885 and 7.290 MHz AM calling; CB 19 (27.185); 14.230 SSTV, 14.300 maritime net and 28.400 SSB calling (USB). Overwrite any of them with STORE.
- **Preset markers:** small dark triangles at the bottom of the dial show where your presets are (only presets inside the band you are viewing).
- **RDS extras (FM):** program type (US RBDS names, e.g. Rock, Country, News) at the right of the station name, and the station's broadcast clock as `RDS hh:mm`. Both appear only when the station sends them, and only if your SI4735 library version provides those functions (the firmware detects this automatically and simply leaves them out otherwise). The RDS clock is whatever the station broadcasts and may be UTC rather than local time.
- **Scope STORE PEAKS:** after at least one full sweep, STORE PEAKS saves the strongest peaks of the last sweep (above the noise floor, up to 12) into free preset slots, using the current mode.
- **Presets through the browser:** on the WIFI UPDATE page, download `presets.csv` (columns: `slot,freq_khz,mode`), edit it in a spreadsheet or text editor, and upload it back. Mode is FM, AM, LSB or USB. A blank frequency clears that slot; lines you leave out are left unchanged; invalid lines are ignored.

## Hardware this was matched to (from your board photos)
- Main board AST25+ZKBCM: ESP32-WROOM-32 (no PSRAM), CH340C USB-serial (auto-reset, no BOOT button needed), touch controller on the shared SPI bus.
- The PCB silkscreen confirms the pin map: D21 SDA, D22 SCL, D12 Si4732 reset, D35 battery, 17 = encoder A, 16 = encoder B, D33 = encoder button, D5 touch CS, display on D2/D4/D15/D18/D19/D23.
- RF board ATS30JSB: Si4732, audio amplifier, charger. No Si5351 or mixer, so no VHF/UHF.
- The back switch picks the antenna path: **FM/SW** = telescopic antenna, **SSB LW MW** = internal loop. If MW/LW is weak, flip it.
- The two boards are joined by a ribbon cable. If the radio chip drops out, set `I2C_FAST_MODE 0`.

**New to Mac or terminals? Follow `INSTALL_MAC.md` instead of the steps below.**

## 1. Back up the stock firmware first
```
esptool.py --port <PORT> read_flash 0 0x400000 ats25x1_full_backup.bin
```
Restore later with `esptool.py --port <PORT> write_flash 0 ats25x1_full_backup.bin`.
(The Harduino release images and flash addresses are also listed in the chat; flashing the stock
`firmware_ili9341.bin` at 0x10000 restores the stock app.)

## 2. Get the SSB patch (needed for LSB/USB)
SSB needs a patch for the Si4732 that ships with the SI4735 library examples. After the first build
downloads the libraries, find it and copy it next to `main.cpp`:
```
# macOS / Linux
find .pio/libdeps -name patch_init.h
# Windows PowerShell
Get-ChildItem -Recurse -Filter patch_init.h .pio\libdeps
```
Copy one `patch_init.h` into `src/`. It must define `ssb_patch_content[]`. Without it the firmware
still builds and runs; only SSB is disabled (the MODE key will say so).

## 3. Build and flash (PlatformIO)
```
pio run -t upload
```
Use the USB-C port ("charge / download"). If the upload does not start, hold the BOOT/download
button if your board has one, or check the port. The build keeps the stock partition layout
(2 x 1.9 MB app slots, NVS, SPIFFS), so it does not touch the stock settings files in SPIFFS.

Arduino IDE instead: use Arduino-ESP32 core **2.0.x** (not 3.x), TFT_eSPI 2.5.43, SI4735 library;
copy the `-D` flags from `platformio.ini` into TFT_eSPI's `User_Setup.h`; rename `main.cpp` to
`ats25x1.ino`; put `patch_init.h` next to it; choose "ESP32 Dev Module", 4 MB flash.

## 4. First boot
1. A splash plays, then **touch calibration** starts (first boot only). Tap the corner markers.
2. To recalibrate later: hold the encoder button at power-on, or MENU > TOUCH CAL > RUN.

## Controls
| Control | Action |
|---|---|
| Encoder turn | tune (or volume when VOL is highlighted) |
| Encoder short press | switch TUNE / VOL |
| Encoder long press | mute / unmute |
| Tap the signal meter | SCOPE: band sweep spectrum and waterfall (tap a peak to tune) |
| BAND | band list (2 pages) |
| MODE | cycle AM / LSB / USB (FM band is FM only) |
| STEP | cycle tuning step |
| MEM | 36 presets: RECALL mode by default, tap STORE then a slot to save |
| MENU | 2 pages: brightness, dimming, sleep timer, theme, battery cal, filter bandwidth, AGC/ATT, SSB fine-tune direction, touch calibration; footer: PAGE, SCOPE, WIFI UPDATE, BACK |
| `<<` `>>` | seek on FM and MW; fast tune (10 steps) elsewhere |
| Tap the dial | jump to that frequency |
| Tap VOL in the top bar | mute |

## Scope / waterfall
Tap the signal meter on the main screen (or MENU > SCOPE). The radio sweeps across the current band, draws a live spectrum trace on top and a scrolling waterfall below (newest row at the top, brighter = stronger). Tap any peak to tune it, or press BACK.

What to expect (honest limits): the Si4732 has no spectrum output, so the scope tunes one step at a time and reads the signal strength. A sweep takes a few seconds (FM about 3-4 s, MW about 4 s, wide bands like SW ALL about 10 s), the audio is muted while the scope is open, and a signal only shows if it is on air at the moment the sweep passes it. Wide bands use coarser steps (shown by fewer, wider columns). It is great for finding stations on FM, MW and the shortwave broadcast bands, and for a quick look at a ham band; it is not a real-time SDR display.

## Updating from a browser (no cable)
After the first USB install, later updates are done from any web browser (Chrome, Edge, Firefox, Safari, on a computer, phone or tablet). Nothing to install on the computer except what you already use to build.

**1. Get the update file.** `bash make_update.sh` (Mac/Linux) builds the firmware and puts `ats25x1_update_v<version>.bin` on your Desktop. (Or `pio run` and take `.pio/build/ats25x1/firmware.bin`. It is the app-only file; never upload the full-flash backup.)

**2. On the radio:** MENU > WIFI UPDATE. It shows how to connect, one of two ways:
- **Radio's own WiFi (default the first time):** join `ATS25X1-UPDATE` with the 8-digit password shown (new every time), then open `http://192.168.4.1`.
- **Your home WiFi (easier from then on):** on that page, fill in the **Home WiFi** box and Save. Next time you open WIFI UPDATE the radio joins your home WiFi by itself, so your computer stays on its normal network. Open `http://ats25x1.local` (or the IP shown on the radio). Your browser asks you to sign in: user **radio**, password = the 8-digit PIN on the radio screen (new every time). If the home WiFi is out of range the radio quietly falls back to its own WiFi. The RADIO WIFI key switches back on demand, e.g. to change or forget the saved network.

**3. In the browser:** the page shows the firmware version currently on the radio. Choose the `.bin`, press UPLOAD, wait for the bar. The radio restarts on the new firmware.

**The same page also has:**
- **Radio settings** (new in 1.7): volume, screen brightness, dimming, theme, dial style, AGC/attenuator, AM and SSB filter bandwidth, knob direction and pulses per click, backlight polarity, LSB/USB fine-tune direction, charge sense, battery voltage adjust, clock/weather sync, temperature units and time zone. Each change applies and saves the moment you pick it (theme and dial style show on the radio after you leave update mode). **RESTORE DEFAULT SETTINGS** puts everything back to the defaults and keeps your stations, home WiFi and touch calibration.
- **Presets:** download and upload `presets.csv`.
- **Clock & weather location**, and the **Home WiFi** box.

**Safety:** WiFi runs only while the update screen is open (leaving it restarts the radio). Update mode closes itself after 10 idle minutes. Home WiFi mode requires the on-screen PIN for every request, because other devices on a home network could otherwise reach the page (the page itself is plain HTTP, so use it on a network you trust). Files that are not ESP32 app images, or are far too small, are rejected. The image goes to the spare OTA slot and only becomes active after a complete successful upload, so a failed upload keeps the old firmware. A full-flash backup file is rejected by design. The saved home WiFi password is stored in the radio's settings memory in plain form; forget it from the page if you sell or give the radio away. USB flashing still works any time.

Optional: with Chrome or Edge you can also flash over USB straight from a web page (a "Web Serial" flasher such as Espressif's ESP Launchpad, DIY tab, `firmware.bin` at address `0x10000`). Firefox and Safari do not support Web Serial. I have not tested this route with your radio, so keep the full backup.

## Troubleshooting
| Symptom | Fix |
|---|---|
| Black screen but the radio plays | In `main.cpp` set `BL_ACTIVE_HIGH` to `0` (backlight polarity) |
| Colours negative | `INVERT_DISPLAY 1` |
| Red and blue swapped | Uncomment `-DTFT_RGB_ORDER=TFT_BGR` in `platformio.ini` |
| Screen upside down | `SCREEN_ROTATION 3`, then recalibrate touch |
| Touch is off or mirrored | Recalibrate (hold encoder at power-on) |
| Tuning goes backward / skips | `ENC_REVERSE 1`, or `ENC_STEPS_PER_DETENT 2` |
| No sound | Try `AUDIO_MUTE_MODE 1` or `2` (hardware mute pin GPIO27) |
| Weaker reception than stock | The stock firmware may drive the LNA (GPIO26) / antenna Hi-Z (GPIO25) pins; this firmware leaves them alone |
| Stuck on "Si4732 not found" | Check I2C wiring/pins; the stock `i2cDef` option hints that some boards need standard-speed I2C |
| SSB sub-kHz tuning moves the wrong way | MENU > BFO LSB DIR / BFO USB DIR > FLIPPED |
| Battery % differs from stock | % uses a typical LiPo curve (edit `batPercent`); correct the voltage in MENU > BATTERY CAL |
| Garbled screen at 40 MHz SPI | Lower `SPI_FREQUENCY` to `27000000` |
| Does not wake from sleep | Press and release the knob once (it is the wake button). If it never wakes, the knob switch may not be wired to an RTC pin on your board: switch the radio off and on, and tell me |
| Backlight glows during sleep | Tell me; the backlight pin hold may need changing for your board |
| Want the first-run presets back | Upload a `presets.csv` through the update page, or wipe the saved settings: `esptool.py erase_region 0x9000 0x5000` (this also resets calibration and all settings) |

## Restore the stock firmware
Flash your full backup, or the Harduino images:
```
esptool.py --chip esp32 --port <PORT> write_flash 0x1000 bootloader.bin 0x8000 partitions.bin 0xe000 boot.bin 0x10000 firmware_ili9341.bin
```
Do not use `--erase-all` (it would wipe the stock settings, license data and SPIFFS).

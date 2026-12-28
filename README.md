<img src="images/icon.png" width="128" alt="MIKA">

# MIKA v6.41 for the ATS25X1

Custom firmware for the **MIKA ATS25X1** receiver (ESP32 + Si4732, 320x240 touch screen, rotary knob): an analogue-dial look, a much more
stable RDS display, and updates over the air. Independent and unofficial.

> This is a personal project, written for one radio and tested by one person. Anyone is welcome to use it, at their own risk. Always make a backup of the
> stock firmware first (step 1 of [Install](#install)). You can always go back to it.

## Highlights

- **Updates itself:** MENU > SYSTEM > **FW UPDATE** gets the newest version from this page over your WiFi. No cable, no computer
- **FM with RDS** that holds still: station name, call letters, radio text and kind of program
- **AM, shortwave, long wave and SSB** (LSB and USB), with BFO fine tuning in 10 Hz steps
- **Every band remembers** its last frequency and mode, also after a restart
- **36 presets**, seek scan, and a preset scan that plays each one for 6 seconds
- **Shortwave guide** with the bands that are likely open right now
- **Three dials:** Classic, Graph (a scan of the band) and Trend (signal strength over time)
- **Thirteen themes:** Default, Spring, Summer, Autumn, Winter, Sunset, Neon, Holidays, Halloween, Shiba Inu, Fri 13, Night Red and
  Night Green
- **Clock and weather** over WiFi, screensaver with time, weather and battery, night dimming and a sleep timer
- **A page in the browser** for settings, presets, station names, and backup and restore

## New in v6.41

- The screensaver shows the battery percent

All versions are in [CHANGELOG.md](CHANGELOG.md).

## Which radios does this work with?

**Confirmed: the ATS25X1 only.** It was written for, and tested on, one ATS25X1 (ESP32-D0WDQ5, Si4732, 320x240 ILI9341 touch screen, rotary knob with push switch, 4 MB flash, 3.7 V Li-ion battery, USB-C charge/download port with a CH340 chip). Nothing else has been tried.

| Radio type | Will it work? | Why |
|---|---|---|
| **ATS25X1** | Yes (tested) | What the firmware is made for |
| Another board with the same parts and pins as the ATS25X1 (ESP32, ILI9341 320x240 touch screen, Si4732, same knob and pin layout) | Probably, untested | Compare the pin table below first; if every pin matches it should run unchanged |
| Similar ESP32 + ILI9341 + Si4732 boards with other pins | Possible after edits, untested | Change the pin numbers in `src/main.cpp` and the screen pins in `platformio.ini`, then build with PlatformIO |
| **ATS Mini** (ESP32-S3, small ST7789 screen, no touch) | No | Different processor, screen and controls |
| **ATS-20, ATS-50 and other Arduino or STM32 based ATS radios** | No | Different processors, the code will not build for them |
| Radios without an SI4732 or SI4735 chip | No | The code talks directly to that chip |

### What this firmware expects from the hardware
| Part | ATS25X1 value (edit near the top of `src/main.cpp`) |
|---|---|
| Radio chip I2C | SDA 21, SCL 22, reset 12 |
| Knob | A 17, B 16, push switch 33 |
| Battery sense | GPIO 35 (divider 2.0, fine adjust on the web page) |
| Backlight | GPIO 14, active LOW (changeable on the web page) |
| Screen | ILI9341 320x240, SPI MISO 19, MOSI 23, SCLK 18, CS 15, DC 2, RST 4 (set in `platformio.ini`) |
| Touch | XPT2046, CS 5 |
| Flash | 4 MB with the layout in `partitions_ats25x1.csv` |

### Things that differ between boards
- **Charging indicator:** the ATS25X1 has no usable charge signal, so the bolt is detected from a jump in battery voltage. A board with a real charge pin may need a different setting (web page > Charge sense).
- **Backlight polarity, knob direction and knob steps:** all changeable on the web page (Radio settings) if the knob feels backwards; if the screen stays dark, see the troubleshooting table.
- **Screen colours or orientation:** `SCREEN_ROTATION`, `INVERT_DISPLAY` and the RGB order flag in `platformio.ini`.
- **SSB:** needs the Si4732/Si4735 patch, which the build includes automatically.
- **Flash size and partitions:** a board with different flash or an app size that does not fit would need its own partition file.

If you try another board, back up its stock firmware first. A wrong pin usually gives a black screen or "radio chip not found", not damage, and flashing your backup puts it back. Reports of other boards that work are welcome as issues.

## Install

The first time, over the stock firmware, with a USB cable.

The stock firmware cannot load this firmware over WiFi, so the first install uses the USB-C cable. After that you never need the cable again (see [Updating](#updating)).

**You need:** the radio, a USB-C **data** cable (some cables only charge), a computer (Mac, Windows or Linux), and Python 3.

### Step 1: Back up the stock firmware (do not skip)
1. Turn the radio's POWER switch **ON** and plug the USB-C cable into the port marked **charge / download**.
2. Install the flashing tool once: `pip install esptool`
3. Find the port: on a Mac `ls /dev/cu.*` (look for `usbserial` or `wchusbserial`), on Windows open Device Manager > Ports (COM3, COM4 ...), on Linux usually `/dev/ttyUSB0`. If nothing shows up, try another cable or port, or install the free WCH **CH340** driver.
4. Copy the whole 4 MB of flash to a file (replace `YOUR-PORT`):
```
esptool.py --chip esp32 --port YOUR-PORT --baud 460800 read_flash 0 0x400000 ats25x1_backup.bin
```
The file must be exactly **4194304** bytes. Keep a copy somewhere safe.

### Step 2: Flash the new firmware
Download **`ats25x1_full_install_vX.Y.bin`** from the [Releases page](https://github.com/DarthShibas/MIKA-ATS25X1/releases) (latest version), then run:
```
esptool.py --chip esp32 --port YOUR-PORT --baud 460800 write_flash 0x0 ats25x1_full_install_vX.Y.bin
```
Do not unplug the cable until it says "Hash of data verified" and the radio restarts by itself.

*Newer versions of esptool also accept the dashed form* (`esptool --chip esp32 --port YOUR-PORT write-flash 0x0 file.bin`, `read-flash` for the backup). *If the radio does not start after flashing, restore your backup (see below) and use the PlatformIO method instead; the full install image is built automatically and has had less testing than the update file.*

*No command line?* Chrome or Edge can flash it too: open <https://espressif.github.io/esptool-js/>, click **Connect**, choose the radio's port, set the flash address to `0x0`, pick the `ats25x1_full_install` file and click **Program**.

*Prefer to build it yourself?* See [Build](#build).

### Step 3: First start
The radio shows a splash screen with the software version, then asks you to tap the corner markers (touch calibration). After that you get the dial. Turn the knob to tune, press the knob to switch between tuning and volume (it returns to tuning after 5 seconds), tap the keys on the screen.

**Antenna switch on the back:** one side is FM/SW (telescopic antenna), the other is SSB LW MW (built-in loop for long and medium wave).

### Going back to the stock firmware
```
esptool.py --chip esp32 --port YOUR-PORT --baud 460800 write_flash 0x0 ats25x1_backup.bin
```

## Updating

No cable needed.

**On the radio itself:** MENU > **SYSTEM** key > **FW UPDATE**. The radio joins your saved home WiFi, tells you if a newer version exists, and installs it when you tap INSTALL. (Save your WiFi first under MENU > WIFI > WIFI CHANGE.)

**From a browser:** use the steps below.

Every new version appears on the [Releases page](https://github.com/DarthShibas/MIKA-ATS25X1/releases) as **`ats25x1_update_vX.Y.bin`**. (GitHub builds it automatically each time the code changes.)

1. On the radio: **MENU > WIFI** key (bottom of the menu) > **BROWSER UPDATE**.
2. The screen shows the address to open.
   - **Radio's own WiFi (first time):** join the WiFi network **MIKA-ATS25X1-UPDATE** on your computer or phone with the password shown on the radio, then open **http://192.168.4.1**.
   - **Your home WiFi (after you have saved it, see below):** the radio joins your WiFi by itself. Open **http://mika-ats25x1.local**, or the address shown on the radio's screen.
3. The browser asks you to sign in. User name: **radio**. Password: your **web password** (see below), or the 8-digit PIN shown on the radio until you set one.
4. Choose the `.bin` file and click **UPLOAD**. Wait for the bar to fill (about 30 seconds) and do not switch the radio off. The radio says it is done and restarts.
5. On the radio, the bottom buttons are **CANCEL** (leave the update screen and go back to the main screen, no restart) and **DONE RESTART**.

The new firmware is written to a spare area and only used if the whole upload worked, so a failed upload leaves the old version running.

### One-time WiFi setup
In **MENU > WIFI** there is a small WiFi menu:
- **WIFI CHANGE**: pick your home network and enter the password (on-screen keyboard). The **FORGET** key on the first keyboard screen removes the saved network.
- **WEB PASSWORD**: choose your own password for the web page.
- **FW UPDATE** (on the SYSTEM screen, not in the WIFI menu): the radio checks GitHub over your home WiFi and installs a newer version by itself.
- **BROWSER UPDATE**: opens the update page for uploading a file from a browser.

Your home WiFi is used for the clock, weather and the update page. The password is stored on the radio, so only save a network you are happy to have stored there.

## Buttons and settings

| Control | Does |
|---|---|
| Turn the knob | Tune, or volume when VOL is chosen |
| Press the knob | Tuning, volume, and in LSB and USB the fine tuning (BFO). It returns to tuning after 5 seconds |
| Hold the knob | Mute |
| Touch the big frequency | Type a frequency |
| Hold the big frequency | Save the station as a preset |
| Hold a preset | Save the station there |
| Touch the dial | Go to that frequency |
| BAND, MODE, STEP, MEM, MENU | The keys on the screen |
| `<<` and `>>` | Next station on FM and MW, fast tuning elsewhere |

### Handy screens

- **MENU:** touch the **MENU** key. Pages: DISPLAY, RADIO, SETTINGS (plus the WIFI menu). Technical settings (knob direction, backlight polarity, SSB tuning direction, RDS accuracy, seek level, FM sound, time zone and more) are no longer in the menu; the clock, weather, battery and charge detection run by themselves. The rarely needed ones can still be changed on the update web page (see [The web page](#the-web-page)). Leaving the menu always returns to page 1 next time.
- **SYSTEM key (bottom of menu page 1):** system information (version, memory, battery, time left, WiFi) and the **FW UPDATE** key.
- **Type a frequency:** touch the big frequency on the main screen. Type it with a dot for MHz (`99.5`, `9.65`). Without a dot, FM takes tenths of a MHz (`995`) and AM/SW takes kHz (`9650`). GO tunes, CANCEL leaves.
- **PRESET SCAN (MENU > RADIO):** plays each saved preset for 6 seconds in turn. Touch the screen or turn the knob to stop on the one you like.
- **NIGHT DIM (MENU > SETTINGS):** keeps the screen dim between 22:00 and 06:00 (needs the clock to be set).
- **Touch calibration:** hold the knob pressed while switching the radio on.
- **Scan the band again:** in GRAPH dial style, long-press the graph. It sweeps the band silently and returns to your station.
- **BFO fine tune (LSB/USB):** press the knob until the top bar shows B+0, then turn the knob (10 Hz steps). Tap the readout to reset it.
- **Charging:** the green bolt next to the battery means USB power is detected (it watches the battery voltage, because this board has no charge signal pin).

### The web page

Open the same page as for updating (**MENU > WIFI > BROWSER UPDATE**, then the address above). Besides the firmware upload it has:

- **Radio settings:** every setting from the radio's menu (volume, brightness, theme, dial style, knob direction, RDS accuracy, clock and weather options and more). A change is saved right away. **RESTORE DEFAULT SETTINGS** resets them (stations and WiFi are kept).
- **Presets:** download `presets.csv`, edit it in a spreadsheet (slot 1 to 36, frequency in kHz, mode FM/AM/LSB/USB), upload it back.
- **Station names:** a box with one station per line: `99.5,WXYZ,Springfield` (frequency, name, city). Leave the name empty to only add a city: `99.5,,Springfield`. The radio uses these for the label and the scrolling info line and also learns names by itself.
- **Backup / restore:** download one backup file with your settings, presets and station names, and restore it later (or on a second radio).
- **Home WiFi:** save your WiFi name and password.

Leave the page with **CANCEL** on the radio (everything returns to normal), or **DONE RESTART** to apply theme and dial changes.

## What it can't do

- It only receives, and only what the Si4732 can: no VHF or UHF two-way radio, no DMR
- The board has no charge signal. The charging bolt is worked out from the battery's voltage
- Weather needs your home WiFi
- A short click can be heard when the radio chip has to restart: at power-on, and when changing between FM, AM and SSB. Changing bands inside one group (for example within shortwave, or LSB to USB) is quiet. Muting cannot hide it, so it would need a small hardware change

## Troubleshooting

| Problem | Try |
|---|---|
| Computer does not see the radio | Use a data cable, another USB port, power switch ON, install the CH340 driver |
| `Failed to connect to ESP32` | Unplug and replug, retry; run the command again |
| Flash finished but screen stays black | Open an issue with your board photos; the backlight polarity can be changed in the source (`BL_ACTIVE_HIGH_DEFAULT` near the top of `src/main.cpp`) |
| No sound | Check the volume and that the radio is not muted (long-press the knob) |
| Web page will not open | Make sure the computer is on the same WiFi, or on MIKA-ATS25X1-UPDATE; try `http://192.168.4.1` |
| Want the stock firmware back | Flash `ats25x1_backup.bin` as shown above |

## Build

Install [PlatformIO](https://platformio.org), clone this repository, and run `pio run -t upload --upload-port YOUR-PORT`. SSB (LSB/USB) is included automatically. The Mac guide in `INSTALL_MAC.md` explains every step.

`make_update.sh` builds an update file on a Mac. GitHub builds and releases every new version by itself. `tools/check_page.py` checks that
this page belongs to the current version.

## The other radios

| Radio | Firmware |
|---|---|
| The Mac program for all of them | [KITSUNE-Amateur-Radio-CPS](https://github.com/DarthShibas/KITSUNE-Amateur-Radio-CPS) |
| Radtel RT-752 | [MIKA-RT-752](https://github.com/DarthShibas/MIKA-RT-752) |
| Radtel RT-890 | [MIKA-RT-890](https://github.com/DarthShibas/MIKA-RT-890) |
| Radtel RT-4D | [KITSUNE-RT-4D](https://github.com/DarthShibas/KITSUNE-RT-4D) |
| KSUN UV60D (Quansheng UV-K5) | [KITSUNE-UV-60D](https://github.com/DarthShibas/KITSUNE-UV-60D) |
| MIKA ATS25X1, a receiver | [MIKA-ATS25X1](https://github.com/DarthShibas/MIKA-ATS25X1) |

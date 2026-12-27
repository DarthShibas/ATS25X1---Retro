# MIKA ATS25X1 firmware

Custom firmware for the **MIKA ATS25X1** receiver (ESP32 + Si4732, 320x240 touch screen, rotary knob). It gives the radio a analogue-dial look, a much more stable FM RDS display, and over-the-air updates: once it is installed you never need a cable or a computer again. On the radio choose **MENU > SYSTEM > FW UPDATE** and it downloads and installs the newest version from this page by itself. (A browser update page is still there as a backup, and it also sets up the radio.)

**Features:** FM with RDS (station name, call letters, radio text, genre), AM, shortwave and SSB (LSB/USB), 36 presets, seek scan, shortwave station guide with best-bands-now hint, over-the-air update from GitHub (FW UPDATE), sleep timer, clock and weather over WiFi, several themes, battery readout, and a browser page for settings and manual updates.

> This is a hobby project written for one radio and tested by one person. Always make a backup of the stock firmware first (step 1 below). You can always go back to it.

Release notes are in [CHANGELOG.md](CHANGELOG.md). A very detailed Mac walk-through for building from source is in [INSTALL_MAC.md](INSTALL_MAC.md).

---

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
| Battery sense | GPIO 35 (divider 2.0, adjustable in MENU) |
| Backlight | GPIO 14, active LOW (changeable in MENU) |
| Audio mute | GPIO 27 (off by default) |
| Screen | ILI9341 320x240, SPI MISO 19, MOSI 23, SCLK 18, CS 15, DC 2, RST 4 (set in `platformio.ini`) |
| Touch | XPT2046, CS 5 |
| Flash | 4 MB with the layout in `partitions_ats25x1.csv` |

### Things that differ between boards
- **Charging indicator:** the ATS25X1 has no usable charge signal, so the bolt is detected from a jump in battery voltage. A board with a real charge pin may need a different setting (MENU > ADVANCED > CHARGE SENSE).
- **Backlight polarity, knob direction and knob steps:** all changeable in the menu if the screen stays dark or the knob feels backwards.
- **Screen colours or orientation:** `SCREEN_ROTATION`, `INVERT_DISPLAY` and the RGB order flag in `platformio.ini`.
- **SSB:** needs the Si4732/Si4735 patch, which the build includes automatically.
- **Flash size and partitions:** a board with different flash or an app size that does not fit would need its own partition file.

If you try another board, back up its stock firmware first. A wrong pin usually gives a black screen or "radio chip not found", not damage, and flashing your backup puts it back. Reports of other boards that work are welcome as issues.

---

## 1. Install over the stock firmware (first time, USB cable)

The stock firmware cannot load this firmware over WiFi, so the first install uses the USB-C cable. After that you never need the cable again (see section 2).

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

*Prefer to build it yourself?* Install [PlatformIO](https://platformio.org), clone this repository, and run `pio run -t upload --upload-port YOUR-PORT`. SSB (LSB/USB) is included automatically. The Mac guide in `INSTALL_MAC.md` explains every step.

### Step 3: First start
The radio shows a splash screen with the software version, then asks you to tap the corner markers (touch calibration). After that you get the dial. Turn the knob to tune, press the knob to switch between tuning and volume (it returns to tuning after 5 seconds), tap the keys on the screen.

**Antenna switch on the back:** one side is FM/SW (telescopic antenna), the other is SSB LW MW (built-in loop for long and medium wave).

### Going back to the stock firmware
```
esptool.py --chip esp32 --port YOUR-PORT --baud 460800 write_flash 0x0 ats25x1_backup.bin
```

---

## 2. Updating later (no cable)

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

---

## 3. What you can do on the web page

Open the same page as for updating (**MENU > WIFI > BROWSER UPDATE**, then the address above). Besides the firmware upload it has:

- **Radio settings:** every setting from the radio's menu (volume, brightness, theme, dial style, knob direction, RDS accuracy, clock and weather options and more). A change is saved right away. **RESTORE DEFAULT SETTINGS** resets them (stations and WiFi are kept).
- **Presets:** download `presets.csv`, edit it in a spreadsheet (slot 1 to 36, frequency in kHz, mode FM/AM/LSB/USB), upload it back.
- **Station names:** a box with one station per line: `99.5,WXYZ,Springfield` (frequency, name, city). Leave the name empty to only add a city: `99.5,,Springfield`. The radio uses these for the label and the scrolling info line and also learns names by itself.
- **Backup / restore:** download one backup file with your settings, presets and station names, and restore it later (or on a second radio).
- **Home WiFi:** save your WiFi name and password.

Leave the page with **CANCEL** on the radio (everything returns to normal), or **DONE RESTART** to apply theme and dial changes.

---

## 4. Handy screens

- **MENU:** touch the **MENU** key. Pages: DISPLAY, RADIO, SETTINGS (plus the WIFI menu). Technical settings (knob direction, backlight polarity, SSB tuning direction, hardware mute pin, RDS accuracy, seek level, FM sound, time zone and more) are no longer in the menu; the clock, weather, battery and charge detection run by themselves. The rarely needed ones can still be changed on the update web page (see below). Leaving the menu always returns to page 1 next time.
- **SYSTEM key (bottom of menu page 1):** system information (version, memory, battery, time left, WiFi) and the **FW UPDATE** key.
- **Type a frequency:** touch the big frequency on the main screen. Type it with a dot for MHz (`99.5`, `9.65`). Without a dot, FM takes tenths of a MHz (`995`) and AM/SW takes kHz (`9650`). GO tunes, CANCEL leaves.
- **PRESET SCAN (MENU > RADIO):** plays each saved preset for 6 seconds in turn. Touch the screen or turn the knob to stop on the one you like.
- **NIGHT DIM (MENU > SETTINGS):** keeps the screen dim between 22:00 and 06:00 (needs the clock to be set).
- **Touch calibration:** hold the knob pressed while switching the radio on.
- **Scan the band again:** in GRAPH dial style, long-press the graph. It sweeps the band silently and returns to your station.
- **BFO fine tune (LSB/USB):** press the knob until the top bar shows B+0, then turn the knob (10 Hz steps). Tap the readout to reset it.
- **Charging:** the green bolt next to the battery means USB power is detected (it watches the battery voltage, because this board has no charge signal pin).

## Troubleshooting

| Problem | Try |
|---|---|
| Computer does not see the radio | Use a data cable, another USB port, power switch ON, install the CH340 driver |
| `Failed to connect to ESP32` | Unplug and replug, retry; run the command again |
| Flash finished but screen stays black | Open an issue with your board photos; the backlight polarity can be changed in the menu or source |
| No sound | Check the volume and that the radio is not muted (long-press the knob) |
| Web page will not open | Make sure the computer is on the same WiFi, or on MIKA-ATS25X1-UPDATE; try `http://192.168.4.1` |
| Want the stock firmware back | Flash `ats25x1_backup.bin` as shown above |

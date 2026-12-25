# ATS25X1 Retro firmware

Custom firmware for the **ATS25X1** receiver (ESP32 + Si4732, 320x240 touch screen, rotary knob). It gives the radio a retro analogue-dial look, a much more stable FM RDS display, and a built-in web page for updating and setting up the radio from any browser.

**Features:** FM with RDS (station name, call letters, radio text, genre), AM, shortwave and SSB (LSB/USB), 36 presets, station log, alarm, sleep timer, clock and weather over WiFi, several themes, battery readout, and over-the-air updates from your browser.

> This is a hobby project written for one radio and tested by one person. Always make a backup of the stock firmware first (step 1 below). You can always go back to it.

Version history, hardware notes and troubleshooting are in [CHANGELOG.md](CHANGELOG.md). A very detailed Mac walk-through for building from source is in [INSTALL_MAC.md](INSTALL_MAC.md).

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
Download **`ats25x1_full_install_vX.Y.bin`** from the [Releases page](https://github.com/DarthShibas/ATS25X1---Retro/releases) (latest version), then run:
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

## 2. Updating later with the browser (no cable)

Every new version appears on the [Releases page](https://github.com/DarthShibas/ATS25X1---Retro/releases) as **`ats25x1_update_vX.Y.bin`**. (GitHub builds it automatically each time the code changes.)

1. On the radio: **MENU > WIFI** key (bottom of the menu) > **FIRMWARE UPDATE**.
2. The screen shows the address to open.
   - **Radio's own WiFi (first time):** join the WiFi network **ATS25X1-UPDATE** on your computer or phone with the password shown on the radio, then open **http://192.168.4.1**.
   - **Your home WiFi (after you have saved it, see below):** the radio joins your WiFi by itself. Open **http://ats25x1.local**, or the address shown on the radio's screen.
3. The browser asks you to sign in. User name: **radio**. Password: your **web password** (see below), or the 8-digit PIN shown on the radio until you set one.
4. Choose the `.bin` file and click **UPLOAD**. Wait for the bar to fill (about 30 seconds) and do not switch the radio off. The radio says it is done and restarts.
5. On the radio, the bottom buttons are **CANCEL** (leave the update screen and go back to the main screen, no restart) and **DONE RESTART**.

The new firmware is written to a spare area and only used if the whole upload worked, so a failed upload leaves the old version running.

### One-time WiFi setup
In **MENU > WIFI** there is a small WiFi menu:
- **WIFI SETUP**: pick your home network and enter the password (on-screen keyboard), or enter it on the update web page.
- **WEB PASSWORD**: choose your own password for the web page.
- **WIFI FORGET**: forget the saved network.
- **WIFI PAUSE**: turn WiFi off while on AM/SW/SSB, or allow it only while charging, to cut noise and save battery.
- **FIRMWARE UPDATE**: opens the update page.

Your home WiFi is used for the clock, weather and the update page. The password is stored on the radio, so only save a network you are happy to have stored there.

---

## 3. What you can do on the web page

Open the same page as for updating (**MENU > WIFI > FIRMWARE UPDATE**, then the address above). Besides the firmware upload it has:

- **Radio settings:** every setting from the radio's menu (volume, brightness, theme, dial style, knob direction, RDS accuracy, alarm, clock and weather options and more). A change is saved right away. **RESTORE DEFAULT SETTINGS** resets them (stations and WiFi are kept).
- **Presets:** download `presets.csv`, edit it in a spreadsheet (slot 1 to 36, frequency in kHz, mode FM/AM/LSB/USB), upload it back.
- **Station names:** a box with one station per line: `99.5,WXYZ,Springfield` (frequency, name, city). Leave the name empty to only add a city: `99.5,,Springfield`. The radio uses these for the label and the scrolling info line and also learns names by itself.
- **Backup / restore:** download one backup file with your settings, presets and station names, and restore it later (or on a second radio).
- **Home WiFi:** save your WiFi name and password.

Leave the page with **CANCEL** on the radio (everything returns to normal), or **DONE RESTART** to apply theme and dial changes.

---

## 4. Handy screens

- **MENU:** touch the **MENU** key. Pages: DISPLAY, RADIO, CLOCK, ALARM, TOOLS, SYSTEM, ADVANCED. Leaving the menu always returns to page 1 next time.
- **SYSTEM key (bottom of menu page 1):** system information (version, memory, battery, time left, WiFi) and the **RDS TEST** screen, which shows the raw RDS data the chip receives. If RDS looks wrong, film that screen and attach it to an issue.
- **Charging:** the green bolt next to the battery means USB power is detected (it watches the battery voltage, because this board has no charge signal pin).

## Troubleshooting

| Problem | Try |
|---|---|
| Computer does not see the radio | Use a data cable, another USB port, power switch ON, install the CH340 driver |
| `Failed to connect to ESP32` | Unplug and replug, retry; run the command again |
| Flash finished but screen stays black | Open an issue with your board photos; the backlight polarity can be changed in the menu or source |
| No sound | MENU settings and the `AUDIO_MUTE_MODE` option in `src/main.cpp` |
| Web page will not open | Make sure the computer is on the same WiFi, or on ATS25X1-UPDATE; try `http://192.168.4.1` |
| Want the stock firmware back | Flash `ats25x1_backup.bin` as shown above |

# Installing the MIKA ATS25X1 firmware on a Mac
### (explained very simply, one tiny step at a time)

Think of it like this:
- Your **Mac** is a kitchen.
- The **firmware** is a recipe, and the radio is the cook.
- We need **tools** (to turn the recipe into something the radio understands), a **backup** of the old recipe (in case you ever want it back), and a **cable** to hand the new recipe to the radio.

It takes about 30 minutes, mostly waiting. You can't break the radio by typing these commands, and we make a backup first so you can always go back.

**You need:** your Mac, the radio, a USB-C **data** cable (some cables only charge and won't work), and internet.

---

## Part 1: Open Terminal (the place where you type)
1. Press **Command (⌘) + Space** at the same time. A search box pops up.
2. Type **Terminal** and press **Return**.
3. A window with text opens. This is where you will paste the commands below.

> **How to paste:** copy a command from this page, click in the Terminal window, press **⌘ + V**, then press **Return**. Do one command at a time and wait until the text stops moving and you see a new line waiting for you.
> If a box pops up asking to **install developer tools**, click **Install** and wait. Then paste the command again.

---

## Part 2: Install the tool (PlatformIO)
4. First, download the installer (paste, Return):
```
curl -fsSL -o get-platformio.py https://raw.githubusercontent.com/platformio/platformio-core-installer/master/get-platformio.py
```
   Then run it (paste, Return):
```
python3 get-platformio.py
```
   Wait a few minutes. At the end it says something like "PlatformIO Core has been successfully installed". (Don't use `sudo`, it's not needed.)

5. Tell your Mac where the tool lives (paste, Return):
```
echo 'export PATH="$PATH:$HOME/.platformio/penv/bin"' >> ~/.zshrc
```
6. Then (paste, Return):
```
source ~/.zshrc
```
7. Check it worked (paste, Return):
```
pio --version
```
   You should see something like `PlatformIO Core, version 6.x.x`. 

---

## Part 3: Get the firmware folder
8. Get the firmware folder from GitHub (paste, Return). If the Mac offers to install the developer tools, say yes and run the line again afterwards:
```
cd ~/Downloads && git clone https://github.com/DarthShibas/MIKA-ATS25X1
```
   (No `git`? On the GitHub page of the project click the green **Code** button, then **Download ZIP**, and double-click the zip in Finder.)
9. A folder called **MIKA-ATS25X1** is now in your **Downloads** folder.
10. Tell Terminal to go into that folder (paste, Return):
```
cd ~/Downloads/MIKA-ATS25X1
```

---

## Part 4: Build it (the Mac cooks the recipe)
11. Paste and press Return:
```
pio run
```
    The first time it downloads a lot of parts. This can take 5 to 10 minutes. At the end you should see a green **SUCCESS**.

12. (SSB LSB/USB is already included, nothing extra to do.)

---

## Part 5: Plug in the radio
15. Slide the radio's **POWER** switch to **ON**.
16. Plug the USB-C cable from the radio's **"USB charge / download"** port into your Mac. (A **MacBook Neo** has two USB-C ports on the left side. **Either one works.** If the radio isn't found, try the other one.) If your Mac asks **"Allow accessory to connect?"**, click **Allow**.
17. Find the radio's name on the Mac (paste, Return):
```
ls /dev/cu.*
```
    Look for a name with **usbserial** or **wchusbserial** in it, for example `/dev/cu.usbserial-1110`. **Write it down. Below I call it `YOUR-PORT`.**
    - Don't see one? Try a different cable (many cables are charge-only), a different USB port, or install the free "CH34x" driver from the maker's website (WCH), then unplug and replug.

---

## Part 6: Save the old recipe (BACKUP. Please don't skip this!)
18. Paste this, but **change `YOUR-PORT`** to the name you wrote down (paste, Return):
```
~/.platformio/penv/bin/python ~/.platformio/packages/tool-esptoolpy/esptool.py --chip esp32 --port YOUR-PORT --baud 460800 read_flash 0 0x400000 ~/Desktop/ats25x1_backup.bin
```
    It copies the radio's whole memory to a file on your Desktop. It takes about 2 minutes.
19. Check the backup is the right size (paste, Return):
```
ls -l ~/Desktop/ats25x1_backup.bin
```
    The number in the middle must be **4194304**. **Keep this file safe** (put a copy in iCloud or on a USB stick).

---

## Part 7: Put the new recipe in the radio
20. Paste this, again changing `YOUR-PORT` (paste, Return):
```
pio run -t upload --upload-port YOUR-PORT
```
21. Wait. You'll see percentages go up. **Do not unplug the cable** while this runs. When it says **SUCCESS**, the radio restarts by itself.

---

## Part 8: First time using it
22. The radio shows a splash screen with a row of amber blocks, then asks you to **tap the corner markers** (touch calibration). Tap each marker with your fingertip.
23. You'll see the dial. Turn the knob to tune. Tap the keys at the bottom.

To redo the touch calibration later: hold the knob pressed while you turn the radio on, (the old TOUCH CAL menu entry is gone).

**Antenna switch on the back:** one side is **FM/SW** (use the telescopic antenna), the other side says **SSB LW MW** (uses the little built-in antenna for long wave and medium wave). If MW or LW sounds weak, flip this switch.

---

## Part 9: Next time, update with NO cable (Chrome, Edge, Firefox or Safari)
Once the new firmware is on your radio, you never need the cable again. The radio opens a little web page, you pick the new firmware file on it, and the radio updates itself. (The first install above still needs the cable, because the old firmware can't do this.)

### 9a. Make the update file (one command)
1. Open **Terminal**.
2. Go to the folder and run the helper (paste, Return, one at a time):
```
cd ~/Downloads/MIKA-ATS25X1
```
```
bash make_update.sh
```
   It builds the firmware and puts a file like **ats25x1_update_vX.Y.bin** on your **Desktop**. That's the file you give the radio. (Not the `ats25x1_backup.bin` one! The radio will politely refuse that one.)

### 9b. Send it to the radio, the first time (radio's own WiFi)
1. On the radio tap **MENU**, then the **WIFI** key, then **BROWSER UPDATE**. The screen shows a WiFi name, a password and a web address.
2. On your Mac click the **WiFi icon** at the top of the screen, pick **MIKA-ATS25X1-UPDATE** and type the password from the radio. (If the Mac says "no internet", that's fine. Stay connected.)
3. Open **Chrome, Edge, Firefox or Safari**. Type **http://192.168.4.1** in the address bar and press Return.
4. Click **Choose File**, pick **ats25x1_update_vX.Y.bin** from the Desktop, then click **UPLOAD**.
5. Wait for the bar to fill (about 30 seconds). **Don't turn off the radio.** It says "DONE - RESTARTING" and starts with the new firmware.
6. On your Mac, click the WiFi icon and **go back to your normal WiFi**.

### 9c. Make it even easier (do this once): use your home WiFi
On that same web page, scroll down to the **Home WiFi** box, type your home WiFi name and password, and click **Save**. Then on the radio tap **DONE RESTART**.

From then on, when you open **BROWSER UPDATE** from the WIFI menu:
- The radio joins your home WiFi by itself (your Mac never has to leave its normal WiFi).
- On your Mac open **http://mika-ats25x1.local** in your browser. (If that doesn't open, use the address the radio shows under "or http://...".)
- The browser asks you to sign in. Type **radio** as the user name and the **8-digit PIN shown on the radio** as the password. (The PIN is new every time.)
- Then pick the file and click UPLOAD, same as before.

If your home WiFi is switched off or too far away, the radio just uses its own WiFi like in 9b. To change or forget the saved home WiFi use **WIFI CHANGE** in the WIFI menu (the FORGET key is on its first screen).

**Good to know:** the update page closes itself after 10 minutes if you do nothing. If you change your mind, tap **CANCEL** on the radio and everything goes back to normal.

**Safe by design:** the radio writes the new firmware into a spare spot, and only switches to it if the whole upload worked. If something goes wrong halfway, it keeps running the old firmware. (If a bad but "successful" firmware ever makes the radio misbehave, the USB steps in Parts 6 and 7 always put it right.)

---

## Part 9d: Installing a newer version when you already have an older one
The easy way needs no Mac at all: on the radio go **MENU > SYSTEM > FW UPDATE**. The radio checks GitHub over your home WiFi, downloads the newest version, installs it and restarts. (Set your home WiFi first under MENU > WIFI > WIFI CHANGE.)

If you prefer the Mac: in Terminal run these one at a time. This keeps the hidden `.pio` folder, so the build is quick.
```
cd ~/Downloads/MIKA-ATS25X1
```
```
git pull
```
```
bash make_update.sh
```
A file like **ats25x1_update_vX.Y.bin** appears on your Desktop. Send it to the radio with the browser (**MENU > WIFI > BROWSER UPDATE**, Part 9b/9c) or with the USB cable (`pio run -t upload --upload-port YOUR-PORT`, Part 7).

Your saved stations, settings and touch calibration stay on the radio. New settings start with sensible defaults.

---

## Part 9e: Change the radio's settings from your browser
On the same update web page (Part 9b/9c), scroll to the **Radio settings** box. It has a drop-down or a number for each setting in the radio's own menu, and a few more: volume, brightness, theme, knob direction, backlight and so on. **Pick a value and it is saved right away**, no Save button. If you make a mess, press **RESTORE DEFAULT SETTINGS**. (Your saved stations, WiFi and touch calibration are not touched.) Theme and dial style show up on the radio when you tap **DONE RESTART** to leave update mode.

---

## Part 10: Your saved stations in a spreadsheet (optional, but fun)
The radio can keep 36 saved stations ("presets"). You can copy them to your Mac, change them, and send them back.
1. On the radio: **MENU > WIFI > BROWSER UPDATE**. Open the update page in your browser (Part 9).
2. On the page, click **Download presets.csv**. A file lands in your **Downloads** folder.
3. Open it with **Numbers** or **TextEdit**. Each line is a station: a slot number (1 to 36), a frequency in **kHz** (so 98.1 MHz is `98100`), and a mode (`FM`, `AM`, `LSB` or `USB`). Leave the frequency empty to erase a slot.
4. Save it as **CSV** (in Numbers: File > Export To > CSV).
5. On the page, click **Choose File** under "Presets", pick your file, click **UPLOAD PRESETS**. It says how many lines it used.
6. On the radio, tap **DONE RESTART**, and your new stations are in **MEM**. Switch your Mac back to your normal WiFi.

## Fun: change the look
In **MENU** (page 1), the **THEME** row has thirteen looks: **DEFAULT**, SPRING, SUMMER, AUTUMN, WINTER, SUNSET, NEON, HALLOWEEN, HOLIDAYS, **SHIBA INU**, **FRI 13**, NIGHT RED and NIGHT GREEN. Tap **+** or **-** to switch. The whole radio changes colour right away.

## Sleep timer, simply
In **MENU** you can set a **sleep timer** (15, 30, 60 or 90 minutes). When time is up the radio goes to sleep all by itself, like a bedtime radio. **Press the knob to wake it up.** (To really turn it off, still slide the POWER switch.)

---

## If something goes wrong

| What you see | What to do |
|---|---|
| `command not found: pio` | Close Terminal, open it again, and run `source ~/.zshrc` |
| No `usbserial` in `ls /dev/cu.*` | Different cable (a data cable), another USB port, radio power switch ON, or install the WCH CH34x driver |
| `Failed to connect to ESP32` | Unplug and replug, make sure the power switch is ON, try again. If it still fails, send me the full message |
| Screen stays black but you hear the radio | Open `src/main.cpp`, change `BL_ACTIVE_HIGH 1` to `0`, run Part 4 step 14 and Part 7 again |
| Colors look wrong, upside down, or the touch is off | See the README table (one-line fixes) |
| No sound | Check the volume and that the radio is not muted (long-press the knob) |
| Radio chip dropouts or SSB fails to load | Set `I2C_FAST_MODE 0` in `src/main.cpp`, rebuild and upload |

To change a setting in `src/main.cpp`: open the file with **TextEdit** (right-click > Open With), change the number, save, then repeat Part 4 step 14 and Part 7.

---

## Go back to the old recipe (restore your backup)
Paste (change `YOUR-PORT`):
```
~/.platformio/penv/bin/python ~/.platformio/packages/tool-esptoolpy/esptool.py --chip esp32 --port YOUR-PORT --baud 460800 write_flash 0 ~/Desktop/ats25x1_backup.bin
```
Wait until it finishes, then the radio is exactly how it was. 

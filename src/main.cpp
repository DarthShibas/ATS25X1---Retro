/*
  MIKA ATS25X1  -  minimal, flicker-free firmware
  ---------------------------------------------------------------
  Hardware : ESP32 (classic) + Si4732 + ILI9341 320x240 + XPT2046 touch
             + rotary encoder with push switch + LiPo battery
  Features : FM + RDS, AM (LW/MW/SW), SSB (LSB/USB), 36 memory presets,
             battery readout, touch + encoder control, amber/brass look
  No WiFi, no decoders, no web server - on purpose.

  Pin numbers are the defaults from the stock Harduino setting.ini.
  Controls
    Encoder turn        : tune  (or volume when VOL is selected)
    Encoder short press : switch between TUNE and VOL
    Encoder long press  : mute / unmute
    MENU > WIFI > BROWSER UPDATE : update the firmware from any browser (Chrome, Edge, Firefox, Safari),
                          over the radio's own WiFi or over your home WiFi (http://mika-ats25x1.local)
    SCOPE (tap S-meter) : band sweep spectrum + waterfall, tap a signal to tune it
    MENU                : brightness, screen dimming, sleep timer, themes, AGC/attenuator, ...
    Touch               : BAND / MODE / STEP / MEM / MENU keys, <<  >> keys
                          (seek on FM and MW, fast-tune elsewhere),
                          tap the dial to jump to a frequency,
                          tap the VOL area in the top bar to mute
*/

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include "mika_icon.h"
template <class G> static void drawMika(G &g, int x, int y, const uint16_t *d, int n) {      // draws the icon row by row, skipping the transparent colour
  for (int r = 0; r < n; r++) {
    int c = 0;
    while (c < n) {
      while (c < n && d[r * n + c] == MIKA_KEY) c++;
      int s = c;
      while (c < n && d[r * n + c] != MIKA_KEY) c++;
      if (c > s) g.pushImage(x + s, y + r, c - s, 1, (uint16_t *)(d + r * n + s));
    }
  }
}
#include <TFT_eSPI.h>
#include <SI4735.h>
#include "driver/gpio.h"
#include "esp_system.h"
#include "esp_sleep.h"
#include "driver/rtc_io.h"
#include "driver/adc.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <sys/time.h>
#include "esp_sntp.h"
#include <ctype.h>
#include "driver/i2s.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// SSB needs the Si4732 patch (patch_init.h from the SI4735 library examples).
// Without that file the firmware still builds, but SSB is disabled.
#if __has_include("patch_init.h")
#include "patch_init.h"
#define SSB_ENABLED 1
#else
#define SSB_ENABLED 0
#endif

#define FW_VERSION "6.19"

// ================================================================ CONFIG
// ---- pins (stock defaults) ----
#define PIN_SDA        21
#define PIN_SCL        22
#define PIN_SI_RESET   12
#define PIN_ENC_A      17
#define PIN_ENC_B      16
#define PIN_ENC_SW     33
#define PIN_BAT        35
#define PIN_BL         14
#define PIN_AUDIO_MUTE 27
#define PIN_CHG        36           // charge-sense input (the stock firmware's "battery charge" pin)

// ---- behaviour switches ----
#define SCREEN_ROTATION      1      // 1 or 3 (landscape). If upside down use 3, then recalibrate touch
#define INVERT_DISPLAY       0      // 1 if the colours look negative
#define BL_ACTIVE_HIGH_DEFAULT 0    // this board's backlight is active-LOW. Change it in MENU > BL POLARITY if needed
#define ENC_STEPS_DEFAULT    8      // quadrature counts per click (MENU > KNOB STEPS: 2, 4 or 8)
#define ENC_FLIP_DEFAULT     1      // 1 = clockwise raises the frequency/volume on this knob (MENU > KNOB DIR)
#define BAT_DIVIDER          2.0f   // battery divider ratio (calibrate in MENU > BATTERY)
#define VOL_MAX              30     // volume steps shown on screen (0-30)
#define VOL_CHIP_MIN         18     // chip volume at step 1 (the chip's 0-63 scale is too quiet below this)
#define I2C_FAST_MODE        1      // 400 kHz I2C. Set 0 (100 kHz) if the radio chip drops out or SSB loading fails;
                                    // the two boards are joined by a ribbon cable

// ================================================================ PALETTE / THEMES
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
static uint16_t C_BG, C_PANEL, C_KEY, C_KEY_HI, C_KEY_LO, C_BRASS, C_AMBER, C_AMBER_DK,
                C_CREAM, C_DIAL, C_DIAL_SH, C_INK, C_RED, C_GREEN, C_DIM, C_WHITE;
// order: BG PANEL KEY KEY_HI KEY_LO BRASS AMBER AMBER_DK CREAM DIAL DIAL_SH INK RED GREEN DIM
#define NTHEMES 13
#define THEME_DEFAULT 8                  // what a new or reset radio starts with; the same look as on the other radios
static const uint8_t THEMES[NTHEMES][16][3] = {
  // 0 AUTUMN: dark walnut, glowing amber, copper and red leaves
  {{24,14,10},{56,32,20},{98,46,24},{184,104,58},{20,11,8},{210,92,28},{255,170,0},{112,66,0},{240,220,176},{230,206,150},{198,170,112},{62,30,16},{212,48,32},{140,200,80},{126,100,76},{255,255,255}},
  // 1 SPRING: fresh green with pink blossom
  {{10,28,18},{22,58,36},{84,40,78},{214,120,170},{28,10,28},{230,110,165},{170,250,130},{60,110,50},{240,250,224},{236,246,222},{196,214,180},{24,70,36},{222,44,60},{120,230,110},{130,164,130},{255,255,255}},
  // 2 HALLOWEEN: purple-black night, pumpkin orange, slime green
  {{18,10,26},{44,22,58},{110,52,14},{255,140,30},{30,14,4},{255,112,0},{255,150,24},{112,52,0},{250,236,200},{36,22,50},{16,8,24},{255,138,24},{222,40,30},{124,222,60},{134,98,156},{255,255,255}},
  // 3 FRI 13: black, bone white and blood red, pale mask-grey dial
  {{8,8,10},{28,20,22},{56,28,28},{146,66,60},{10,6,6},{168,22,22},{226,230,212},{78,80,72},{176,184,164},{192,200,180},{150,158,138},{22,30,22},{214,18,18},{100,168,84},{104,100,94},{255,255,255}},
  // 4 SHIBA: light cream, shiba orange and cocoa brown, white dial
  {{252,243,226},{246,206,148},{244,172,92},{255,226,178},{150,86,34},{226,130,44},{168,68,10},{186,128,70},{62,38,22},{255,251,240},{234,216,186},{62,38,22},{206,42,32},{36,118,52},{150,118,86},{62,38,22}},
  // 5 HOLIDAYS: pine green, holly red, gold and snow white
  {{10,30,18},{20,58,34},{138,28,34},{214,76,74},{58,10,12},{218,176,64},{255,222,110},{122,94,26},{240,246,236},{232,240,226},{170,190,168},{16,60,30},{214,34,40},{80,208,110},{110,150,120},{255,255,255}},
  // 6 NEON: night purple with hot magenta and cyan
  {{10,6,26},{28,14,56},{58,22,96},{176,72,232},{8,4,18},{0,204,232},{255,64,206},{112,22,92},{220,230,255},{26,16,58},{12,6,32},{0,226,250},{255,50,92},{60,255,162},{124,104,176},{255,255,255}},
  // 7 WINTER: deep navy with ice blue
  {{8,16,30},{18,38,66},{36,64,102},{124,174,224},{6,12,22},{122,192,232},{156,224,255},{40,92,132},{226,241,253},{222,236,248},{160,184,208},{14,34,60},{222,62,62},{92,212,172},{100,132,164},{255,255,255}},
  // 8 DEFAULT: black, white and blue, green and red only where they mean something
  {{0,0,0},{24,27,33},{40,46,58},{104,116,136},{12,14,18},{64,136,240},{255,255,255},{72,84,104},{216,224,236},{16,18,24},{6,8,12},{216,224,236},{232,40,40},{40,196,80},{128,138,154},{255,255,255}},
  // 9 SUMMER: sea blue, sand and sun
  {{4,36,66},{8,66,108},{10,100,110},{96,206,206},{2,22,40},{250,150,30},{255,214,60},{130,100,30},{255,246,214},{255,240,196},{232,206,148},{10,60,96},{232,50,40},{90,220,130},{120,160,180},{255,255,255}},
  // 10 SUNSET: violet to orange
  {{24,8,40},{66,18,78},{120,30,84},{240,110,100},{16,4,26},{255,110,60},{255,196,40},{130,70,40},{255,232,206},{40,12,60},{20,6,34},{255,176,80},{240,50,50},{110,220,110},{170,120,160},{255,255,255}},
  // 11 NIGHT RED: nothing but red, for eyes used to the dark
  {{0,0,0},{36,0,0},{56,0,0},{130,0,0},{16,0,0},{170,0,0},{255,0,0},{90,0,0},{220,0,0},{20,0,0},{10,0,0},{220,0,0},{255,0,0},{200,0,0},{130,0,0},{255,0,0}},
  // 12 NIGHT GREEN: nothing but green
  {{0,0,0},{0,27,0},{0,42,0},{0,97,0},{0,12,0},{0,127,0},{0,191,0},{0,67,0},{0,165,0},{0,15,0},{0,7,0},{0,165,0},{0,191,0},{0,150,0},{0,97,0},{0,191,0}},
};
// scope colours: dark -> mid -> bright, as indexes into the theme (6 = accent, 5 = brass, 12 = red, 8 = text, 0 = background)
static const uint8_t SC_MID[NTHEMES] = {6, 6, 6, 12, 5, 12, 5, 5, 5, 5, 5, 5, 5};
static const uint8_t SC_HI[NTHEMES]  = {8, 8, 13, 6, 8, 6, 6, 8, 6, 6, 6, 6, 6};
static const char *THEME_NAMES[NTHEMES] = {"AUTUMN", "SPRING", "HALLOWEEN", "FRI 13", "SHIBA INU", "HOLIDAYS", "NEON", "WINTER", "DEFAULT",
                                             "SUMMER", "SUNSET", "NIGHT RED", "NIGHT GREEN"};
// the order in the menu; the numbers above are what is saved, so they never change
static const uint8_t THEME_ORDER[NTHEMES] = {8, 1, 9, 0, 7, 10, 6, 2, 5, 4, 3, 11, 12};
static uint8_t theme = THEME_DEFAULT;
static void applyTheme(uint8_t t) {
  uint16_t *c[16] = {&C_BG, &C_PANEL, &C_KEY, &C_KEY_HI, &C_KEY_LO, &C_BRASS, &C_AMBER, &C_AMBER_DK,
                     &C_CREAM, &C_DIAL, &C_DIAL_SH, &C_INK, &C_RED, &C_GREEN, &C_DIM, &C_WHITE};
  if (t >= NTHEMES) t = THEME_DEFAULT;
  for (int i = 0; i < 16; i++) *c[i] = RGB565(THEMES[t][i][0], THEMES[t][i][1], THEMES[t][i][2]);
}

static bool nightTheme() { return theme >= 11; }
static uint16_t nightColor(uint16_t c) {                  // a fixed colour as red or green only, as bright as it was
  if (!nightTheme()) return c;
  int v = (((c >> 11) << 1) + ((c >> 5) & 63) * 2 + ((c & 31) << 1)) / 8;    // 0..31
  return theme == 11 ? (uint16_t)(v << 11) : (uint16_t)((v * 3 / 2) << 5);
}
static uint8_t themeStep(uint8_t t, int dir) {
  int k = 0;
  for (int i = 0; i < NTHEMES; i++) if (THEME_ORDER[i] == t) k = i;
  return THEME_ORDER[(k + NTHEMES + dir) % NTHEMES];
}

// ================================================================ BANDS
enum Mode : uint8_t { M_FM = 0, M_AM = 1, M_LSB = 2, M_USB = 3 };
enum ChipMode : uint8_t { CM_FM, CM_AM, CM_SSB };
enum Screen : uint8_t { SCR_MAIN, SCR_BANDS, SCR_MEM, SCR_MENU, SCR_UPDATE, SCR_SCOPE, SCR_KB, SCR_INFO, SCR_RDS };

struct Band {
  const char *name;
  uint32_t minHz, maxHz, defHz;
  uint8_t defMode;
  uint32_t stepHz;
};

// US layout: FM on the 200 kHz grid (87.9 - 107.9), MW on the 10 kHz grid.
static const Band bands[] = {
  {"FM",       87900000UL, 107900000UL,  98100000UL, M_FM, 100000},
  {"LW",         153000UL,    279000UL,    189000UL, M_AM, 9000},
  {"MW",         520000UL,   1710000UL,   1000000UL, M_AM, 10000},
  {"SW ALL",    1700000UL,  30000000UL,   5000000UL, M_AM, 5000},
  {"120m BC",   2300000UL,   2495000UL,   2310000UL, M_AM, 5000},
  {"90m BC",    3200000UL,   3400000UL,   3300000UL, M_AM, 5000},
  {"75m BC",    3900000UL,   4000000UL,   3950000UL, M_AM, 5000},
  {"60m BC",    4750000UL,   5060000UL,   4900000UL, M_AM, 5000},
  {"49m BC",    5900000UL,   6200000UL,   6000000UL, M_AM, 5000},
  {"41m BC",    7200000UL,   7450000UL,   7300000UL, M_AM, 5000},
  {"31m BC",    9400000UL,   9900000UL,   9500000UL, M_AM, 5000},
  {"25m BC",   11600000UL,  12100000UL,  11800000UL, M_AM, 5000},
  {"22m BC",   13570000UL,  13870000UL,  13700000UL, M_AM, 5000},
  {"19m BC",   15100000UL,  15800000UL,  15300000UL, M_AM, 5000},
  {"16m BC",   17480000UL,  17900000UL,  17700000UL, M_AM, 5000},
  {"15m BC",   18900000UL,  19020000UL,  18950000UL, M_AM, 5000},
  {"13m BC",   21450000UL,  21850000UL,  21600000UL, M_AM, 5000},
  {"11m BC",   25670000UL,  26100000UL,  25800000UL, M_AM, 5000},
  {"160m HAM",  1800000UL,   2000000UL,   1900000UL, M_LSB, 1000},
  {"80m HAM",   3500000UL,   4000000UL,   3850000UL, M_LSB, 1000},
  {"40m HAM",   7000000UL,   7300000UL,   7200000UL, M_LSB, 1000},
  {"30m HAM",  10100000UL,  10150000UL,  10130000UL, M_USB, 1000},
  {"20m HAM",  14000000UL,  14350000UL,  14250000UL, M_USB, 1000},
  {"17m HAM",  18068000UL,  18168000UL,  18130000UL, M_USB, 1000},
  {"15m HAM",  21000000UL,  21450000UL,  21300000UL, M_USB, 1000},
  {"12m HAM",  24890000UL,  24990000UL,  24950000UL, M_USB, 1000},
  {"10m HAM",  28000000UL,  29700000UL,  28400000UL, M_USB, 1000},
  {"CB 11m",   26965000UL,  27405000UL,  27185000UL, M_AM, 5000},
};
static const uint8_t NB = sizeof(bands) / sizeof(bands[0]);
static const uint8_t BAND_FM = 0, BAND_MW = 2;

static const char *MODE_NAMES[] = {"FM", "AM", "LSB", "USB"};
static const char *AM_BW_NAMES[] = {"6.0k", "4.0k", "3.0k", "2.0k", "1.0k", "1.8k", "2.5k"};
static const char *SSB_BW_NAMES[] = {"1.2k", "2.2k", "3.0k", "4.0k", "0.5k", "1.0k"};
static const uint32_t FM_STEPS[]  = {100000, 200000};
static const uint32_t AM_STEPS[]  = {1000, 5000, 9000, 10000};
static const uint32_t SSB_STEPS[] = {100, 500, 1000, 5000};

#define MEM_SLOTS 36
struct MemSlot { uint32_t fHz; uint8_t band; uint8_t mode; uint8_t used; uint8_t pad; };

static const uint16_t DIM_SECS[]   = {0, 15, 30, 60, 120, 300};
static const char *DIM_NAMES[]     = {"OFF", "15 sec", "30 sec", "1 min", "2 min", "5 min"};
static const uint16_t SLEEP_MINS[] = {0, 15, 30, 60, 90};
static const char *SLEEP_NAMES[]   = {"OFF", "15 min", "30 min", "60 min", "90 min"};
static const uint8_t ATT_LEVELS[]  = {0, 6, 12, 18, 24, 30, 36};            // 0 = AGC automatic
static const char *ATT_NAMES[]     = {"AUTO", "ATT 6", "ATT 12", "ATT 18", "ATT 24", "ATT 30", "ATT 36"};

// US RBDS program types
static const char *PTY_NAMES[32] = {"", "News", "Information", "Sports", "Talk", "Rock", "Classic Rock", "Adult Hits",
  "Soft Rock", "Top 40", "Country", "Oldies", "Soft", "Nostalgia", "Jazz", "Classical", "R&B", "Soft R&B",
  "Foreign Lang.", "Relig. Music", "Relig. Talk", "Personality", "Public", "College", "", "", "", "", "",
  "Weather", "Emerg. Test", "EMERGENCY"};

// first-run presets: WWV/WWVH, CHU, AM calling, CB 19, SSTV, maritime net, 10 m SSB calling
struct DefPreset { uint32_t hz; uint8_t mode; };
static const DefPreset DEF_PRESETS[] = {
  {2500000UL, M_AM}, {5000000UL, M_AM}, {10000000UL, M_AM}, {15000000UL, M_AM}, {20000000UL, M_AM},
  {3330000UL, M_AM}, {7850000UL, M_AM}, {14670000UL, M_AM},
  {3885000UL, M_AM}, {7290000UL, M_AM}, {27185000UL, M_AM},
  {14230000UL, M_USB}, {14300000UL, M_USB}, {28400000UL, M_USB},
};
static uint8_t bandForFreq(uint32_t hz, uint8_t m) {
  if (m == M_FM) return BAND_FM;
  for (uint8_t i = 4; i < NB; i++) if (hz >= bands[i].minHz && hz <= bands[i].maxHz) return i;
  if (hz >= bands[2].minHz && hz <= bands[2].maxHz) return 2;      // MW
  if (hz >= bands[1].minHz && hz <= bands[1].maxHz) return 1;      // LW
  return 3;                                                        // SW ALL
}

// ================================================================ GLOBALS
SI4735 rx;
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite dialSpr = TFT_eSprite(&tft);
Preferences prefs;
static bool dialOk = false;
static bool uiReady = false;      // main screen has been drawn at least once

static uint8_t  bandIdx = 0, mode = M_FM, chipMode = CM_FM;
static uint32_t fHz = 98100000UL, stepHz = 100000;
static uint8_t  vol = 18, amBwIdx = 1, ssbBwIdx = 1, bright = 8, nightDim = 0;
static bool     muted = false, focusVol = false, ssbLoaded = false;
static uint32_t focusAt = 0;                           // last time the knob was used while it controls volume
static bool     bfoFlipL = false, bfoFlipU = false;
static float    batScale = 1.0f;
static MemSlot  mems[MEM_SLOTS];
static uint16_t calData[5];

static Screen   screen = SCR_MAIN;
static uint8_t  bandPage = 0, memPage = 0;
static bool     memStore = false;
static uint32_t memMsgUntil = 0;

// live status
static char     psName[9] = "", rtText[65] = "";
static uint32_t tunedAt = 0;
static bool     rdsLock = false, stereo = false;
static float    rssiAvg = 0;
static uint8_t  rssiShow = 0, snrShow = 0;
static float    batV = 0;
static uint8_t  batP = 0;
static char     toastMsg[40] = "";
static uint32_t toastUntil = 0;
static uint32_t saveAt = 0;

static uint8_t  dimIdx = 3, sleepIdx = 0, attIdx = 0, menuPage = 0, menuPrev = 0;
static uint32_t lastActivity = 0, sleepAt = 0;
static bool     dimmed = false, sleepWarned = false, batBlink = false;
static uint8_t  batWarnLevel = 0, batWarnEvent = 0;
static char     ptyStr[20] = "", stInfo[34] = "";
static bool     memPending = false;                     // a touch on a memory slot waits for release (tap) or 0.8 s (hold)
static uint16_t memPx = 0, memPy = 0;

// new in 1.6: runtime options
static uint8_t  dialStyle = 0;                         // 0 classic dial, 1 graph of the band scan ("blood" on the FRI 13 theme), 3 signal trend
static bool     blActiveHigh = (BL_ACTIVE_HIGH_DEFAULT != 0), knobFlip = (ENC_FLIP_DEFAULT != 0);
static uint8_t  encDiv = ENC_STEPS_DEFAULT;
static uint8_t  chgMode = 1;                           // 0 off, 1 pin HIGH = charging, 2 pin LOW = charging
static bool     charging = false;
static bool     vStepChg = false;                       // battery voltage jumped up when USB power appeared (backup charge detector)
static uint32_t batLoadAt = 0;                              // when the radio last changed its own load (WiFi, backlight, volume): a voltage step right after that is NOT a charger
static inline void batLoadEvent() { batLoadAt = millis() | 1; }
static uint16_t chgMv = 0;
static uint8_t  clkAuto = 2, tzIdx = 0, unitsF = 1;       // clkAuto: 0 OFF, 1 SYNC every few minutes, 2 ALWAYS connected
static bool     namesDirty = false, autoLoc = true, locDone = false;
static uint8_t  swGuide = 1;                                    // shortwave station guide (what is usually heard on a frequency)
static uint8_t  seekLvl = 1, fmSnd = 0;                   // seek sensitivity (0 sensitive, 1 normal, 2 strict), FM sound (0 auto stereo, 1 always mono)
static uint16_t rdsGrpCnt = 0;
static uint16_t dgPi = 0, dgGps = 0, dgTot = 0; static uint8_t dgPty = 0, dgSync = 0; static uint8_t dgTypes[16];
static char dgPs[9] = "", dgRt[65] = "";                     // raw RDS data as the chip delivers it (diagnostic screen)
static char     labName[9] = "";                      // station name that has stayed unchanged for a while (the fixed label); rotating display text never gets in
static uint32_t psSince = 0;
static char     dynName[44] = "";                     // stations whose name keeps changing (NORTHEAST / PUBLIC / RADIO): the words collected into one line
static bool     dynPs = false;
static uint32_t psChg[4] = {0, 0, 0, 0};              // times of the last four name changes
static char     callSign[6] = "";                     // call letters decoded from the station's PI code (US stations)
static uint16_t piCand = 0;
static uint8_t  piCnt = 0;
static uint8_t  rdsQual = 0;                              // 0 weak, 1 fair, 2 good (RDS groups per second)
#define NAME_MAX 32
struct NameEnt { uint16_t f; uint8_t user; char n[9]; };
static NameEnt names[NAME_MAX];
#define CITY_MAX 64
struct CityEnt { uint16_t f; char c[17]; };           // city of a station (built-in list or typed on the web page), shown beside the station name
static CityEnt cities[CITY_MAX];
static uint8_t nameNext = 0;
static uint8_t  rdsQ = 1;                               // RDS accuracy: 0 fast (accepts damaged data), 1 normal, 2 strict (error-free only)
static uint8_t  syncIdx = 0, saverIdx = 0, wxKind = 4;         
static bool     saverActive = false, wifiUp = false, wifiSaved = false;
static char     syShort[22] = "";
static char     webPin[24] = "";                        // browser sign-in PIN (user "radio"), kept between restarts
static bool     webOn = false, wifiNewCreds = false, syGood = false;                      // short reason shown on the clock line when a sync fails
static int8_t   wifiLvl = -1;                          // -1 hidden, 0 connecting/lost, 1..4 bars
static char     wxLat[12] = "", wxLon[12] = "";   // empty until your location is found automatically or entered on the update page
static bool     timeSynced = false, wxValid = false;
static float    wxTempC = 0;
static uint32_t syncNextAt = 8000;
static bool     toastWarn = false;
static char     syInfo[64] = "no sync yet";
static int      wxErr = 0;
static uint8_t  hwMuteMode = 0;                         // optional external mute pin (GPIO27): 0 off, 1 HIGH = mute, 2 LOW = mute
static uint8_t  anScan = 3;                             // graph auto scan: 0 off, 1 once per band, 2 every 30 s, 3 every 60 s, 4 non-stop
static uint8_t  scSpeed = 1;                           // scope sweep: 0 fine, 1 normal, 2 fast

#define D_FREQ   1
#define D_STATUS 2
#define D_INFO   4
#define D_DIAL   8
#define D_METER  16
#define D_BTNS   32
#define D_CLOCK  64
#define D_ALL    127
static uint8_t dirty = D_ALL;

// ---- forward declarations ----
static void drawMainStatic();
static void serviceMain();
static void drawBands();
static void drawMem();
static void drawMemHeader();
static void drawMenu();
static void drawMenuRow(uint8_t i);
static uint8_t effBright();
static void applyMode();
static void tuneRadio();
static void saveSettings();
static void startUpdateScreen();
static void cancelUpdate(bool restart);
static void uiSpritesBack();
static void ghUpdate();
static void updService();
static void enterScope();
static void scopeStep();
static void touchScope(uint16_t x, uint16_t y);
static void goToSleep();
static void saveClock();
static void clockSyncStart(bool manual);
static void clockSyncService(uint32_t now);
static void quickStore();
static void tickerService(uint32_t now);
static void scopeAxis(char *o, size_t n, uint32_t hz);
static void onLongPress(uint16_t x, uint16_t y);
static void memLongPress(uint16_t x, uint16_t y);
static void pollCharge();
static void applyGain();
static bool wake();
static void saverStop();
static void startKb();
static void startKbPass();
static void bgStop(bool restore);

// ================================================================ BACKLIGHT
#define BL_CH 0
static void blInit() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_BL, 5000, 8);
#else
  ledcSetup(BL_CH, 5000, 8);
  ledcAttachPin(PIN_BL, BL_CH);
#endif
}
static void blSet(uint8_t level) {              // 1..10
  batLoadEvent();
  if (level < 1) level = 1;
  if (level > 10) level = 10;
  uint8_t duty = (uint8_t)map(level, 1, 10, 25, 255);
  if (!blActiveHigh) duty = 255 - duty;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_BL, duty);
#else
  ledcWrite(BL_CH, duty);
#endif
}

// ================================================================ ENCODER
volatile int16_t encAcc = 0;
static const DRAM_ATTR int8_t ENC_TAB[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
static void IRAM_ATTR encIsr() {
  static uint8_t st = 0;
  st = ((st << 2) | (gpio_get_level((gpio_num_t)PIN_ENC_A) << 1) | gpio_get_level((gpio_num_t)PIN_ENC_B)) & 0x0F;
  encAcc += ENC_TAB[st];
}

// ================================================================ BATTERY
static float readBatteryV() {
  uint32_t a[24];
  for (int i = 0; i < 24; i++) { a[i] = analogReadMilliVolts(PIN_BAT); delayMicroseconds(300); }
  for (int i = 1; i < 24; i++) { uint32_t k = a[i]; int j = i - 1; while (j >= 0 && a[j] > k) { a[j + 1] = a[j]; j--; } a[j + 1] = k; }
  uint32_t s = 0;
  for (int i = 6; i < 18; i++) s += a[i];                          // drop the highest and lowest quarter (speaker / WiFi spikes)
  return (s / 12.0f) / 1000.0f * BAT_DIVIDER * batScale;
}
static uint8_t batPercent(float v) {            // typical single-cell LiPo curve
  static const float tv[] = {3.30f, 3.50f, 3.60f, 3.70f, 3.80f, 3.90f, 4.00f, 4.20f};
  static const uint8_t tp[] = {0, 10, 25, 50, 65, 80, 90, 100};
  if (v <= tv[0]) return 0;
  if (v >= tv[7]) return 100;
  for (int i = 1; i < 8; i++) {
    if (v <= tv[i]) return (uint8_t)(tp[i - 1] + (tp[i] - tp[i - 1]) * (v - tv[i - 1]) / (tv[i] - tv[i - 1]));
  }
  return 100;
}
static void pollCharge() {                         // charge sensing on the stock "battery charge" pin
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_CHG);
  chgMv = (uint16_t)(sum / 8);
  bool c = false;
  if (chgMode == 1) c = chgMv > 1000;
  else if (chgMode == 2) c = chgMv < 1000;
  else if (chgMode == 3) c = chgMv > 1000 || vStepChg;
  static uint8_t cnt = 0;                           // require two matching readings so noise cannot flicker the bolt
  if (c != charging) { if (++cnt >= 2) { charging = c; cnt = 0; dirty |= D_STATUS; } }
  else cnt = 0;
}
static uint32_t batStepT = 0;
static float batMsPerPct = 0;
static uint8_t batStepN = 0;
static void pollBattery() {
  float v = readBatteryV();
  { static float ref = 0; static uint8_t hold = 0;                           // AUTO charge detect: a quick 0.04 V rise = USB plugged in, a quick fall = unplugged
    if (ref < 0.1f) ref = v;
    if (batLoadAt && (int32_t)(millis() - batLoadAt) < 12000) ref = v;      // own load just changed: follow the voltage, do not call it a charger
    else if (v - ref >= 0.04f) { vStepChg = true; ref = v; hold = 0; dirty |= D_STATUS; }
    else if (ref - v >= 0.04f) { vStepChg = false; ref = v; hold = 0; dirty |= D_STATUS; }
    else ref += (v - ref) * 0.03f;
    (void)hold; }
  static float filt = 0;
  if (batV <= 0.1f || filt <= 0.1f || fabsf(v - filt) > 0.25f) filt = v;      // first reading, or a real jump (charger plugged in / removed)
  else filt += (v - filt) * 0.05f;                                           // otherwise a slow average (a couple of minutes)
  v = filt;
  uint8_t p = batPercent(v);
  static uint32_t pStep = 0;
  if (batV > 0.1f) {                                                         // the percentage moves one point at a time, only the right way, at most every 90 s
    int d = (int)p - (int)batP;
    bool right = charging ? d > 0 : d < 0;
    if (d >= 8 || d <= -8) pStep = millis();                                 // a real jump (charger in/out): accept it
    else if (right && millis() - pStep > 90000UL) { p = (uint8_t)(batP + (d > 0 ? 1 : -1)); pStep = millis(); }
    else p = batP;
  } else pStep = millis();
  if (batV > 0.1f && p != batP) {                                            // time-left estimate: how long each 1 % really takes
    if (charging || p > batP) { batStepT = 0; batStepN = 0; }
    else {
      uint32_t t2 = millis();
      if (batStepT && p + 1 == batP) {
        float iv = (float)(t2 - batStepT);
        if (iv > 30000.0f && iv < 3600000.0f) { batMsPerPct = batStepN ? batMsPerPct * 0.7f + iv * 0.3f : iv; if (batStepN < 250) batStepN++; }
      }
      batStepT = t2;
    }
  }
  if (fabsf(v - batV) >= 0.02f || p != batP) { batV = v; batP = p; dirty |= D_STATUS; }
  if (!charging && p <= 15 && v > 2.5f) {         // ignore a bogus 0 V reading and the charging state
    if (batWarnLevel < 1) { batWarnLevel = 1; batWarnEvent = 1; }
    if (p <= 5 && batWarnLevel < 2) { batWarnLevel = 2; batWarnEvent = 2; }
  } else if (p > 20) {
    batWarnLevel = 0;
  }
}

// ================================================================ SETTINGS
static void loadSettings() {
  bandIdx  = prefs.getUChar("band", 0);
  fHz      = prefs.getUInt("freq", 98100000UL);
  mode     = prefs.getUChar("mode", M_FM);
  stepHz   = prefs.getUInt("step", 200000);
  vol      = prefs.getUChar("vol30", 18);
  amBwIdx  = prefs.getUChar("amBw", 1);
  ssbBwIdx = prefs.getUChar("ssbBw", 1);
  bright   = prefs.getUChar("bri", 8);
  nightDim = prefs.getUChar("ndim", 0) ? 1 : 0;
  bfoFlipL = prefs.getUChar("bfoL", 0);
  bfoFlipU = prefs.getUChar("bfoU", 0);
  batScale = prefs.getFloat("batK", 1.0f);
  theme    = prefs.getUChar("theme", THEME_DEFAULT);
  dialStyle = prefs.getUChar("dial", 0);
  scSpeed  = prefs.getUChar("scsp", 1);
  anScan   = prefs.getUChar("ascan", 3);
  hwMuteMode = prefs.getUChar("hwm", 0);
  blActiveHigh = prefs.getUChar("blhi", BL_ACTIVE_HIGH_DEFAULT) != 0;
  knobFlip = prefs.getUChar("kflip", ENC_FLIP_DEFAULT) != 0;
  encDiv   = prefs.getUChar("encd", ENC_STEPS_DEFAULT);
  chgMode  = prefs.getUChar("chg3", 3);
  clkAuto  = prefs.getUChar("clkm", 2);                  // default: stay connected
  rdsQ     = prefs.getUChar("rdsq3", 1);
  autoLoc  = prefs.getUChar("aloc", 1) != 0;
  seekLvl = prefs.getUChar("seekl", 1); if (seekLvl > 2) seekLvl = 1;
  fmSnd = prefs.getUChar("fmsnd", 0); if (fmSnd > 2) fmSnd = 0;
  swGuide = prefs.getUChar("swg", 1) & 1;
  syncIdx  = prefs.getUChar("syncn", 0);                 // default: refresh every 5 minutes
  saverIdx = prefs.getUChar("saver", 0);
  tzIdx    = prefs.getUChar("tz", 0);
  unitsF   = prefs.getUChar("unitf", 1);
  prefs.getString("lat", "").toCharArray(wxLat, sizeof wxLat);
  prefs.getString("lon", "").toCharArray(wxLon, sizeof wxLon);
  dimIdx   = prefs.getUChar("dim", 3);
  attIdx   = prefs.getUChar("att", 0);
  memset(names, 0, sizeof names);
  if (prefs.getBytesLength("names") == sizeof names) prefs.getBytes("names", names, sizeof names);
  if (prefs.getBytesLength("cities3") == sizeof cities) prefs.getBytes("cities3", cities, sizeof cities);
  memset(mems, 0, sizeof(mems));
  if (prefs.getBytesLength("mem") == sizeof(mems)) {
    prefs.getBytes("mem", mems, sizeof(mems));
  } else {                                           // first run: fill the useful default presets
    for (uint8_t i = 0; i < sizeof(DEF_PRESETS) / sizeof(DEF_PRESETS[0]) && i < MEM_SLOTS; i++) {
      mems[i].fHz = DEF_PRESETS[i].hz;
      mems[i].mode = DEF_PRESETS[i].mode;
      mems[i].band = bandForFreq(DEF_PRESETS[i].hz, DEF_PRESETS[i].mode);
      mems[i].used = 1;
    }
    prefs.putBytes("mem", mems, sizeof(mems));
  }
  // sanity
  if (bandIdx >= NB) bandIdx = 0;
  const Band &b = bands[bandIdx];
  if (mode > M_USB) mode = b.defMode;
  if (bandIdx == BAND_FM && mode != M_FM) mode = M_FM;
  if (bandIdx != BAND_FM && mode == M_FM) mode = M_AM;
  if (fHz < b.minHz || fHz > b.maxHz) fHz = b.defHz;
  if (vol > VOL_MAX) vol = 18;
  if (dialStyle > 3) dialStyle = 0;
  if (dialStyle == 2) dialStyle = 3;                                 // the old audio-spectrum style is gone: use the waveform
  if (scSpeed > 2) scSpeed = 1;
  if (anScan > 4) anScan = 3;
  if (hwMuteMode > 2) hwMuteMode = 0;
  if (encDiv != 2 && encDiv != 4 && encDiv != 8) encDiv = ENC_STEPS_DEFAULT;
  if (chgMode > 3) chgMode = 3;
  if (tzIdx > 4) tzIdx = 0;
  if (rdsQ > 2) rdsQ = 1;
  if (clkAuto > 2) clkAuto = 2;
  if (syncIdx > 4) syncIdx = 0;
  if (saverIdx > 5) saverIdx = 0;
  if (unitsF > 1) unitsF = 1;
  if (amBwIdx > 6) amBwIdx = 1;
  if (ssbBwIdx > 5) ssbBwIdx = 1;
  if (bright < 1 || bright > 10) bright = 8;
  if (batScale < 0.5f || batScale > 1.5f) batScale = 1.0f;
  if (theme >= NTHEMES) theme = THEME_DEFAULT;
  if (dimIdx > 5) dimIdx = 3;
  if (attIdx > 6) attIdx = 0;
  if (stepHz == 0) stepHz = (mode == M_FM) ? 100000 : 1000;
}
static void saveSettings() {
  prefs.putUChar("band", bandIdx);
  prefs.putUInt("freq", fHz);
  prefs.putUChar("mode", mode);
  prefs.putUInt("step", stepHz);
  prefs.putUChar("vol30", vol);
  prefs.putUChar("dial", dialStyle);
  prefs.putUChar("scsp", scSpeed);
  prefs.putUChar("ascan", anScan);
  prefs.putUChar("hwm", hwMuteMode);
  prefs.putUChar("blhi", blActiveHigh ? 1 : 0);
  prefs.putUChar("kflip", knobFlip ? 1 : 0);
  prefs.putUChar("encd", encDiv);
  prefs.putUChar("chg3", chgMode);
  prefs.putUChar("clkm", clkAuto);
  prefs.putUChar("syncn", syncIdx);
  prefs.putUChar("rdsq3", rdsQ);
  prefs.putUChar("aloc", autoLoc ? 1 : 0);
  prefs.putUChar("seekl", seekLvl);
  prefs.putUChar("fmsnd", fmSnd);
  prefs.putUChar("swg", swGuide);
  prefs.putUChar("saver", saverIdx);
  prefs.putUChar("tz", tzIdx);
  prefs.putUChar("unitf", unitsF);
  prefs.putUChar("amBw", amBwIdx);
  prefs.putUChar("ssbBw", ssbBwIdx);
  prefs.putUChar("bri", bright);
  prefs.putUChar("ndim", nightDim);
  prefs.putUChar("bfoL", bfoFlipL);
  prefs.putUChar("bfoU", bfoFlipU);
  prefs.putFloat("batK", batScale);
  prefs.putUChar("theme", theme);
  prefs.putUChar("dim", dimIdx);
  prefs.putUChar("att", attIdx);
  saveAt = 0;
}
static void markSave() { saveAt = millis() + 3000; }
static void saveMems() { prefs.putBytes("mem", mems, sizeof(mems)); }

// ================================================================ HELPERS
static inline uint8_t modeGroup() { return mode == M_FM ? 0 : (mode == M_AM ? 1 : 2); }

static uint32_t defaultStep() {
  if (mode == M_FM) return 100000;
  if (mode == M_AM) return bands[bandIdx].stepHz;
  return 1000;
}
static void toast(const char *m, uint16_t ms = 1500, bool warn = false) {
  strncpy(toastMsg, m, sizeof(toastMsg) - 1);
  toastMsg[sizeof(toastMsg) - 1] = 0;
  toastWarn = warn;
  toastUntil = millis() + ms;
  dirty |= D_INFO;
}
// Clearing the library's RDS text buffers has different names in different SI4735 versions
// (RdsInit in 2.1.8, clearRdsBuffer in some others). Use whichever exists; do nothing if neither does.
// RDS text arrives in pieces: the library hands back a half-filled buffer after every group, which looked erratic.
// A value is only accepted after it has been seen unchanged a few times in a row.
struct Stab { char cand[72]; uint8_t cnt; };
static Stab stPS, stRT;
struct Vote { char ch[64]; uint8_t cnt[64]; };                 // per-position vote: damaged characters never win
static Vote vPS, vRT;
static void voteUpdate(Vote &v, const char *snap, int n, uint8_t minc, char *out, bool fill = false) {
  int len = (int)strlen(snap);
  for (int i = 0; i < n; i++) {
    char c = (i < len) ? snap[i] : ' ';
    if (c == v.ch[i]) { if (v.cnt[i] < 8) v.cnt[i]++; }
    else if (v.cnt[i] > 0) v.cnt[i]--;
    else { v.ch[i] = c; v.cnt[i] = 1; }
  }
  int last = -1;
  for (int i = 0; i < n; i++) {
    char c = (v.cnt[i] >= minc) ? v.ch[i] : ' ';
    if (fill && c == ' ' && i < len && (isalnum((unsigned char)snap[i]) || snap[i] == ' ' || snap[i] == '\'' || snap[i] == '-' || snap[i] == '.' || snap[i] == ',')) c = snap[i];       // not yet confirmed: show what was just received
    out[i] = c; if (c != ' ') last = i;
  }
  out[last + 1] = 0;
}
// station names by frequency: learned from good RDS, or typed in on the web page
static void namesSave() { prefs.putBytes("names", names, sizeof names); }
static void citiesSave() { prefs.putBytes("cities3", cities, sizeof cities); }
static const char *cityFor(uint32_t hz) {
  uint16_t f = (uint16_t)(hz / 10000UL);
  for (int i = 0; i < CITY_MAX; i++) if (cities[i].f == f && cities[i].c[0]) return cities[i].c;
  return nullptr;
}
static const char *nameFor(uint32_t hz) {
  uint16_t f = (uint16_t)(hz / 10000UL);
  for (int i = 0; i < NAME_MAX; i++) if (names[i].f == f && names[i].n[0]) return names[i].n;
  return nullptr;
}
static void nameLearn(uint32_t hz, const char *ps, bool user) {
  uint16_t f = (uint16_t)(hz / 10000UL);
  int slot = -1;
  for (int i = 0; i < NAME_MAX; i++) if (names[i].f == f && names[i].n[0]) slot = i;
  if (slot >= 0 && names[slot].user && !user) return;
  if (slot >= 0 && !strcmp(names[slot].n, ps)) return;
  if (slot < 0) {
    for (int i = 0; i < NAME_MAX && slot < 0; i++) if (!names[i].n[0]) slot = i;
    if (slot < 0) { for (int k = 0; k < NAME_MAX && slot < 0; k++) { int i = (nameNext + k) % NAME_MAX; if (!names[i].user) slot = i; } nameNext = (uint8_t)((slot + 1) % NAME_MAX); }
    if (slot < 0) return;
  }
  names[slot].f = f; names[slot].user = user ? 1 : 0;
  strncpy(names[slot].n, ps, 8); names[slot].n[8] = 0;
}
static uint8_t ptyCand = 0, ptyCnt = 0;
static uint32_t rdsLastGroup = 0;
static void stabReset() { memset(&vPS, 0, sizeof vPS); memset(&vRT, 0, sizeof vRT); stPS.cand[0] = 0; stPS.cnt = 0; stRT.cand[0] = 0; stRT.cnt = 0; ptyCand = 0; ptyCnt = 0; }
static bool stabAccept(Stab &st, const char *v, uint8_t need, char *out, size_t outSz) {
  if (strcmp(st.cand, v) == 0) { if (st.cnt < 250) st.cnt++; }
  else { strncpy(st.cand, v, sizeof(st.cand) - 1); st.cand[sizeof(st.cand) - 1] = 0; st.cnt = 1; }
  if (st.cnt >= need && strcmp(out, v) != 0) { strncpy(out, v, outSz - 1); out[outSz - 1] = 0; return true; }
  return false;
}
template <typename T> static auto rdsBufClear(T &r, int) -> decltype(r.RdsInit(), void()) { r.RdsInit(); }
template <typename T> static auto rdsBufClear(T &r, long) -> decltype(r.clearRdsBuffer(), void()) { r.clearRdsBuffer(); }
template <typename T> static void rdsBufClear(T &, ...) {}
static void resetRds() {
  callSign[0] = 0; piCand = 0; piCnt = 0; labName[0] = 0; psSince = 0; dynName[0] = 0; dynPs = false; memset(psChg, 0, sizeof psChg);
  dgPi = 0; dgTot = 0; dgPty = 0; dgPs[0] = 0; dgRt[0] = 0; memset(dgTypes, 0, sizeof dgTypes);
  psName[0] = 0; rtText[0] = 0; rdsLock = false; ptyStr[0] = 0; stInfo[0] = 0; stabReset(); rdsLastGroup = 0;
  tunedAt = millis();
  if (chipMode == CM_FM) { rx.rdsClearFifo(); rdsBufClear(rx, 0); }       // drop the previous station's RDS data
  if (mode == M_FM) { const char *cn = nameFor(fHz); if (cn) { strncpy(psName, cn, sizeof(psName) - 1); psName[sizeof(psName) - 1] = 0; strncpy(labName, cn, 8); labName[8] = 0; } }   // remembered name until the real one arrives
}
static void fmtFreq(char *o, size_t n, uint32_t f, uint8_t m) {
  if (m == M_FM) snprintf(o, n, "%lu.%02lu", (unsigned long)(f / 1000000UL), (unsigned long)((f / 10000UL) % 100));
  else if (m == M_AM) snprintf(o, n, "%lu", (unsigned long)(f / 1000UL));
  else if (stepHz < 1000 || (f % 1000) != 0) snprintf(o, n, "%lu.%lu", (unsigned long)(f / 1000UL), (unsigned long)((f % 1000) / 100));
  else snprintf(o, n, "%lu", (unsigned long)(f / 1000UL));
}
static void fmtShort(char *o, size_t n, uint32_t f, uint8_t m) {
  if (m == M_FM) snprintf(o, n, "%lu.%lu", (unsigned long)(f / 1000000UL), (unsigned long)((f / 100000UL) % 10));
  else if (m == M_AM) snprintf(o, n, "%luk", (unsigned long)(f / 1000UL));
  else snprintf(o, n, "%lu.%lu", (unsigned long)(f / 1000UL), (unsigned long)((f % 1000) / 100));
}
static void fmtStep(char *o, size_t n) {
  if (stepHz >= 1000) snprintf(o, n, "%luk", (unsigned long)(stepHz / 1000UL));
  else snprintf(o, n, "%luHz", (unsigned long)stepHz);
}
static bool canSeek() { return mode == M_FM || (mode == M_AM && bandIdx == BAND_MW); }

// ================================================================ RADIO
static void loadSSB() {
#if SSB_ENABLED
  toast("LOADING SSB PATCH...", 4000);
  serviceMain();
  rx.queryLibraryId();
  rx.patchPowerUp();
  delay(50);
  rx.downloadPatch(ssb_patch_content, (uint16_t)sizeof(ssb_patch_content));
  rx.setSSBConfig(ssbBwIdx, 1, 0, 1, 0, 1);
  ssbLoaded = true;
  toastUntil = 0;
  dirty |= D_INFO;
#endif
}
static int16_t bfoValue() {
  int off = (int)(fHz % 1000);
  int sign = (mode == M_LSB) ? (bfoFlipL ? -1 : 1) : (bfoFlipU ? 1 : -1);
  return (int16_t)(sign * off);
}
static void tuneRadio() {                       // retune inside the current band
  if (mode == M_FM) rx.setFrequency((uint16_t)(fHz / 10000UL));
  else if (mode == M_AM) rx.setFrequency((uint16_t)(fHz / 1000UL));
  else {
    rx.setFrequency((uint16_t)(fHz / 1000UL));
    rx.setSSBBfo(bfoValue());
  }
  resetRds();
}
static uint8_t chipVolume() {                    // screen volume 0-30 -> chip volume 0-63
  if (muted || vol == 0) return 0;
  return (uint8_t)(VOL_CHIP_MIN + ((uint32_t)(vol - 1) * (63 - VOL_CHIP_MIN) + (VOL_MAX - 1) / 2) / (VOL_MAX - 1));
}
static void hwMute(bool on) {                      // external mute circuit on GPIO27, if your board needs it
  if (!hwMuteMode) return;
  pinMode(PIN_AUDIO_MUTE, OUTPUT);
  bool level = (hwMuteMode == 1) ? on : !on;        // mode 1: HIGH mutes; mode 2: LOW mutes
  digitalWrite(PIN_AUDIO_MUTE, level ? HIGH : LOW);
}
static void audioSweepMute(bool on) {
  batLoadEvent();              // total silence while sweeping: hard mute inside the chip + volume 0 + mute pin
  if (on) { rx.setAudioMute(true); rx.setVolume(0); hwMute(true); }
  else    { hwMute(false); rx.setAudioMute(false); rx.setVolume(chipVolume()); }
}
static void applyGain() {                       // AGC automatic, or a fixed attenuation step
  if (attIdx == 0) {
    rx.setAutomaticGainControl(0, 0);
  } else {
    uint8_t idx = ATT_LEVELS[attIdx];
    if (mode == M_FM && idx > 26) idx = 26;
    rx.setAutomaticGainControl(1, idx);
  }
}
template <typename T> static auto fmStereoCtl(T &r, bool on, int) -> decltype(r.setFmStereoOn(), void()) { if (on) r.setFmStereoOn(); else r.setFmStereoOff(); }
template <typename T> static void fmStereoCtl(T &, bool, ...) {}
static bool autoMonoForced = false;
static uint8_t amLo = 0, amHi = 0;
static void applyFmSound() { autoMonoForced = false; amLo = amHi = 0; if (mode == M_FM) fmStereoCtl(rx, fmSnd != 1, 0); }
static void applyMode() {                       // full (re)configuration of the chip
  const Band &b = bands[bandIdx];
  uint16_t minK = (uint16_t)(b.minHz / 1000UL), maxK = (uint16_t)(b.maxHz / 1000UL);
  uint16_t curK = (uint16_t)(fHz / 1000UL);
  uint16_t stK = (uint16_t)(stepHz / 1000UL);
  if (stK == 0) stK = 1;
  if (mode == M_FM) {
    rx.setFM((uint16_t)(b.minHz / 10000UL), (uint16_t)(b.maxHz / 10000UL), (uint16_t)(fHz / 10000UL), (uint16_t)(stepHz / 10000UL));
    { static const uint8_t RE[3] = {2, 1, 0}; rx.setRdsConfig(1, RE[rdsQ], RE[rdsQ], RE[rdsQ], RE[rdsQ]); }   // how many corrected bit errors a block may have
    rx.setFifoCount(1);
    applyFmSound();
    chipMode = CM_FM; ssbLoaded = false;
  } else if (mode == M_AM) {
    rx.setAM(minK, maxK, curK, stK);
    rx.setBandwidth(amBwIdx, 1);
    chipMode = CM_AM; ssbLoaded = false;
  } else {
#if SSB_ENABLED
    if (chipMode == CM_FM) { rx.setAM(minK, maxK, curK, 1); chipMode = CM_AM; }
    if (!ssbLoaded) loadSSB();
    rx.setSSB(minK, maxK, curK, 1, (mode == M_LSB) ? 1 : 2);
    rx.setSSBBfo(bfoValue());
    chipMode = CM_SSB;
#endif
  }
  if (attIdx) applyGain();
  rx.setVolume(chipVolume());
  resetRds();
}
static void setMode(uint8_t nm) {
  uint8_t og = modeGroup();
  mode = nm;
  if (modeGroup() != og) stepHz = defaultStep();
  applyMode();
  dirty |= D_ALL;
  markSave();
}
static void cycleMode() {
  if (mode == M_FM) { toast("FM BAND IS FM ONLY"); return; }
  uint8_t nm = (mode == M_AM) ? M_LSB : (mode == M_LSB ? M_USB : M_AM);
#if !SSB_ENABLED
  if (nm != M_AM) { toast("SSB PATCH NOT INSTALLED", 2500); return; }
#endif
  setMode(nm);
}
static void cycleStep() {
  const uint32_t *t; uint8_t n;
  switch (modeGroup()) {
    case 0: t = FM_STEPS; n = 2; break;
    case 1: t = AM_STEPS; n = 4; break;
    default: t = SSB_STEPS; n = 4; break;
  }
  uint8_t i = 0;
  for (; i < n; i++) if (t[i] == stepHz) break;
  if (i >= n) i = n - 1;
  stepHz = t[(i + 1) % n];
  dirty |= D_INFO | D_BTNS | D_FREQ;
  markSave();
}
static void selectBand(uint8_t idx) {
  bandIdx = idx;
  const Band &b = bands[idx];
  mode = b.defMode;
#if !SSB_ENABLED
  if (mode >= M_LSB) mode = M_AM;
#endif
  fHz = b.defHz;
  stepHz = defaultStep();
  applyMode();
  markSave();
}
static void tuneBy(int32_t steps) {
  const Band &b = bands[bandIdx];
  int64_t f = (int64_t)fHz + (int64_t)steps * (int64_t)stepHz;
  if (f > (int64_t)b.maxHz) f = b.minHz;
  if (f < (int64_t)b.minHz) f = b.minHz + ((b.maxHz - b.minHz) / stepHz) * stepHz;
  fHz = (uint32_t)f;
  tuneRadio();
  dirty |= D_FREQ | D_DIAL | D_INFO;
  markSave();
}
static void tuneFromDial(uint16_t x) {
  const Band &b = bands[bandIdx];
  double frac = ((double)x - 10.0) / 299.0;
  if (frac < 0) frac = 0;
  if (frac > 1) frac = 1;
  double f = b.minHz + frac * (double)(b.maxHz - b.minHz);
  uint32_t snapped = b.minHz + (uint32_t)((f - b.minHz) / (double)stepHz + 0.5) * stepHz;
  if (snapped > b.maxHz) snapped -= stepHz;
  fHz = snapped;
  tuneRadio();
  dirty |= D_FREQ | D_DIAL | D_INFO;
  markSave();
}
static const uint8_t SEEK_R[3] = {10, 15, 22}, SEEK_S[3] = {3, 6, 9};
static const char *SEEK_NAMES[3] = {"SENSITIVE", "NORMAL", "STRICT"};
static bool seekRead(uint8_t &r, uint8_t &s) {
  rx.getCurrentReceivedSignalQuality();
  r = rx.getCurrentRSSI(); s = rx.getCurrentSNR();
  return r >= SEEK_R[seekLvl] && s >= SEEK_S[seekLvl];
}
static void doSeekFm(bool up) {
  const Band &b = bands[bandIdx];
  const int64_t step = 100000;
  int64_t span = ((int64_t)b.maxHz - (int64_t)b.minHz) / step + 1;
  int64_t f = fHz, orig = fHz, found = -1;
  toast("SEEKING...", 20000);
  serviceMain();
  audioSweepMute(true);
  for (int64_t n = 0; n < span && found < 0; n++) {
    f += up ? step : -step;
    if (f > (int64_t)b.maxHz) f = b.minHz;
    if (f < (int64_t)b.minHz) f = b.minHz + ((b.maxHz - b.minHz) / step) * step;
    rx.setFrequency((uint16_t)(f / 10000));
    delay(45);
    uint8_t r, s;
    if (seekRead(r, s)) {                                          // usable signal: walk uphill to the strongest nearby channel
      int64_t best = f; uint8_t bestR = r;
      for (int k = 0; k < 4; k++) {
        int64_t nf = best + (up ? step : -step);
        if (nf < (int64_t)b.minHz || nf > (int64_t)b.maxHz) break;
        rx.setFrequency((uint16_t)(nf / 10000));
        delay(45);
        uint8_t r2, s2;
        bool ok2 = seekRead(r2, s2);
        if (ok2 && r2 > bestR) { best = nf; bestR = r2; } else break;
      }
      found = best;
    }
    if (digitalRead(PIN_ENC_SW) == LOW) break;                     // pressing the knob cancels
  }
  fHz = (uint32_t)(found >= 0 ? found : orig);
  tuneRadio();
  audioSweepMute(false);
  toastUntil = 0;
  if (found < 0) toast("NO SIGNAL FOUND", 1800);
  dirty |= D_FREQ | D_DIAL | D_INFO | D_METER;
  markSave();
}
static void seekScanStore() {                       // SEEK SCAN: walk the whole FM band and put every good station in a free preset
  if (mode != M_FM) { toast("SWITCH TO FM FIRST", 2200); return; }
  const Band &b = bands[bandIdx];
  const int64_t step = 100000;
  int n = (int)(((int64_t)b.maxHz - (int64_t)b.minHz) / step) + 1;
  if (n > 256) n = 256;
  static uint8_t sr[256];
  static bool sok[256];
  uint32_t orig = fHz;
  toast("SCANNING...", 60000);
  serviceMain();
  audioSweepMute(true);
  bool cancelled = false;
  for (int i = 0; i < n && !cancelled; i++) {
    rx.setFrequency((uint16_t)((b.minHz + (uint32_t)i * step) / 10000));
    delay(45);
    uint8_t r = 0, s = 0;
    sok[i] = seekRead(r, s);
    sr[i] = sok[i] ? r : 0;
    if (i % 12 == 0) {
      char m[28]; snprintf(m, sizeof m, "SCANNING %.1f MHZ", (b.minHz + (uint32_t)i * step) / 1e6);
      toast(m, 60000); serviceMain();
    }
    if (digitalRead(PIN_ENC_SW) == LOW) cancelled = true;
  }
  static bool pick[256];
  int cand = 0;
  for (int i = 0; i < n; i++) {                       // a station = the strongest channel of its neighbourhood
    pick[i] = false;
    if (!sok[i]) continue;
    if (i > 0 && sok[i - 1] && sr[i - 1] > sr[i]) continue;
    if (i + 1 < n && sok[i + 1] && sr[i + 1] >= sr[i]) continue;
    uint32_t hz = b.minHz + (uint32_t)i * step;
    bool have = false;
    for (int k = 0; k < MEM_SLOTS; k++) if (mems[k].used && mems[k].mode == M_FM && mems[k].fHz / 10000UL == hz / 10000UL) have = true;
    if (have) continue;
    pick[i] = true; cand++;
  }
  int freeSlots = 0;
  for (int k = 0; k < MEM_SLOTS; k++) if (!mems[k].used) freeSlots++;
  while (cand > freeSlots) {                          // more stations than free presets: drop the weakest
    int w = -1;
    for (int i = 0; i < n; i++) if (pick[i] && (w < 0 || sr[i] < sr[w])) w = i;
    if (w < 0) break;
    pick[w] = false; cand--;
  }
  int stored = 0;
  for (int i = 0; i < n; i++) {
    if (!pick[i]) continue;
    int slot = -1;
    for (int k = 0; k < MEM_SLOTS && slot < 0; k++) if (!mems[k].used) slot = k;
    if (slot < 0) break;
    mems[slot].fHz = b.minHz + (uint32_t)i * step; mems[slot].band = bandIdx; mems[slot].mode = M_FM; mems[slot].used = 1;
    stored++;
  }
  if (stored) saveMems();
  fHz = orig;
  tuneRadio();
  audioSweepMute(false);
  toastUntil = 0;
  char m[28];
  if (cancelled) snprintf(m, sizeof m, "CANCELLED - STORED %d", stored);
  else if (stored) snprintf(m, sizeof m, "STORED %d STATIONS", stored);
  else snprintf(m, sizeof m, freeSlots ? "NO NEW STATIONS" : "NO FREE PRESETS");
  toast(m, 3000);
  dirty |= D_FREQ | D_DIAL | D_INFO | D_METER;
}
static void doSeek(bool up) {
  if (mode == M_FM) { doSeekFm(up); return; }
  toast("SEEKING...", 6000);
  serviceMain();
  if (up) rx.seekStationUp(); else rx.seekStationDown();
  delay(40);
  uint16_t f = rx.getFrequency();
  fHz = (mode == M_FM) ? (uint32_t)f * 10000UL : (uint32_t)f * 1000UL;
  resetRds();
  toastUntil = 0;
  dirty |= D_FREQ | D_DIAL | D_INFO | D_METER;
  markSave();
}
static void seekOrFast(bool up) {
  if (canSeek()) doSeek(up);
  else tuneBy(up ? 10 : -10);
}
static void applyVolume() {
  batLoadEvent();
  rx.setVolume(chipVolume());
  dirty |= D_STATUS;
}
static void toggleMute() { muted = !muted; applyVolume(); }
static void changeVolume(int d) {
  int v = (int)vol + d;
  if (v < 0) v = 0;
  if (v > VOL_MAX) v = VOL_MAX;
  vol = (uint8_t)v;
  muted = false;
  applyVolume();
  markSave();
}
static void changeBandwidth(int d) {
  if (mode == M_FM) return;
  if (mode == M_AM) {
    int v = (int)amBwIdx + d; if (v < 0) v = 6; if (v > 6) v = 0;
    amBwIdx = (uint8_t)v;
    rx.setBandwidth(amBwIdx, 1);
  } else {
    int v = (int)ssbBwIdx + d; if (v < 0) v = 5; if (v > 5) v = 0;
    ssbBwIdx = (uint8_t)v;
#if SSB_ENABLED
    rx.setSSBConfig(ssbBwIdx, 1, 0, 1, 0, 1);
#endif
  }
  markSave();
}

// ---- RDS. The chip queues ~11 groups per second and each read returns ONE group, so drain the queue
//      often instead of reading once every 200 ms (which missed most groups, including the clock). ----
static void setPty(uint8_t v) {
  const char *n = (v < 32) ? PTY_NAMES[v] : "";
  if (strcmp(n, ptyStr) != 0) { strncpy(ptyStr, n, sizeof(ptyStr) - 1); ptyStr[sizeof(ptyStr) - 1] = 0; dirty |= D_INFO; }
}
static const char *TZ_STR[5]   = {"EST5EDT,M3.2.0,M11.1.0", "CST6CDT,M3.2.0,M11.1.0", "MST7MDT,M3.2.0,M11.1.0", "PST8PDT,M3.2.0,M11.1.0", "UTC0"};
static const char *TZ_NAMES[5] = {"EAST", "CENT", "MTN", "PAC", "UTC"};
static int clockMinutes() {                       // minutes since local midnight, or -1 when no clock is known
  if (timeSynced) {
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    return tmv.tm_hour * 60 + tmv.tm_min;
  }
  return -1;
}
static void pollSignal() {
  rx.getCurrentReceivedSignalQuality();
  uint8_t r = rx.getCurrentRSSI();
  uint8_t s = rx.getCurrentSNR();
  bool st = (mode == M_FM) && rx.getCurrentPilot();
  if (fmSnd == 2 && mode == M_FM) {                // AUTO MONO: weak signal -> mono (less hiss), strong again -> stereo; 3 s each way
    if (s < 7 || r < 14) { if (amLo < 255) amLo++; amHi = 0; }
    else if (s >= 11 && r >= 18) { if (amHi < 255) amHi++; amLo = 0; }
    else { amLo = 0; amHi = 0; }
    if (!autoMonoForced && amLo >= 15) { autoMonoForced = true; fmStereoCtl(rx, false, 0); }
    else if (autoMonoForced && amHi >= 15) { autoMonoForced = false; fmStereoCtl(rx, true, 0); }
  }
  rssiAvg += ((float)r - rssiAvg) * 0.4f;
  uint8_t shown = (uint8_t)(rssiAvg + 0.5f);
  if (shown != rssiShow || s != snrShow) { rssiShow = shown; snrShow = s; dirty |= D_METER; if (dialStyle == 1) dirty |= D_DIAL; }
  static uint8_t stUp = 0, stDn = 0;                              // the stereo flag must hold for a moment before it changes (no flicker)
  if (st) { if (stUp < 250) stUp++; stDn = 0; } else { if (stDn < 250) stDn++; stUp = 0; }
  if (st && stUp >= 3) st = true; else if (!st && stDn >= 8) st = false; else st = stereo;
  if (st != stereo) { stereo = st; dirty |= D_STATUS | D_INFO; }
}
static void cleanRds(char *dst, const char *src, size_t n) {   // radio text ends at a carriage return
  size_t i = 0;
  for (; i < n && src[i]; i++) {
    char c = src[i];
    if (c == 0x0D || c == 0x0A) break;
    dst[i] = (c >= 32 && c < 127) ? c : ' ';
  }
  dst[i] = 0;
  while (i > 0 && dst[i - 1] == ' ') dst[--i] = 0;
}
static int alnumCount(const char *t) { int n = 0; for (; *t; t++) if ((*t >= '0' && *t <= '9') || (*t >= 'A' && *t <= 'Z') || (*t >= 'a' && *t <= 'z')) n++; return n; }
template <typename T> static auto rdsPi(T &r, int) -> decltype(r.getRdsPI()) { return r.getRdsPI(); }
template <typename T> static uint16_t rdsPi(T &, ...) { return 0; }
template <typename T> static auto rdsPeek(T &r, int) -> decltype(r.getRdsStatus(0, 0, 1), uint8_t()) { r.getRdsStatus(0, 0, 1); return r.getNumRdsFifoUsed(); }   // look at the queue without taking a group
template <typename T> static uint8_t rdsPeek(T &, ...) { return 255; }                                                                                         // library cannot peek: old behaviour
static bool piToCall(uint16_t pi, char *out) {           // US RBDS: the PI code of a four-letter K/W call sign
  uint32_t n; char first;
  if (pi >= 0x1000 && pi <= 0x54A7) { first = 'K'; n = pi - 0x1000; }
  else if (pi >= 0x54A8 && pi <= 0x994F) { first = 'W'; n = pi - 0x54A8; }
  else return false;
  out[0] = first; out[1] = (char)('A' + n / 676); out[2] = (char)('A' + (n / 26) % 26); out[3] = (char)('A' + n % 26); out[4] = 0;
  return true;
}
static void pollRds() {
  if (mode != M_FM) return;
  {
    static uint32_t tRate = 0;
    if (millis() - tRate >= 2000) {
      uint16_t gps = rdsGrpCnt / 2;
      dgGps = gps; rdsGrpCnt = 0; tRate = millis();
      uint8_t q = (gps >= 7) ? 2 : (gps >= 3 ? 1 : 0);
      if (q != rdsQual) { rdsQual = q; if (rdsLock) dirty |= D_INFO; }
    }
  }
  for (uint8_t n = 0; n < 10; n++) {
    uint8_t fu = rdsPeek(rx, 0);
    if (fu == 0) break;                                      // nothing new waiting: never count the same group twice
    rx.getRdsStatus();
    if (fu == 255 && !rx.getRdsReceived()) break;            // (fallback) queue is empty
    uint32_t t = millis();
    dgSync = rx.getRdsSync() ? 1 : 0;
    if (dgSync) {
      rdsLastGroup = t;
      rdsGrpCnt++;
      dgPi = rdsPi(rx, 0); dgPty = rx.getRdsProgramType(); dgTypes[rx.getRdsGroupType() & 15]++; if (dgTot < 65000) dgTot++;
      if (t - tunedAt > 800) {
        { uint16_t pi = rdsPi(rx, 0);                        // station ID code: accept after 4 identical readings
          if (pi && pi == piCand) { if (piCnt < 250) piCnt++; } else { piCand = pi; piCnt = pi ? 1 : 0; }
          if (piCnt >= 4) { char cs[6]; if (piToCall(piCand, cs) && strcmp(cs, callSign)) { strcpy(callSign, cs); dirty |= D_INFO; } } }
        uint8_t pt = rx.getRdsProgramType();                 // genre: accept after 4 identical readings
        if (pt == ptyCand) { if (ptyCnt < 250) ptyCnt++; } else { ptyCand = pt; ptyCnt = 1; }
        if (ptyCnt >= 4) setPty(pt);
        uint8_t gt = rx.getRdsGroupType();
        if (gt == 0) {
          char *ps = rx.getRdsText0A();
          if (ps) {
            char raw[9], tmp[9]; cleanRds(raw, ps, 8);
            for (int i = 0; i < 8; i++) dgPs[i] = (ps[i] >= 32 && ps[i] < 127) ? ps[i] : '.';
            dgPs[8] = 0;
            static const uint8_t MINC[3] = {1, 2, 3};
            voteUpdate(vPS, raw, 8, MINC[rdsQ], tmp);
            int an = alnumCount(tmp);
            char oldPs[sizeof psName]; snprintf(oldPs, sizeof oldPs, "%s", psName);
            if (an >= 2 && stabAccept(stPS, tmp, (uint8_t)(an < 4 ? 6 : 1), psName, sizeof psName)) {
              if (strcmp(oldPs, psName)) {
                psSince = millis();                              // when the name last changed
                if (oldPs[0] && !dynPs) {                        // four changes within 20 s = a station that cycles its name
                  for (int i = 0; i < 3; i++) psChg[i] = psChg[i + 1];
                  psChg[3] = psSince;
                  if (psChg[0] && psSince - psChg[0] < 20000UL) { dynPs = true; labName[0] = 0; dynName[0] = 0; }
                }
              }
              dirty |= D_INFO;
            }
          }
        } else if (gt == 2) {
          char *rt = (rx.getRdsVersionCode() == 0) ? rx.getRdsText2A() : rx.getRdsText2B();
          if (rt) {
            char raw[65], tmp[65]; cleanRds(raw, rt, 64);
            for (int i = 0; i < 64; i++) dgRt[i] = (rt[i] >= 32 && rt[i] < 127) ? rt[i] : '.';
            dgRt[64] = 0;
            static const uint8_t MINC[3] = {1, 2, 3};
            voteUpdate(vRT, raw, 64, MINC[rdsQ], tmp, true);
            int na = alnumCount(tmp);
            if (na >= 3 && stabAccept(stRT, tmp, (uint8_t)(na >= alnumCount(rtText) ? 1 : 3), rtText, sizeof rtText)) dirty |= D_INFO;
          }
        }
      }
    }
    if (rx.getNumRdsFifoUsed() == 0) break;
  }
  if (dynPs) {
    if (psName[0] && psSince && millis() - psSince > 500 && alnumCount(psName) >= 3 && !strstr(dynName, psName)) {   // a word that stayed on for half a second joins the line
      size_t L = strlen(dynName), W = strlen(psName);
      while (W && psName[W - 1] == ' ') W--;
      int ov = 0;                                                                       // a name that scrolls through the 8 letters overlaps the previous word
      for (int k = (int)(W < L ? W : L); k >= 4 && !ov; k--) if (strncmp(dynName + L - k, psName, k) == 0) ov = k;
      if (L + (W - ov) + 2 < sizeof dynName) {
        if (L && !ov) dynName[L++] = ' ';
        memcpy(dynName + L, psName + ov, W - ov); dynName[L + W - ov] = 0;
        dirty |= D_INFO;
      }
    }
  } else if (psName[0] && psSince && millis() - psSince > 3000 && alnumCount(psName) >= 3 && strcmp(labName, psName)) {   // a name that stays put for 6 s is the station's name
    snprintf(labName, sizeof labName, "%s", psName);
    nameLearn(fHz, psName, false); namesDirty = true;
    dirty |= D_INFO;
  }
  bool lock = (rdsLastGroup != 0) && (millis() - rdsLastGroup < 3000);   // "RDS" stays lit unless nothing arrives for 3 s
  if (lock != rdsLock) { rdsLock = lock; dirty |= D_STATUS | D_INFO; }
}

// ================================================================ DRAWING HELPERS
static void txt(const char *s, int x, int y, uint8_t font, uint16_t fg, uint16_t bg, uint8_t datum, int pad = 0) {
  tft.setTextDatum(datum);
  tft.setTextColor(fg, bg);
  tft.setTextPadding(pad);
  tft.drawString(s, x, y, font);
  tft.setTextPadding(0);
}
static void drawKey(int x, int y, int w, int h, const char *label, const char *sub, bool active, bool enabled = true) {
  uint16_t face = active ? C_AMBER : C_KEY;
  uint16_t fg = active ? C_BG : (enabled ? C_CREAM : C_DIM);
  tft.fillRect(x, y, w, h, face);
  for (int i = 0; i < 2; i++) {
    tft.drawFastHLine(x + i, y + i, w - 2 * i, C_KEY_HI);
    tft.drawFastVLine(x + i, y + i, h - 2 * i, C_KEY_HI);
    tft.drawFastHLine(x + i, y + h - 1 - i, w - 2 * i, C_KEY_LO);
    tft.drawFastVLine(x + w - 1 - i, y + i, h - 2 * i, C_KEY_LO);
  }
  int cx = x + w / 2, cy = y + h / 2;
  if (sub && sub[0]) {
    txt(label, cx, cy - 7, 2, fg, face, MC_DATUM);
    txt(sub, cx, cy + 10, 1, active ? C_BG : C_AMBER, face, MC_DATUM);
  } else {
    txt(label, cx, cy, 2, fg, face, MC_DATUM);
  }
}
static void drawBatteryIcon(int x, int y) {
  bool low = (!charging && batP <= 15 && batV > 2.5f);
  uint16_t outline = low ? C_RED : C_CREAM;
  tft.drawRect(x, y, 24, 11, outline);
  tft.fillRect(x + 24, y + 3, 2, 5, outline);
  tft.fillRect(x + 1, y + 1, 22, 9, C_PANEL);
  if (low && batBlink) return;                          // low battery: flash an empty body
  uint16_t c = low ? C_RED : C_AMBER;
  for (int i = 0; i < 4; i++) {
    if (batP >= (uint8_t)(i * 25 + 8) || (low && i == 0)) tft.fillRect(x + 2 + i * 5, y + 2, 4, 7, c);
  }
}
static void drawBolt(int x, int y) {                    // little green lightning bolt inside the battery icon = charging
  tft.fillTriangle(x + 14, y + 1, x + 8, y + 6, x + 13, y + 6, C_GREEN);
  tft.fillTriangle(x + 11, y + 5, x + 17, y + 5, x + 10, y + 10, C_GREEN);
}
static void drawWifi(int x, int y) {                    // modern WiFi fan: a dot and three arcs, lit by signal strength
  tft.fillRect(x - 1, y - 1, 20, 17, C_PANEL);
  if (wifiLvl < 0) return;
  const int cx = x + 9, cy = y + 13;                    // the dot sits at the bottom centre
  for (int py = y; py <= cy; py++) {
    for (int px = x; px < x + 19; px++) {
      int dx = px - cx, dy = cy - py;
      int d2 = dx * dx + dy * dy;
      int ring = -1;                                    // 0 = dot, 1..3 = arcs from the inside out
      if (d2 <= 3) ring = 0;
      else if (dy > 0 && 100 * dx * dx < 133 * dy * dy) {          // inside a 98 degree wedge pointing up
        if (d2 >= 12 && d2 <= 30) ring = 1;
        else if (d2 >= 42 && d2 <= 72) ring = 2;
        else if (d2 >= 90 && d2 <= 132) ring = 3;
      }
      if (ring < 0) continue;
      bool lit = wifiLvl > 0 && ring < wifiLvl;         // level 1 = dot only ... level 4 = all three arcs
      tft.drawPixel(px, py, lit ? C_CREAM : C_AMBER_DK);
    }
  }
  if (wifiLvl == 0) { tft.drawLine(x + 1, y + 14, x + 17, y + 1, C_RED); tft.drawLine(x + 1, y + 15, x + 17, y + 2, C_RED); }   // red slash: not connected
}

// ================================================================ TICKERS (smooth scrolling text lines)
TFT_eSprite tickA = TFT_eSprite(&tft), tickB = TFT_eSprite(&tft);
static bool tickOk = false, tickAllowed = true;
static uint16_t tickAW = 200;
#define TICKA_H 26
#define TICKB_W 168
#define TICKB_H 16
static char tkAtxt[160] = "", tkBtxt[160] = "";
static int tkAw = 0, tkBw = 0, lastPtyW = -1;
static float tkAoff = 0, tkBoff = 0;
static uint16_t tkX = 6;                                 // left edge of the scrolling text (after the fixed call letters)
static uint32_t tkAhold = 0, tkBhold = 0, tkLast = 0;
static bool tkForce = true, toastShown = false, tkAScroll = false, tkBScroll = false;

static void tickCreate(uint16_t aw) {
  if (!tickAllowed) return;
  tickAW = aw;
  tickA.setColorDepth(16);
  tickB.setColorDepth(16);
  tickOk = (tickA.createSprite(tickAW, TICKA_H) != nullptr) && (tickB.createSprite(TICKB_W, TICKB_H) != nullptr);
  if (!tickOk) { tickA.deleteSprite(); tickB.deleteSprite(); }
  tkForce = true;
}
static void tickFree() { tickA.deleteSprite(); tickB.deleteSprite(); tickOk = false; }
static void tickDraw(TFT_eSprite &sp, int w, int h, const char *str, int tw, float off, uint8_t font, uint16_t fg, bool scroll) {
  sp.fillSprite(C_BG);
  sp.setTextDatum(ML_DATUM);
  sp.setTextColor(fg, C_BG);
  if (!scroll && tw <= w) { sp.drawString(str, 0, h / 2, font); return; }
  int per = (tw > w ? tw : w) + 48;                       // a short text still travels the whole width before it repeats
  int x = -(int)off;
  sp.drawString(str, x, h / 2, font);
  sp.drawString(str, x + per, h / 2, font);
}
// weather pictures: 1 sun, 2 moon, 3 partly cloudy, 4 cloud, 5 rain, 6 snow, 7 storm, 8 fog   (22 x 16 pixel box)
static void wxCloud(TFT_eSPI &g, int x, int y, uint16_t c) {
  g.fillCircle(x + 6, y + 9, 4, c); g.fillCircle(x + 12, y + 6, 5, c); g.fillCircle(x + 17, y + 9, 4, c);
  g.fillRect(x + 6, y + 9, 12, 5, c);
}
static void drawWeatherIcon(TFT_eSPI &g, int x, int y, uint8_t k, uint16_t bg) {
  const uint16_t SUN = nightColor(RGB565(255, 190, 0)), CLD = nightColor(RGB565(150, 158, 172)), RN = nightColor(RGB565(60, 140, 255)), SN = nightColor(RGB565(120, 170, 230)),
                 MN = nightColor(RGB565(224, 196, 80));
  switch (k) {
    case 1:
      g.fillCircle(x + 11, y + 8, 4, SUN);
      for (int a = 0; a < 8; a++) {
        static const int8_t dx[8] = {0, 5, 7, 5, 0, -5, -7, -5}, dy[8] = {-7, -5, 0, 5, 7, 5, 0, -5};
        g.drawLine(x + 11 + dx[a] * 6 / 7, y + 8 + dy[a] * 6 / 7, x + 11 + dx[a], y + 8 + dy[a], SUN);
      }
      break;
    case 2:
      g.fillCircle(x + 11, y + 8, 7, MN);
      g.fillCircle(x + 15, y + 6, 6, bg);
      break;
    case 3:
      g.fillCircle(x + 7, y + 5, 4, SUN);
      wxCloud(g, x + 1, y + 3, CLD);
      break;
    case 5: wxCloud(g, x, y, CLD); for (int i = 0; i < 3; i++) g.drawLine(x + 6 + i * 5, y + 13, x + 4 + i * 5, y + 16, RN); break;
    case 6: wxCloud(g, x, y, CLD); for (int i = 0; i < 3; i++) g.fillRect(x + 5 + i * 5, y + 13 + (i & 1) * 2, 2, 2, SN); break;
    case 7:
      wxCloud(g, x, y, CLD);
      g.fillTriangle(x + 12, y + 10, x + 8, y + 15, x + 11, y + 15, SUN);
      g.fillTriangle(x + 11, y + 13, x + 15, y + 13, x + 10, y + 16, SUN);
      break;
    case 8: for (int i = 0; i < 4; i++) g.drawFastHLine(x + 2 + (i & 1) * 3, y + 3 + i * 3, 15, CLD); break;
    default: wxCloud(g, x, y, CLD); break;
  }
}
static bool isDayNow() { int m = clockMinutes(); return m < 0 || (m >= 360 && m < 1140); }
static uint8_t wxKindFromCode(int c, bool day) {          // WMO weather codes
  if (c == 0 || c == 1) return day ? 1 : 2;
  if (c == 2) return day ? 3 : 4;
  if (c == 3) return 4;
  if (c == 45 || c == 48) return 8;
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return 5;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return 6;
  if (c >= 95) return 7;
  return 4;
}
static uint8_t wxKindFromText(String t, bool day) {      // wttr.in words
  t.toLowerCase();
  if (t.indexOf("thunder") >= 0) return 7;
  if (t.indexOf("snow") >= 0 || t.indexOf("sleet") >= 0 || t.indexOf("blizzard") >= 0 || t.indexOf("ice") >= 0) return 6;
  if (t.indexOf("rain") >= 0 || t.indexOf("drizzle") >= 0 || t.indexOf("shower") >= 0) return 5;
  if (t.indexOf("fog") >= 0 || t.indexOf("mist") >= 0 || t.indexOf("haze") >= 0) return 8;
  if (t.indexOf("partly") >= 0) return day ? 3 : 4;
  if (t.indexOf("cloud") >= 0 || t.indexOf("overcast") >= 0) return 4;
  if (t.indexOf("sunny") >= 0 || t.indexOf("clear") >= 0) return day ? 1 : 2;
  return 4;
}
static void drawClock() {
  if (toastUntil && millis() < toastUntil) return;        // a message owns the row for now
  char s[48] = "";
  int m = clockMinutes();
  if (m >= 0) {
    int h = m / 60, mi = m % 60, h12 = h % 12;
    if (h12 == 0) h12 = 12;
    snprintf(s, sizeof s, "%d:%02d %s", h12, mi, h >= 12 ? "PM" : "AM");
  }
  if (m < 0 && !wxValid) snprintf(s, sizeof s, "%s", !wifiSaved ? "NO WIFI SAVED" : (syShort[0] ? syShort : "NO CLOCK YET"));
  else if (!wxValid && syShort[0] && wifiSaved) { char e[22]; snprintf(e, sizeof e, "  %s", syShort); strncat(s, e, sizeof(s) - strlen(s) - 1); }
  if (wxValid) {
    int t = unitsF ? (int)lroundf(wxTempC * 9.0f / 5.0f + 32.0f) : (int)lroundf(wxTempC);
    char tb[12];
    snprintf(tb, sizeof tb, "%s%d%c", s[0] ? "  " : "", t, unitsF ? 'F' : 'C');
    strncat(s, tb, sizeof(s) - strlen(s) - 1);
  }
  tft.fillRect(288, 102, 32, 20, C_BG);
  if (wxValid) drawWeatherIcon(tft, 292, 104, wxKind, C_BG);                  // the picture sits right after the temperature
  txt(s, wxValid ? 288 : 314, 112, 2, C_AMBER, C_BG, MR_DATUM, 116);      // same colour as the genre text on every theme
}
static void tickerService(uint32_t now) {
  if (!uiReady || screen != SCR_MAIN) return;
  bool toastOn = (toastUntil != 0 && now < toastUntil);
  if (toastOn) {                                          // message: full-width static text on the lower line
    if (!toastShown) { toastShown = true; txt(toastMsg, 6, 112, 2, toastWarn ? C_RED : C_AMBER, C_BG, ML_DATUM, 308); }
  } else if (toastShown) {
    toastShown = false; tkForce = true; dirty |= D_CLOCK;
  }
  if (!tickOk) {                                          // fallback without sprites: static, clipped text
    if (tkForce) {
      tkForce = false;
      txt(tkAtxt, tkX, 89, 4, C_CREAM, C_BG, ML_DATUM, tickAW);
      if (!toastOn) txt(tkBtxt, 6, 112, 2, C_AMBER, C_BG, ML_DATUM, TICKB_W);
    }
    return;
  }
  if (!tkForce && (int32_t)(now - tkLast) < 40) return;
  tkLast = now;
  bool scrollA = tkAScroll || tkAw > (int)tickAW;
  bool scrollB = (tkBScroll || tkBw > TICKB_W) && !toastOn;
  int perA = (tkAw > (int)tickAW ? tkAw : (int)tickAW) + 48;
  int perB = (tkBw > TICKB_W ? tkBw : TICKB_W) + 48;
  bool need = tkForce;
  if (scrollA && now > tkAhold) { tkAoff += 2; if (tkAoff >= perA) { tkAoff = 0; tkAhold = now + 1200; } need = true; }
  if (scrollB && now > tkBhold) { tkBoff += 2; if (tkBoff >= perB) { tkBoff = 0; tkBhold = now + 1200; } need = true; }
  if (!need) return;
  tkForce = false;
  tickDraw(tickA, tickAW, TICKA_H, tkAtxt, tkAw, scrollA ? tkAoff : 0, 4, C_CREAM, scrollA);
  tickA.pushSprite(tkX, 76);
  if (!toastOn) {
    tickDraw(tickB, TICKB_W, TICKB_H, tkBtxt, tkBw, scrollB ? tkBoff : 0, 2, C_AMBER, scrollB);
    tickB.pushSprite(6, 104);
  }
}

// ================================================================ MAIN SCREEN
static void drawStatus() {
  const Band &b = bands[bandIdx];
  char s[16];
  txt(b.name, 6, 10, 2, C_AMBER, C_PANEL, ML_DATUM, 80);
  txt(mode == M_FM ? "" : MODE_NAMES[mode], 90, 10, 2, C_CREAM, C_PANEL, ML_DATUM, 30);
  txt((mode == M_FM && stereo) ? "ST" : "", 122, 10, 2, C_GREEN, C_PANEL, ML_DATUM, 20);
  txt((mode == M_FM && rdsLock) ? "RDS" : "", 144, 10, 2, C_GREEN, C_PANEL, ML_DATUM, 30);
  if (muted) snprintf(s, sizeof s, "MUTE");
  else snprintf(s, sizeof s, "VOL %u", vol);
  if (focusVol) txt(s, 178, 10, 2, C_BG, C_AMBER, ML_DATUM, 48);
  else txt(s, 178, 10, 2, muted ? C_RED : C_CREAM, C_PANEL, ML_DATUM, 48);
  snprintf(s, sizeof s, "%u%%", batP);                                   // battery percentage
  txt(s, 285, 10, 2, (!charging && batP <= 15 && batV > 2.5f) ? C_RED : C_CREAM, C_PANEL, MR_DATUM, 36);   // right next to the icon
  drawWifi(229, 3);                                                      // WiFi signal, left of the percentage
  drawBatteryIcon(288, 5);
  if (charging) drawBolt(288, 5);
}
static void drawFreq() {
  char f[16];
  fmtFreq(f, sizeof f, fHz, mode);
  txt(f, 244, 48, 7, C_AMBER, C_BG, MR_DATUM, 204);
  txt(mode == M_FM ? "MHz" : "kHz", 250, 62, 2, C_WHITE, C_BG, ML_DATUM, 30);       // white (dark on the light SHIBA theme)
  tft.fillRect(40, 74, 206, 2, focusVol ? C_BG : C_AMBER);        // focus bar under digits
}
struct SwStn { uint16_t khz; const char *n; };
static const SwStn SW_STN[] = {{2500, "WWV / WWVH TIME STATION"}, {3330, "CHU CANADA TIME STATION"}, {5000, "WWV / WWVH TIME STATION"}, {7850, "CHU CANADA TIME STATION"},
  {10000, "WWV / WWVH TIME STATION"}, {14670, "CHU CANADA TIME STATION"}, {15000, "WWV / WWVH TIME STATION"}, {20000, "WWV TIME STATION"}};
struct SwBand { uint16_t lo, hi; const char *n; };
static const SwBand SW_BANDS[] = {{2300, 2495, "120 M BROADCAST BAND"}, {3200, 3400, "90 M BROADCAST BAND"}, {3900, 4000, "75 M BROADCAST BAND"}, {4750, 5060, "60 M BROADCAST BAND"},
  {5900, 6200, "49 M BROADCAST BAND"}, {7200, 7450, "41 M BROADCAST BAND"}, {9400, 9900, "31 M BROADCAST BAND"}, {11600, 12100, "25 M BROADCAST BAND"},
  {13570, 13870, "22 M BROADCAST BAND"}, {15100, 15800, "19 M BROADCAST BAND"}, {17480, 17900, "16 M BROADCAST BAND"}, {18900, 19020, "15 M BROADCAST BAND"},
  {21450, 21850, "13 M BROADCAST BAND"}, {25670, 26100, "11 M BROADCAST BAND"}};
// ---- which shortwave bands are likely to be open right now (from the sun's height at your location) ----
static int sunState() {                               // 0 day, 1 dawn/dusk, 2 night
  time_t t = time(nullptr);
  if (t < 1700000000L || !wxLat[0] || !wxLon[0]) return isDayNow() ? 0 : 2;     // no location yet: plain day or night by the clock
  struct tm u; gmtime_r(&t, &u);
  float lat = atof(wxLat) * 0.0174533f, lon = atof(wxLon);
  float decl = -23.44f * cosf(6.28319f / 365.0f * (u.tm_yday + 11)) * 0.0174533f;
  float hr = (float)u.tm_hour + u.tm_min / 60.0f + lon / 15.0f - 12.0f;       // hours from local solar noon
  float sinEl = sinf(lat) * sinf(decl) + cosf(lat) * cosf(decl) * cosf(hr * 0.261799f);
  float el = asinf(sinEl) * 57.2958f;                                          // sun height in degrees
  return el > 6.0f ? 0 : (el > -6.0f ? 1 : 2);
}
static void swBestNow(uint32_t hz, char *out, size_t n) {   // text for the info line while tuned to shortwave ("" = not shortwave)
  out[0] = 0;
  if (hz < 2300000UL || hz > 30000000UL) return;
  int s = sunState();
  static const char *NAMES[3] = {"DAY", "DAWN/DUSK", "NIGHT"};
  static const char *BEST[3] = {"25 22 19 16 13 M", "41 31 25 22 19 M", "90 75 60 49 41 31 M"};
  static const uint32_t LO[3] = {11500000UL, 5800000UL, 2300000UL}, HI[3] = {26500000UL, 15900000UL, 9990000UL};   // frequencies that usually work in each state
  bool good = hz >= LO[s] && hz <= HI[s];
  snprintf(out, n, "%s  BEST %s  *  %s HERE", NAMES[s], BEST[s], good ? "GOOD" : "POOR");
}
static const char *swGuideName(uint32_t hz) {         // what is usually found on this shortwave frequency (nullptr = nothing to say)
  int32_t k = (int32_t)(hz / 1000UL);
  for (unsigned i = 0; i < sizeof(SW_STN) / sizeof(SW_STN[0]); i++) { int32_t d = k - (int32_t)SW_STN[i].khz; if (d >= -2 && d <= 2) return SW_STN[i].n; }
  for (unsigned i = 0; i < sizeof(SW_BANDS) / sizeof(SW_BANDS[0]); i++) if (k >= SW_BANDS[i].lo && k <= SW_BANDS[i].hi) return SW_BANDS[i].n;
  return nullptr;
}
static bool sameStart(const char *a, const char *b, int n) { for (int i = 0; i < n; i++) { if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false; if (!a[i]) return true; } return true; }
static char lastLab[12] = "";
static int lastLabW = -1;
static void drawInfo() {
  // right side of the upper line: the genre (program type); left side: call letters (or station name), fixed
  char lab[12] = "";
  if (mode == M_FM) snprintf(lab, sizeof lab, "%s", callSign[0] ? callSign : labName);
  int labW = lab[0] ? tft.textWidth(lab, 4) + 14 : 0;
  if (labW > 130) labW = 130;
  int ptyW = (mode == M_FM && ptyStr[0]) ? tft.textWidth(ptyStr, 2) : 0;
  uint16_t aw = (uint16_t)(308 - labW - (ptyW ? ptyW + 10 : 0));
  if (aw < 90) aw = 90;
  tkX = (uint16_t)(6 + labW);
  if (ptyW != lastPtyW || labW != lastLabW || strcmp(lab, lastLab)) { tft.fillRect(6, 76, 308, 26, C_BG); lastPtyW = ptyW; lastLabW = labW; snprintf(lastLab, sizeof lastLab, "%s", lab); if (tickOk) tkForce = true; }
  if (tickAllowed && (!tickOk || aw != tickAW)) { if (tickOk) tickFree(); tickCreate(aw); }
  if (!tickOk) tickAW = aw;
  if (ptyW) txt(ptyStr, 314, 89, 2, C_AMBER, C_BG, MR_DATUM);
  if (labW) txt(lab, 6, 89, 4, C_AMBER, C_BG, ML_DATUM, labW - 6);

  // upper line: station name followed by the radio text, scrolling across to the genre
  // lower line: genre, stereo/mono and station information (the clock/weather sits at its right end)
  char a[160], b[160];
  if (mode == M_FM) {
    const char *cty = cityFor(fHz);
    a[0] = 0;
    size_t LA = 0;
    auto addA = [&](const char *part) {
      if (!part || !part[0]) return;
      if (LA) LA += snprintf(a + LA, sizeof a - LA, "   *   ");
      LA += snprintf(a + LA, sizeof a - LA, "%s", part);
    };
    if (dynPs) addA(dynName);                                                                  // a cycling name scrolls as one line
    else if (callSign[0] && labName[0] && !sameStart(labName, callSign, 4)) addA(labName);        // the name goes in the scroll when the label holds the call letters
    addA(cty);
    addA(rtText);
    bool haveText = a[0] != 0;
    if (!haveText && !lab[0]) snprintf(a, sizeof a, "%s", rdsLock ? "WAITING FOR STATION NAME ..." : "NO RDS");
    haveText = a[0] != 0;
    tkAScroll = false;                                       // text that fits stays still; only text wider than the window scrolls
    b[0] = 0;
    size_t L = 0;
    auto add = [&](const char *part) {
      if (!part[0] || L >= sizeof(b) - 40) return;
      if (L) L += snprintf(b + L, sizeof b - L, "   *   ");
      L += snprintf(b + L, sizeof b - L, "%s", part);
    };
    add(ptyStr);
    add(stereo ? "STEREO" : "MONO");
    add(stInfo);
    if (rdsLock) add(rdsQual == 2 ? "RDS GOOD" : (rdsQual == 1 ? "RDS FAIR" : "RDS WEAK"));
    if (!rdsLock) add("NO RDS DATA YET");
    tkBScroll = true;
  } else {
    const char *swn = swGuide ? swGuideName(fHz) : nullptr;
    snprintf(a, sizeof a, "%s", swn ? swn : bands[bandIdx].name);
    if (swGuide) { char bn[72]; swBestNow(fHz, bn, sizeof bn); if (bn[0]) { size_t la = strlen(a); snprintf(a + la, sizeof a - la, "   *   %s", bn); } }   // the guide also tells which bands are open now
    char st[12]; fmtStep(st, sizeof st);
    if (mode == M_AM) snprintf(b, sizeof b, "AM   STEP %s   BW %s", st, AM_BW_NAMES[amBwIdx]);
    else snprintf(b, sizeof b, "%s   STEP %s   BW %s", MODE_NAMES[mode], st, SSB_BW_NAMES[ssbBwIdx]);
    tkAScroll = false;
    tkBScroll = false;
  }
  if (strcmp(a, tkAtxt) != 0) {
    bool same = tkAtxt[0] && strncmp(a, tkAtxt, 10) == 0;       // radio text growing / being corrected: keep the scroll position
    snprintf(tkAtxt, sizeof tkAtxt, "%s", a);
    if (!same) { tkAoff = 0; tkAhold = millis() + 1500; }
  }
  if (strcmp(b, tkBtxt) != 0) { snprintf(tkBtxt, sizeof tkBtxt, "%s", b); tkBoff = 0; tkBhold = millis() + 1500; }
  tkAw = tft.textWidth(tkAtxt, 4);
  tkBw = tft.textWidth(tkBtxt, 2);
  tkForce = true;
  drawClock();
}
// ================================================================ SHIBA PUPPY + MASK ARTWORK
static int pupX = 0, pupDir = 1;
static uint8_t pupFrame = 0;
static uint16_t pupPh = 0;
static uint16_t mix565(uint16_t a, uint16_t b, uint8_t t);
static void drawWalker(TFT_eSPI &g, int x, int y, bool right, int frame, int sc, int ph);
static void fxDrawDial(TFT_eSPI &g);
// A small shiba puppy (26 x 16 pixels at scale 1) with a two-frame run cycle. Used on the dial and on the boot screen.
static void drawPuppy(TFT_eSPI &g, int x, int y, bool right, int frame, int sc) {
  const int WD = 26;
  const uint16_t O = RGB565(226, 130, 44), D = RGB565(170, 84, 22), Cm = RGB565(252, 238, 208), K = RGB565(50, 30, 20), Pk = RGB565(230, 120, 120);
  int bob = (frame & 1) ? 0 : -sc;
  auto fx = [&](int dx) { return right ? x + dx * sc : x + (WD - 1 - dx) * sc; };
  auto rc = [&](int dx, int dy, int w, int h, uint16_t c, bool b) {
    g.fillRect(right ? x + dx * sc : x + (WD - dx - w) * sc, y + (b ? bob : 0) + dy * sc, w * sc, h * sc, c);
  };
  auto ci = [&](int dx, int dy, int r, uint16_t c) { g.fillCircle(fx(dx), y + bob + dy * sc, r * sc, c); };
  auto tr = [&](int ax, int ay, int bx, int by, int cx, int cy, uint16_t c) {
    g.fillTriangle(fx(ax), y + bob + ay * sc, fx(bx), y + bob + by * sc, fx(cx), y + bob + cy * sc, c);
  };
  // legs first (they stay on the ground), then body, tail, head
  if (frame & 1) { rc(6, 13, 2, 3, O, false); rc(8, 13, 2, 3, O, false); rc(16, 13, 2, 3, O, false); rc(18, 13, 2, 3, O, false); }
  else           { rc(4, 13, 2, 3, O, false); rc(9, 13, 2, 3, O, false); rc(15, 13, 2, 3, O, false); rc(20, 13, 2, 3, O, false); }
  rc(frame & 1 ? 6 : 4, 15, 2, 1, Cm, false); rc(frame & 1 ? 16 : 15, 15, 2, 1, Cm, false);                // white paws
  ci(3, 7, 3, O); rc(1, 3, 3, 5, O, true); rc(0, 2, 2, 2, Cm, true);                                         // curled tail with a white tip
  rc(2, 7, 18, 6, O, true); rc(4, 6, 14, 8, O, true);                                                         // body
  rc(5, 6, 12, 2, D, true); rc(7, 11, 10, 3, Cm, true);                                                       // darker back, cream belly
  ci(19, 6, 6, O); ci(21, 8, 3, Cm); rc(22, 6, 4, 4, Cm, true);                                               // head, cheek, snout
  tr(15, 0, 19, 0, 16, 5, O); tr(20, 0, 23, 2, 21, 5, O); tr(16, 1, 18, 1, 17, 4, D);                         // ears
  rc(20, 4, 2, 2, K, true); rc(25, 6, 1, 2, K, true);                                                         // eye, nose
  if (!(frame & 1)) rc(23, 10, 2, 1, Pk, true);                                                               // tongue while running
}
// A plain white hockey-style mask icon for the FRI 13 boot screen (generic shapes, not the film's artwork).
static void drawMaskK(TFT_eSPI &g, int cx, int cy, float k) {       // k = size factor (1.0 = 28 x 32 pixels)
  const uint16_t Wt = 0xFFFF, Gy = RGB565(150, 150, 145), K = RGB565(20, 20, 20);
  auto S = [&](float v) { int r = (int)lroundf(v * k); return r < 1 ? 1 : r; };
  int x = cx - S(14), y = cy - S(16);
  g.fillRoundRect(x, y, S(28), S(32), S(12), Wt);
  g.fillRect(x + S(6), y + S(28), S(16), S(4), Wt);
  g.fillRect(x + S(4), y + S(7), S(20), S(1.2f), Gy);
  g.fillRoundRect(x + S(5), y + S(10), S(7), S(4), S(2), K);
  g.fillRoundRect(x + S(16), y + S(10), S(7), S(4), S(2), K);
  g.fillRect(x + S(14), y + S(15), S(1.2f), S(7), Gy);
  for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) { g.fillRect(x + S(4 + c * 3), y + S(18 + r * 4), S(2), S(2), K); g.fillRect(x + S(19 + c * 3), y + S(18 + r * 4), S(2), S(2), K); }
  g.fillRect(x + S(26), y + S(6), S(1.2f), S(20), Gy);
}
static void fxStepDial();
static void puppyTick() {                           // advance the walking theme character (called ~10 times a second)
  fxStepDial();
  pupPh++;
  pupX += 3 * pupDir;
  if (pupX > 300 - 26) { pupX = 300 - 26; pupDir = -1; }
  if (pupX < 0) { pupX = 0; pupDir = 1; }
  pupFrame ^= 1;
}

// One little character per theme that walks back and forth (a box 26 x 16 units, each unit = sc pixels):
// AUTUMN leaf, SPRING flower, SUMMER sun, SUNSET sun over the sea, FRI 13 hockey mask, SHIBA puppy, DEFAULT little radio ...
static void drawWalker(TFT_eSPI &g, int x, int y, bool right, int frame, int sc, int ph) {
  int cx = x + 13 * sc;
  int bob = (frame & 1) ? 0 : -sc;
  switch (theme) {
    case 0: {                                              // AUTUMN: a maple leaf
      int ly = y + bob;
      uint16_t A = RGB565(236, 90, 20), B = RGB565(255, 150, 30), V = RGB565(255, 214, 110);
      for (int d = -1; d <= 1; d += 2) {
        g.fillTriangle(cx + d * 6 * sc, ly + 13 * sc, cx + d * 4 * sc, ly + 7 * sc, cx, ly + 11 * sc, RGB565(206, 56, 22));
        g.fillTriangle(cx + d * 8 * sc, ly + 5 * sc, cx, ly + 5 * sc, cx, ly + 12 * sc, A);
        g.fillTriangle(cx + d * 6 * sc, ly + 2 * sc, cx + d * 5 * sc, ly + 7 * sc, cx, ly + 7 * sc, A);
      }
      g.fillTriangle(cx, ly, cx - 3 * sc, ly + 7 * sc, cx + 3 * sc, ly + 7 * sc, B);
      g.fillRect(cx - sc / 2, ly + 5 * sc, sc, 10 * sc, V);
      break;
    }
    case 1: {                                              // SPRING: a flower nodding in the wind
      int fx = cx + ((frame & 1) ? sc : 0), fy = y + 5 * sc;
      uint16_t P = RGB565(255, 130, 184), G = RGB565(60, 170, 70);
      g.fillRect(cx, y + 8 * sc, sc, 8 * sc, G);
      g.fillTriangle(cx, y + 15 * sc, cx - 5 * sc, y + 10 * sc, cx - sc, y + 15 * sc, G);
      g.fillTriangle(cx + sc, y + 15 * sc, cx + 6 * sc, y + 10 * sc, cx + sc, y + 12 * sc, G);
      for (int k = 0; k < 5; k++) {
        float a = (k * 72 - 90) * 0.0174533f;
        g.fillCircle(fx + (int)lroundf(3.2f * sc * cosf(a)), fy + (int)lroundf(3.2f * sc * sinf(a)), 2 * sc, P);
      }
      g.fillCircle(fx, fy, (3 * sc + 1) / 2, RGB565(255, 214, 60));
      break;
    }
    case 9: {                                              // SUMMER: the sun with turning rays
      int sy = y + 8 * sc;
      uint16_t S = RGB565(255, 190, 40);
      for (int k = 0; k < 8; k++) {
        float a = (k * 45 + ph * 6) * 0.0174533f;
        for (int o = 0; o < sc; o++)
          g.drawLine(cx + o + (int)lroundf(5.4f * sc * cosf(a)), sy + (int)lroundf(5.4f * sc * sinf(a)),
                     cx + o + (int)lroundf(7.6f * sc * cosf(a)), sy + (int)lroundf(7.6f * sc * sinf(a)), S);
      }
      g.fillCircle(cx, sy, 4 * sc, S);
      g.fillCircle(cx, sy, 3 * sc, RGB565(255, 232, 110));
      break;
    }
    case 10: {                                             // SUNSET: the sun sinking into the sea
      int sea = y + 10 * sc;
      g.fillCircle(cx, y + 8 * sc, 7 * sc, RGB565(255, 120, 60));
      g.fillCircle(cx, y + 7 * sc, 5 * sc, RGB565(255, 200, 60));
      g.fillRect(cx - 8 * sc, sea, 17 * sc, 6 * sc, C_PANEL);
      for (int k = 0; k < 3; k++) {
        int w = (12 - 3 * k - ((ph + k) & 1) * 2) * sc;
        g.fillRect(cx - w / 2, sea + (1 + 2 * k) * sc, w, sc, RGB565(255, 150, 70));
      }
      break;
    }
    case 2: {                                              // HALLOWEEN: a flickering jack-o-lantern
      uint16_t O = RGB565(255, 128, 20), O2 = RGB565(206, 88, 8), glow = (ph & 1) ? RGB565(255, 236, 90) : RGB565(255, 196, 40);
      int by = y + bob;
      g.fillEllipse(cx, by + 9 * sc, 9 * sc, 6 * sc, O);
      int rw = sc > 1 ? sc / 2 : 1;
      g.fillRect(cx - 4 * sc, by + 5 * sc, rw, 8 * sc, O2);
      g.fillRect(cx + 4 * sc, by + 5 * sc, rw, 8 * sc, O2);
      g.fillRect(cx - sc, by + 1 * sc, 2 * sc, 3 * sc, RGB565(70, 170, 50));
      g.fillTriangle(cx - 5 * sc, by + 10 * sc, cx - 2 * sc, by + 10 * sc, cx - 7 * sc / 2, by + 7 * sc, glow);
      g.fillTriangle(cx + 2 * sc, by + 10 * sc, cx + 5 * sc, by + 10 * sc, cx + 7 * sc / 2, by + 7 * sc, glow);
      g.fillRect(cx - 5 * sc, by + 12 * sc, 10 * sc, 2 * sc, glow);
      g.fillRect(cx - 2 * sc, by + 12 * sc, sc, sc, O);
      g.fillRect(cx + sc, by + 13 * sc, sc, sc, O);
      break;
    }
    case 3: {
      float k = sc / 2.0f;
      drawMaskK(g, cx, y + 8 * sc + bob, k);
      int mx = cx - (int)lroundf(14 * k) + (int)lroundf(5 * k), my = y + 8 * sc + bob - (int)lroundf(16 * k) + (int)lroundf(14 * k);
      int dl = 1 + (ph % 8) * sc / 2;
      g.fillRect(mx, my, sc > 1 ? 2 : 1, dl, C_RED);
      g.fillCircle(mx, my + dl, sc > 1 ? 2 : 1, C_RED);
      break;
    }
    case 5: {                                              // HOLIDAYS: a turkey in a Santa hat, its tail bursting like fireworks
      const uint16_t R = RGB565(220, 36, 44), G = RGB565(34, 160, 72), Y = RGB565(255, 200, 50), U = RGB565(70, 150, 255),
                     B = RGB565(136, 72, 32), B2 = RGB565(196, 124, 62), N = RGB565(255, 160, 30), Wt = 0xFFFF;
      const uint16_t F[5] = {R, G, Y, R, G};
      int ty = y + 10 * sc;
      for (int k = 0; k < 5; k++)
        for (int d = -1; d <= 1; d += 2) {
          float a = (100 - k * 21) * 0.0174533f, sn = sinf(a) * d, cs = cosf(a), px = cs, py = -sn;
          auto X = [&](float r2, float o) { return cx + (int)lroundf((r2 * sn + o * px) * sc); };
          auto Yy = [&](float r2, float o) { return ty - (int)lroundf((r2 * cs + o * py) * sc); };
          g.fillTriangle(X(2, 0), Yy(2, 0), X(6.6f, -1.3f), Yy(6.6f, -1.3f), X(6.6f, 1.3f), Yy(6.6f, 1.3f), F[k]);
          g.fillTriangle(X(8.4f, 0), Yy(8.4f, 0), X(6.6f, -1.3f), Yy(6.6f, -1.3f), X(6.6f, 1.3f), Yy(6.6f, 1.3f), F[k]);
          if (((ph + k) % 3) == 0) g.fillCircle(X(9.6f, 0), Yy(9.6f, 0), sc / 2, (k & 1) ? U : Y);          // sparks
        }
      g.fillRect(cx - 2 * sc, y + 14 * sc, sc, (frame & 1) ? 2 * sc : sc, N);
      g.fillRect(cx + sc, y + 14 * sc, sc, (frame & 1) ? sc : 2 * sc, N);
      g.fillEllipse(cx, y + 11 * sc, 4 * sc, 4 * sc, B);
      g.fillEllipse(cx, y + 12 * sc, 2 * sc, 5 * sc / 2, B2);
      g.fillCircle(cx, y + 6 * sc, 2 * sc, B);
      int e = sc > 1 ? sc / 2 : 1;
      g.fillRect(cx - sc - e / 2, y + 5 * sc, sc, sc, Wt); g.fillRect(cx + e / 2 + (sc > 1 ? 0 : 1), y + 5 * sc, sc, sc, Wt);
      g.fillRect(cx - sc + e / 2, y + 5 * sc + e / 2, e, e, 0); g.fillRect(cx + e / 2 + (sc > 1 ? 0 : 1), y + 5 * sc + e / 2, e, e, 0);
      g.fillTriangle(cx - sc, y + 6 * sc + e, cx + sc, y + 6 * sc + e, cx, y + 8 * sc, N);
      g.fillTriangle(cx, y + sc, cx - 2 * sc - e, y + 4 * sc, cx + 2 * sc + e, y + 4 * sc, R);
      g.fillRect(cx - 5 * sc / 2, y + 4 * sc - e, 5 * sc + 1, sc, Wt);
      g.fillCircle(cx, y + sc, e, Wt);
      break;
    }
    case 6: {                                              // NEON: dancing equalizer bars
      for (int i = 0; i < 5; i++) {
        int h = (3 + (int)(11.0f * (0.5f + 0.5f * sinf(ph * 0.9f + i * 1.4f)))) * sc;
        g.fillRect(x + 3 * sc + i * 4 * sc, y + 16 * sc - h, 3 * sc, h, (i & 1) ? C_BRASS : C_AMBER);
      }
      break;
    }
    case 7: {                                              // WINTER: a turning snowflake
      int cy2 = y + 8 * sc;
      for (int k = 0; k < 6; k++) {
        float a = (k * 60 + ph * 12) * 0.0174533f;
        int ex = cx + (int)lroundf(7.5f * sc * cosf(a)), ey = cy2 + (int)lroundf(7.5f * sc * sinf(a));
        g.drawLine(cx, cy2, ex, ey, C_AMBER);
        if (sc > 1) g.drawLine(cx + 1, cy2, ex + 1, ey, C_AMBER);
        int mx = cx + (int)lroundf(4.5f * sc * cosf(a)), my = cy2 + (int)lroundf(4.5f * sc * sinf(a));
        float a1 = a + 0.9f, a2 = a - 0.9f;
        g.drawLine(mx, my, mx + (int)lroundf(2.5f * sc * cosf(a1)), my + (int)lroundf(2.5f * sc * sinf(a1)), C_AMBER);
        g.drawLine(mx, my, mx + (int)lroundf(2.5f * sc * cosf(a2)), my + (int)lroundf(2.5f * sc * sinf(a2)), C_AMBER);
      }
      g.fillCircle(cx, cy2, sc, C_CREAM);
      break;
    }
    case 11: case 12:                                      // the night themes too, in their own colour
    case 8: {                                              // DEFAULT: a little radio with waves from its antenna
      int ry = y + 6 * sc;
      g.fillRect(cx + 4 * sc, y + 2 * sc, sc, 5 * sc, C_CREAM);
      g.fillRoundRect(cx - 7 * sc, ry, 14 * sc, 10 * sc, sc, C_BRASS);
      g.fillCircle(cx - 3 * sc, ry + 5 * sc, 3 * sc, C_BG);
      g.fillRect(cx + 2 * sc, ry + 2 * sc, 4 * sc, 2 * sc, C_CREAM);
      g.fillRect(cx + 2 * sc, ry + 6 * sc, 4 * sc, sc, C_BG);
      g.fillCircle(cx + 4 * sc + sc / 2, y + 2 * sc, sc > 1 ? sc / 2 : 1, C_CREAM);
      int r = (ph % 3) + 1;                                // the waves grow and start again
      for (int k = 1; k <= r; k++) {
        g.drawFastVLine(cx + (5 + 2 * k) * sc, y + (2 - k + 1) * sc, 2 * k * sc - sc, C_AMBER);
        g.drawFastVLine(cx + (4 - 2 * k) * sc, y + (2 - k + 1) * sc, 2 * k * sc - sc, C_AMBER);
      }
      break;
    }
    default: drawPuppy(g, x, y, right, frame, sc); break;
  }
}

// ---- falling things per theme: snow and confetti (HOLIDAYS), snow (WINTER), blood drops (FRI 13), bones (SHIBA), little pumpkins (HALLOWEEN),
//      leaves (AUTUMN), petals (SPRING), rising sparks (SUMMER), sparkles (NEON, SUNSET). Drawn over the dial window and over the whole screensaver.
struct Fx { int16_t x, y; uint8_t v, sz, ph; };
static Fx fxD[6], fxS[16];
static bool fxOk = false;
static uint32_t fxSeed = 0x2545F491UL;
static uint32_t fxRnd() { fxSeed ^= fxSeed << 13; fxSeed ^= fxSeed >> 17; fxSeed ^= fxSeed << 5; return fxSeed; }
static void fxSpawn(Fx &p, int W, int H, bool anyY, int vmin, int vmax) {
  p.x = (int16_t)(fxRnd() % (uint32_t)W);
  p.y = anyY ? (int16_t)(fxRnd() % (uint32_t)H) : (int16_t)(theme == 9 ? H + 6 : -8);
  p.v = (uint8_t)(vmin + (int)(fxRnd() % (uint32_t)(vmax - vmin + 1)));
  p.sz = (uint8_t)(fxRnd() % 2);
  p.ph = (uint8_t)(fxRnd() % 64);
}
static void fxMove(Fx &p, int W, int H, int vmin, int vmax) {
  p.ph++;
  bool up = (theme == 9);
  p.y = (int16_t)(p.y + (up ? -(int)p.v : (int)p.v));
  if (theme <= 2 || (theme >= 5 && theme <= 7)) p.x = (int16_t)(p.x + (int)lroundf(1.6f * sinf(p.ph * 0.25f)));
  if (p.x < -6) p.x = (int16_t)(W + 5);
  if (p.x > W + 6) p.x = -5;
  if ((!up && p.y > H + 8) || (up && p.y < -8)) fxSpawn(p, W, H, false, vmin, vmax);
}
static void fxInit() {
  for (int i = 0; i < 6; i++) fxSpawn(fxD[i], 300, 42, true, 1, 3);
  for (int i = 0; i < 16; i++) fxSpawn(fxS[i], 320, 240, true, 2, 4);
  fxOk = true;
}
static void fxDrawOne(TFT_eSPI &g, const Fx &p) {
  int x = p.x, y = p.y;
  switch (theme) {
    case 0: {                                                          // AUTUMN: leaves
      uint16_t c = p.sz ? RGB565(236, 90, 20) : RGB565(255, 160, 40);
      if ((p.ph >> 3) & 1) { g.fillTriangle(x - 4, y, x, y - 3, x, y + 3, c); g.fillTriangle(x + 3, y, x, y - 3, x, y + 3, c); }
      else { g.fillTriangle(x, y - 4, x - 2, y, x + 2, y, c); g.fillTriangle(x, y + 3, x - 2, y, x + 2, y, c); }
      break;
    }
    case 1: {                                                          // SPRING: petals
      uint16_t c = p.sz ? RGB565(255, 130, 184) : RGB565(255, 190, 216);
      if ((p.ph >> 3) & 1) g.fillEllipse(x, y, 3, 1, c); else g.fillEllipse(x, y, 1, 3, c);
      break;
    }
    case 9: g.fillRect(x, y, 2, 2, (p.ph & 4) ? RGB565(255, 214, 60) : RGB565(255, 160, 40)); break;   // SUMMER: sparks of light, rising
    case 2: {
      g.fillCircle(x, y, 3, RGB565(255, 128, 20)); g.drawPixel(x, y - 4, RGB565(90, 200, 60));
      g.drawPixel(x - 1, y - 1, RGB565(60, 20, 0)); g.drawPixel(x + 1, y - 1, RGB565(60, 20, 0)); g.drawPixel(x, y + 1, RGB565(60, 20, 0));
      break;
    }
    case 3: g.fillCircle(x, y + 2, 2, C_RED); g.fillTriangle(x, y - 3, x - 2, y + 1, x + 2, y + 1, C_RED); break;
    case 4: {
      uint16_t K = RGB565(196, 128, 60);
      if ((p.ph >> 3) & 1) { g.fillRect(x - 1, y - 3, 3, 7, K); g.fillCircle(x - 1, y - 4, 2, K); g.fillCircle(x + 1, y - 4, 2, K); g.fillCircle(x - 1, y + 4, 2, K); g.fillCircle(x + 1, y + 4, 2, K); }
      else { g.fillRect(x - 3, y - 1, 7, 3, K); g.fillCircle(x - 4, y - 1, 2, K); g.fillCircle(x - 4, y + 1, 2, K); g.fillCircle(x + 4, y - 1, 2, K); g.fillCircle(x + 4, y + 1, 2, K); }
      break;
    }
    case 10:
    case 6: { uint16_t c = (p.ph & 1) ? C_BRASS : C_AMBER; g.drawFastHLine(x - 2, y, 5, c); g.drawFastVLine(x, y - 2, 5, c); g.drawPixel(x, y, C_CREAM); break; }
    case 11: case 12:
    case 8: break;                                                     // DEFAULT and the night themes: nothing falls, a calm screen
    default: {                                                         // 5 HOLIDAYS, 7 WINTER: snowflake
      if (theme == 5 && (p.sz & 1)) {                                  // HOLIDAYS: every other one is confetti
        static const uint16_t CF[4] = {RGB565(255, 200, 50), RGB565(230, 50, 60), RGB565(50, 190, 90), RGB565(80, 160, 255)};
        if ((p.ph >> 2) & 1) g.fillRect(x - 1, y - 2, 2, 5, CF[(p.v + (x >> 6)) & 3]); else g.fillRect(x - 2, y, 5, 2, CF[(p.v + (x >> 6)) & 3]);
        break;
      }
      uint16_t c = (theme == 5) ? (uint16_t)0xFFFF : C_CREAM;
      int r = p.sz ? 3 : 2;
      g.drawFastHLine(x - r, y, 2 * r + 1, c); g.drawFastVLine(x, y - r, 2 * r + 1, c);
      g.drawLine(x - r + 1, y - r + 1, x + r - 1, y + r - 1, c); g.drawLine(x - r + 1, y + r - 1, x + r - 1, y - r + 1, c);
      break;
    }
  }
}
static void fxStepDial() { if (!fxOk) fxInit(); for (int i = 0; i < 6; i++) fxMove(fxD[i], 300, 42, 1, 3); }
static void fxDrawDial(TFT_eSPI &g) {
  if (dialStyle >= 2) return;
  if (!fxOk) fxInit();
  for (int i = 0; i < 6; i++) fxDrawOne(g, fxD[i]);
}
static void fxSaverTick() {                                         // whole-screen version for the screensaver (the clock picture is pushed over it afterwards)
  if (!fxOk) fxInit();
  for (int i = 0; i < 16; i++) tft.fillRect(fxS[i].x - 6, fxS[i].y - 6, 13, 13, C_BG);
  for (int i = 0; i < 16; i++) fxMove(fxS[i], 320, 240, 2, 4);
  for (int i = 0; i < 16; i++) fxDrawOne(tft, fxS[i]);
}

// ---- background band scan for the graph dial (the audio is muted while it runs) ----
static bool bgActive = false;
static uint16_t bgIdx = 0, bgN = 1;
static uint32_t bgMin = 0, bgStepHz = 1000, bgF0 = 0, bgNext = 6000;
static uint8_t bgBand = 0, bgMode = 0;

// ================================================================ GRAPH DIAL
// Draws the most recent SCOPE sweep of this band as a graph (blood drips on the FRI 13 theme),
// with the tuned frequency and the live signal level on top.
static uint8_t  anRow[300];
static uint16_t anN = 0;
static uint32_t anMin = 0, anStep = 1;
static uint8_t  anBand = 255;
static bool     anFm = false, anValid = false;
static uint8_t anValue(uint32_t hz) {
  if (anN == 0) return 0;
  int32_t i = (hz <= anMin) ? 0 : (int32_t)((hz - anMin + anStep / 2) / anStep);
  if (i < 0) i = 0;
  if (i >= (int32_t)anN) i = anN - 1;
  return anRow[i];
}
static void drawGraphDial() {
  const Band &b = bands[bandIdx];
  const int W = 300, H = 42, PLOT = H - 10;
  bool blood = (theme == 3);
  bool have = anValid && anBand == bandIdx && anFm == (mode == M_FM);
  double span = (double)(b.maxHz - b.minHz);
  dialSpr.fillSprite(C_BG);
  if (blood) {
    dialSpr.fillRect(0, 0, W, 3, C_BRASS);                              // blood pool along the top
    for (int x = 1; x < W - 2; x += 4) {
      uint32_t hz = b.minHz + (uint32_t)((double)x / (W - 1) * span);
      int v = have ? anValue(hz) : 0;
      int h = 3 + (v * (PLOT - 8)) / 63;                                 // length of the drip
      if (h > 3) {
        dialSpr.fillRect(x, 3, 2, h - 3, C_BRASS);
        dialSpr.fillRect(x, 3 + (h - 3) / 2, 2, (h - 3) - (h - 3) / 2, C_RED);
      }
      if (v > 4) { dialSpr.fillCircle(x + 1, h + 1, 2, C_RED); dialSpr.drawPixel(x, h, C_CREAM); }   // the drop with a highlight
    }
  } else {
    for (int gx = 0; gx < W; gx += 30) dialSpr.drawFastVLine(gx, 0, PLOT, C_AMBER_DK);                // graticule
    for (int gy = 0; gy <= PLOT; gy += PLOT / 4) for (int gx = 0; gx < W; gx += 3) dialSpr.drawPixel(gx, gy, C_AMBER_DK);
    for (int x = 0; x < W - 1; x += 3) {
      uint32_t hz = b.minHz + (uint32_t)((double)x / (W - 1) * span);
      int v = have ? anValue(hz) : 0;
      int h = (v * (PLOT - 2)) / 63;
      if (h < 1 && have) h = 1;
      int top = (PLOT - 2) * 3 / 4;
      dialSpr.fillRect(x, PLOT - h, 2, h > top ? top : h, C_AMBER);
      if (h > top) dialSpr.fillRect(x, PLOT - h, 2, h - top, C_RED);
    }
  }
  int mx = (int)lround(((double)fHz - b.minHz) / span * (W - 1));
  if (mx < 1) mx = 1;
  if (mx > W - 3) mx = W - 3;
  int liveH = (rssiShow * (PLOT - 2)) / 63;
  if (blood) {
    dialSpr.drawFastVLine(mx, 0, PLOT, C_AMBER);
    dialSpr.fillRect(mx - 1, 3, 3, liveH + 2, C_AMBER);
  } else {
    dialSpr.drawFastVLine(mx, 0, PLOT, C_RED);
    dialSpr.fillRect(mx - 1, PLOT - liveH, 3, liveH, C_CREAM);
  }
  for (uint8_t i = 0; i < MEM_SLOTS; i++) {                            // preset ticks
    if (!mems[i].used || (mems[i].mode == M_FM) != (mode == M_FM)) continue;
    uint32_t mf = mems[i].fHz;
    if (mf < b.minHz || mf > b.maxHz) continue;
    int px = (int)lround(((double)mf - b.minHz) / span * (W - 1));
    dialSpr.drawFastVLine(px, PLOT - 4, 4, C_CREAM);
  }
  if (bgActive) {                                                      // moving cursor while a scan runs
    int sx = (int)lround(((double)(bgMin + (uint32_t)bgIdx * bgStepHz) - b.minHz) / span * (W - 1));
    dialSpr.drawFastVLine(sx < 0 ? 0 : (sx > W - 1 ? W - 1 : sx), 0, PLOT, C_CREAM);
    dialSpr.setTextColor(C_CREAM, C_BG);
    dialSpr.setTextDatum(TL_DATUM);
    dialSpr.drawString("SCANNING", 2, 1, 1);
  }
  char la[12], lb[12];
  scopeAxis(la, sizeof la, b.minHz);
  scopeAxis(lb, sizeof lb, b.maxHz);
  dialSpr.setTextColor(C_DIM, C_BG);
  dialSpr.setTextDatum(TL_DATUM);
  dialSpr.drawString(la, 2, PLOT + 1, 1);
  dialSpr.setTextDatum(TR_DATUM);
  dialSpr.drawString(lb, W - 2, PLOT + 1, 1);
  fxDrawDial(dialSpr);
  drawWalker(dialSpr, pupX, H - 17, pupDir > 0, pupFrame, 1, pupPh);
  dialSpr.pushSprite(10, 128);
}
// ================================================================ SMALL HELPERS
static uint16_t mix565(uint16_t a, uint16_t b, uint8_t t) {      // blend a towards b: t = 0 gives a, 255 gives b
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31, br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  int r = ar + (br - ar) * t / 255, g = ag + (bg - ag) * t / 255, bl = ab + (bb - ab) * t / 255;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}
static uint8_t trR[300], trS[300];
static uint16_t trN = 0;
static void trendPush() {                                   // one point every 250 ms = the last 75 seconds
  memmove(trR, trR + 1, 299); memmove(trS, trS + 1, 299);
  trR[299] = rssiShow; trS[299] = snrShow;
  if (trN < 300) trN++;
}
static void trendDraw() {                                   // signal strength (filled, amber) and signal quality (line, green) over time
  const int W = 300;
  dialSpr.fillSprite(C_BG);
  for (int y = 11; y < 42; y += 10) dialSpr.drawFastHLine(0, y, W, mix565(C_BG, C_DIM, 70));
  int py = 41, qy = 41;
  for (int x = 300 - (int)trN; x < W; x++) {
    int r = trR[x]; if (r > 60) r = 60;
    int s = trS[x]; if (s > 30) s = 30;
    int ry = 41 - r * 30 / 60, sy = 41 - s * 30 / 30;
    dialSpr.drawFastVLine(x, ry, 42 - ry, mix565(C_AMBER, C_BG, 200));
    if (x > 300 - (int)trN) { dialSpr.drawLine(x - 1, py, x, ry, C_AMBER); dialSpr.drawLine(x - 1, qy, x, sy, C_GREEN); }
    py = ry; qy = sy;
  }
  char t[40];
  snprintf(t, sizeof t, "SIGNAL %u dBuV   QUALITY %u dB", (unsigned)rssiShow, (unsigned)snrShow);
  dialSpr.setTextDatum(TL_DATUM);
  dialSpr.setTextColor(C_WHITE, C_BG);
  dialSpr.drawString(t, 3, 1, 1);
  dialSpr.pushSprite(10, 128);
}
static void drawDial() {
  if (!dialOk) return;
  if (dialStyle >= 2) { trendDraw(); return; }
  if (dialStyle == 1) { drawGraphDial(); return; }
  const Band &b = bands[bandIdx];
  const int W = 300, H = 42;
  dialSpr.fillSprite(C_DIAL);
  dialSpr.fillRect(0, 0, W, 3, C_DIAL_SH);
  dialSpr.fillRect(0, H - 3, W, 3, C_DIAL_SH);
  double minK = b.minHz / 1000.0, maxK = b.maxHz / 1000.0, span = maxK - minK;
  static const uint32_t NICE[] = {5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000};
  uint32_t major = NICE[10];
  for (uint8_t i = 0; i < 11; i++) if (span / NICE[i] <= 8.0) { major = NICE[i]; break; }
  double minor = major / 5.0;
  long k0 = (long)ceil(minK / minor - 1e-9), k1 = (long)floor(maxK / minor + 1e-9);
  dialSpr.setTextDatum(TC_DATUM);
  dialSpr.setTextColor(C_INK, C_DIAL);
  for (long k = k0; k <= k1; k++) {
    double f = k * minor;
    int x = (int)lround((f - minK) / span * (W - 1));
    bool isMajor = (k % 5 == 0);
    dialSpr.drawFastVLine(x, 5, isMajor ? 14 : 7, C_INK);
    if (isMajor) {
      char lb[12];
      if (major >= 1000 && (major % 1000) == 0) snprintf(lb, sizeof lb, "%ld", lround(f / 1000.0));
      else if (major >= 1000) snprintf(lb, sizeof lb, "%.1f", f / 1000.0);
      else snprintf(lb, sizeof lb, "%ld", lround(f));
      int hw = (int)strlen(lb) * 3 + 2;
      int xl = x; if (xl < hw) xl = hw; if (xl > W - hw) xl = W - hw;
      dialSpr.drawString(lb, xl, 21, 1);
    }
  }
  dialSpr.setTextDatum(BR_DATUM);
  dialSpr.drawString((major >= 1000 && (major % 1000) == 0) ? "MHz" : "kHz", W - 3, H - 3, 1);
  // markers for stored presets that fall inside this band
  for (uint8_t i = 0; i < MEM_SLOTS; i++) {
    if (!mems[i].used) continue;
    if ((mems[i].mode == M_FM) != (mode == M_FM)) continue;
    uint32_t mf = mems[i].fHz;
    if (mf < b.minHz || mf > b.maxHz) continue;
    int mx = (int)lround(((mf / 1000.0) - minK) / span * (W - 1));
    dialSpr.fillTriangle(mx - 3, H - 3, mx + 3, H - 3, mx, H - 10, C_INK);
  }
  // needle
  double fk = fHz / 1000.0;
  int nx = (int)lround((fk - minK) / span * (W - 1));
  if (nx < 1) nx = 1;
  if (nx > W - 3) nx = W - 3;
  dialSpr.fillRect(nx, 0, 2, H, C_RED);
  dialSpr.fillTriangle(nx - 4, 0, nx + 5, 0, nx, 7, C_RED);
  fxDrawDial(dialSpr);
  drawWalker(dialSpr, pupX, H - 17, pupDir > 0, pupFrame, 1, pupPh);        // the running shiba puppy
  dialSpr.pushSprite(10, 128);
}
static void drawMeter() {
  int lit = (rssiShow > 60 ? 60 : rssiShow) / 3;
  for (int i = 0; i < 20; i++) {
    uint16_t c = (i < lit) ? (i < 14 ? C_AMBER : C_RED) : C_AMBER_DK;
    tft.fillRect(26 + i * 10, 178, 8, 12, c);
  }
  char s[24];
  snprintf(s, sizeof s, "%udBuV %udB", rssiShow, snrShow);
  txt(s, 232, 184, 1, C_AMBER, C_BG, ML_DATUM, 86);
}
static void drawButtons() {
  char st[12];
  fmtStep(st, sizeof st);
  drawKey(2,   196, 60, 40, "BAND", bands[bandIdx].name, false);
  drawKey(66,  196, 60, 40, "MODE", MODE_NAMES[mode], false);
  drawKey(130, 196, 60, 40, "STEP", st, false);
  drawKey(194, 196, 60, 40, "MEM", nullptr, false);
  drawKey(258, 196, 60, 40, "MENU", nullptr, false);
  bool sk = canSeek();
  drawKey(2,   26, 34, 48, "<<", sk ? "SEEK" : "FAST", false);
  drawKey(284, 26, 34, 48, ">>", sk ? "SEEK" : "FAST", false);
}
static void drawMainStatic() {
  tft.fillScreen(C_BG);
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  tft.fillRect(6, 124, 308, 50, C_BRASS);
  tft.fillRect(8, 126, 304, 46, C_KEY_LO);
  txt("S", 12, 184, 2, C_CREAM, C_BG, ML_DATUM);
  lastPtyW = -1;
  tkForce = true;
  dirty = D_ALL;
}
static void serviceMain() {
  if (!uiReady || screen != SCR_MAIN) return;
  uint8_t d = dirty;
  dirty = 0;
  if (d & D_STATUS) drawStatus();
  if (d & D_FREQ)   drawFreq();
  if (d & D_INFO)   drawInfo();
  if (d & D_CLOCK)  drawClock();
  if (d & D_DIAL)   drawDial();
  if (d & D_METER)  drawMeter();
  if (d & D_BTNS)   drawButtons();
  tickerService(millis());
}
static void enterMain() {
  screen = SCR_MAIN;
  uiReady = true;
  drawMainStatic();
  serviceMain();
}

// ================================================================ BAND SCREEN
static void rangeStr(char *o, size_t n, const Band &b) {
  if (b.minHz >= 1000000UL) snprintf(o, n, "%.2f-%.2f", b.minHz / 1e6, b.maxHz / 1e6);
  else snprintf(o, n, "%lu-%lu", (unsigned long)(b.minHz / 1000UL), (unsigned long)(b.maxHz / 1000UL));
}
static void drawBands() {
  tft.fillScreen(C_BG);
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  uint8_t pages = (NB + 15) / 16;
  char s[24];
  snprintf(s, sizeof s, "SELECT BAND  %u/%u", bandPage + 1, pages);
  txt(s, 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
  for (uint8_t i = 0; i < 16; i++) {
    uint8_t idx = bandPage * 16 + i;
    if (idx >= NB) break;
    int x = 6 + (i % 4) * 78, y = 28 + (i / 4) * 38;
    char rg[20]; rangeStr(rg, sizeof rg, bands[idx]);
    drawKey(x, y, 72, 34, bands[idx].name, rg, idx == bandIdx);
  }
  drawKey(2, 196, 100, 40, "PREV", nullptr, false, bandPage > 0);
  drawKey(110, 196, 100, 40, "NEXT", nullptr, false, bandPage + 1 < pages);
  drawKey(218, 196, 100, 40, "BACK", nullptr, false);
}
static void touchBands(uint16_t x, uint16_t y) {
  uint8_t pages = (NB + 15) / 16;
  if (y >= 196) {
    if (x < 106) { if (bandPage > 0) { bandPage--; drawBands(); } }
    else if (x < 214) { if (bandPage + 1 < pages) { bandPage++; drawBands(); } }
    else enterMain();
    return;
  }
  for (uint8_t i = 0; i < 16; i++) {
    uint8_t idx = bandPage * 16 + i;
    if (idx >= NB) break;
    int bx = 6 + (i % 4) * 78, by = 28 + (i / 4) * 38;
    if (x >= bx && x < bx + 72 && y >= by && y < by + 34) {
      selectBand(idx);
      enterMain();
      return;
    }
  }
}

// ================================================================ MEMORY SCREEN
static void drawMemHeader() {
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  char s[24];
  snprintf(s, sizeof s, "MEMORY  PAGE %u/%u", memPage + 1, MEM_SLOTS / 12);
  txt(s, 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
  if (memMsgUntil && millis() < memMsgUntil) txt("STORED", 312, 10, 2, C_GREEN, C_PANEL, MR_DATUM);
  else txt(memStore ? "STORE" : "RECALL", 312, 10, 2, memStore ? C_RED : C_CREAM, C_PANEL, MR_DATUM);
}
static void drawMem() {
  tft.fillScreen(C_BG);
  drawMemHeader();
  for (uint8_t i = 0; i < 12; i++) {
    uint8_t slot = memPage * 12 + i;
    int x = 6 + (i % 4) * 78, y = 28 + (i / 4) * 50;
    char l1[16], l2[16];
    if (mems[slot].used) {
      fmtShort(l1, sizeof l1, mems[slot].fHz, mems[slot].mode);
      snprintf(l2, sizeof l2, "M%02u %s", slot + 1, MODE_NAMES[mems[slot].mode]);
    } else {
      snprintf(l1, sizeof l1, "--");
      snprintf(l2, sizeof l2, "M%02u", slot + 1);
    }
    drawKey(x, y, 72, 46, l1, l2, false, mems[slot].used || memStore);
  }
  drawKey(2, 196, 100, 40, "PAGE", nullptr, false);
  drawKey(110, 196, 100, 40, memStore ? "STORE" : "RECALL", nullptr, memStore);
  drawKey(218, 196, 100, 40, "BACK", nullptr, false);
}
static void recallMem(uint8_t slot) {                 // tune to a stored preset and redraw the main screen
  bandIdx = mems[slot].band < NB ? mems[slot].band : 0;
  mode = mems[slot].mode;
  fHz = mems[slot].fHz;
#if !SSB_ENABLED
  if (mode >= M_LSB) mode = M_AM;
#endif
  stepHz = defaultStep();
  applyMode();
  markSave();
  enterMain();
}
static void touchMem(uint16_t x, uint16_t y) {
  if (y >= 196) {
    if (x < 106) { memPage = (memPage + 1) % (MEM_SLOTS / 12); drawMem(); }
    else if (x < 214) { memStore = !memStore; drawMem(); }
    else enterMain();
    return;
  }
  for (uint8_t i = 0; i < 12; i++) {
    uint8_t slot = memPage * 12 + i;
    int bx = 6 + (i % 4) * 78, by = 28 + (i / 4) * 50;
    if (x >= bx && x < bx + 72 && y >= by && y < by + 46) {
      if (memStore) {
        mems[slot].fHz = fHz; mems[slot].band = bandIdx; mems[slot].mode = mode; mems[slot].used = 1;
        saveMems();
        memStore = false;
        memMsgUntil = millis() + 1200;
        drawMem();
      } else if (mems[slot].used) {
        recallMem(slot);
      }
      return;
    }
  }
}

// ================================================================ PRESET SCAN (listen to each saved preset for a few seconds)
static bool psOn = false;
static uint8_t psSlot = 0;
static uint32_t psAt = 0, psAct = 0;
#define PS_DWELL_MS 6000UL
static void presetScanStart() {
  int n = 0;
  for (int k = 0; k < MEM_SLOTS; k++) if (mems[k].used) n++;
  if (n < 2) { toast("STORE 2+ PRESETS FIRST", 2500); return; }
  psOn = true; psSlot = MEM_SLOTS - 1; psAct = lastActivity; psAt = millis();
}
static void presetScanService(uint32_t now) {
  if (!psOn) return;
  if (lastActivity != psAct || screen != SCR_MAIN) { psOn = false; if (screen == SCR_MAIN) toast("PRESET SCAN STOPPED", 1500); return; }
  if ((int32_t)(now - psAt) < 0) return;
  for (int i = 1; i <= MEM_SLOTS; i++) {
    uint8_t s = (uint8_t)((psSlot + i) % MEM_SLOTS);
    if (mems[s].used) { psSlot = s; recallMem(s); break; }
  }
  psAt = millis() + PS_DWELL_MS;
}

// ================================================================ FREQUENCY KEYPAD (touch the big frequency)
static bool tuneTyped(const char *s) {
  if (!s[0]) return false;
  double v = atof(s), hz;
  if (strchr(s, '.')) hz = v * 1e6;                                   // with a dot: MHz
  else if (mode == M_FM && v >= 640 && v <= 1080) hz = v * 1e5;       // FM, no dot: 995 = 99.5 MHz
  else hz = v * 1e3;                                                  // otherwise kHz
  uint32_t h = (uint32_t)(hz + 0.5);
  uint8_t nm;
  if (h >= bands[BAND_FM].minHz && h <= bands[BAND_FM].maxHz) { nm = M_FM; h = (h + 5000UL) / 10000UL * 10000UL; }
  else if (h >= 150000UL && h <= 30000000UL) { nm = (mode == M_FM) ? M_AM : mode; h = (h + 500UL) / 1000UL * 1000UL; }
  else return false;
  bandIdx = bandForFreq(h, nm);
  mode = nm;
  fHz = h;
  stepHz = defaultStep();
  applyMode();
  markSave();
  return true;
}
static void keypadField(const char *buf, bool bad) {
  tft.fillRect(0, 24, 320, 24, C_BG);
  tft.drawRect(2, 24, 316, 24, bad ? C_RED : C_BRASS);
  char s[24]; snprintf(s, sizeof s, "%s_", buf);
  txt(s, 8, 36, 2, bad ? C_RED : C_CREAM, C_BG, ML_DATUM);
}
static void freqKeypad() {
  static const char *KEYS[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", "CLR"};
  char buf[12] = "";
  tft.fillScreen(C_BG);
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  txt("TYPE A FREQUENCY", 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
  keypadField(buf, false);
  txt("DOT = MHZ   NO DOT: FM = 0.1 MHZ, AM/SW = KHZ", 160, 55, 1, C_DIM, C_BG, MC_DATUM, 316);
  for (int i = 0; i < 12; i++) drawKey(6 + (i % 3) * 70, 62 + (i / 3) * 37, 66, 34, KEYS[i], nullptr, false);
  drawKey(226, 62, 92, 50, "GO", nullptr, true);
  drawKey(226, 116, 92, 50, "DEL", nullptr, false);
  drawKey(226, 170, 92, 50, "CANCEL", nullptr, false);
  uint32_t t0 = millis();
  bool done = false;
  while (!done && (uint32_t)(millis() - t0) < 120000UL) {
    uint16_t x, y;
    if (!tft.getTouch(&x, &y, 500)) { delay(15); continue; }
    t0 = millis();
    uint32_t t1 = millis();
    while ((uint32_t)(millis() - t1) < 700 && tft.getTouch(&x, &y, 500)) delay(10);        // wait for the finger to lift
    size_t n = strlen(buf);
    if (x >= 226) {
      if (y >= 170) done = true;                                                           // cancel
      else if (y >= 116) { if (n) { buf[n - 1] = 0; keypadField(buf, false); } }
      else if (y >= 62) { if (tuneTyped(buf)) done = true; else keypadField(buf, true); }
    } else if (y >= 62 && x >= 6 && x < 216) {
      int r = (y - 62) / 37, c = (x - 6) / 70;
      if (r > 3 || c > 2) continue;
      const char *k = KEYS[r * 3 + c];
      if (!strcmp(k, "CLR")) buf[0] = 0;
      else if (n < sizeof buf - 1 && !(k[0] == '.' && strchr(buf, '.'))) { buf[n] = k[0]; buf[n + 1] = 0; }
      keypadField(buf, false);
    }
  }
  lastActivity = millis();
  enterMain();
}

static bool memSlotHit(uint16_t x, uint16_t y) {
  for (uint8_t i = 0; i < 12; i++) {
    int bx = 6 + (i % 4) * 78, by = 28 + (i / 4) * 50;
    if (x >= bx && x < bx + 72 && y >= by && y < by + 46) return true;
  }
  return false;
}
static void memLongPress(uint16_t x, uint16_t y) {
  for (uint8_t i = 0; i < 12; i++) {
    uint8_t slot = memPage * 12 + i;
    int bx = 6 + (i % 4) * 78, by = 28 + (i / 4) * 50;
    if (x >= bx && x < bx + 72 && y >= by && y < by + 46) {
      mems[slot].fHz = fHz; mems[slot].band = bandIdx; mems[slot].mode = mode; mems[slot].used = 1;
      saveMems();
      memStore = false;
      memMsgUntil = millis() + 1200;
      drawMem();
      return;
    }
  }
}

enum { SY_IDLE = 0, SY_CONNECT, SY_NTP, SY_FETCH };
static uint8_t syState = SY_IDLE;
static uint32_t syT0 = 0;
static bool syManual = false;
static const uint8_t SYNC_MINS[5] = {5, 10, 15, 30, 60};
static const char *SYNC_NAMES[5] = {"5 MIN", "10 MIN", "15 MIN", "30 MIN", "60 MIN"};
static const char *CLK_NAMES[3] = {"OFF", "SYNC", "ALWAYS"};
static const uint16_t SAVER_MINS[6] = {0, 2, 5, 10, 15, 30};
static const char *SAVER_NAMES[6] = {"OFF", "2 MIN", "5 MIN", "10 MIN", "15 MIN", "30 MIN"};
static bool wifiWanted() {                                   // is WiFi allowed to be on right now?
  if (!clkAuto) return false;
  return true;
}
static void wifiOff() {
  batLoadEvent();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiUp = false;
}
// ================================================================ MENU SCREEN
#define MROW_Y0    26
#define MROW_PITCH 33
#define MPAGE_ROWS 5
#define MROWS      48
#define MPAGES     6                  // pages you flip through
#define MPAGES_ALL 7                  // + the WIFI sub-menu (opened by the WIFI key at the bottom)
static void runCalibration() {
  tft.fillScreen(C_BG);
  txt("TOUCH CALIBRATION", 160, 90, 4, C_AMBER, C_BG, MC_DATUM);
  txt("Tap each corner marker", 160, 125, 2, C_CREAM, C_BG, MC_DATUM);
  delay(1200);
  tft.calibrateTouch(calData, C_AMBER, C_BG, 15);
  prefs.putBytes("cal", calData, sizeof(calData));
  tft.setTouch(calData);
}
static const char *MENU_LABELS[MROWS] = {
  "BRIGHTNESS", "DIM SCREEN", "SLEEP TIMER", "THEME", "DIAL STYLE",
  "FILTER BW", "AGC / ATT", "BATTERY CAL", "CHARGE SENSE", "NIGHT DIM",
  "KNOB DIR", "KNOB STEPS", "BL POLARITY", "BFO LSB DIR", "BFO USB DIR",
  "CLOCK SYNC", "SYNC NOW", "TEMP UNITS", "TIME ZONE", "TOUCH CAL",
  "SCOPE SPEED", "GRAPH SCAN", "HW MUTE PIN", "SYNC EVERY", "SCREENSAVER",
  "", "WIFI CHANGE", "", "WEB PASSWORD", "WEB ADDRESS", "RDS ACCURACY", "", "AUTO LOCATION", "SEEK LEVEL", "FM SOUND", "", "", "BROWSER UPDATE", "SYSTEM INFO",
  "", "", "", "", "", "", "SEEK SCAN", "SW GUIDE", "PRESET SCAN"};
static const uint8_t ENC_DIVS[3] = {2, 4, 8};
static const char *CHG_NAMES[4] = {"OFF", "HIGH", "LOW", "AUTO"};
static const char *SC_SPEED_NAMES[3] = {"FINE", "NORMAL", "FAST"};
static const char *ANSCAN_NAMES[5] = {"OFF", "ONCE", "30 SEC", "60 SEC", "LIVE"};
static const char *HWM_NAMES[3] = {"OFF", "HIGH", "LOW"};
static void menuWide(int y, const char *label, bool active) { drawKey(186, y, 130, 22, label, nullptr, active); }
// menu order: rows are grouped by page (255 = empty); the numbers are the row ids used by the code below
static const uint8_t MENU_ORDER[MPAGES_ALL * MPAGE_ROWS] = {
  0, 1, 3, 4, 255,         // page 1  DISPLAY (+ the SYSTEM key centred under the rows)
  5, 6, 33, 34, 30,        // page 2  RADIO
  15, 23, 16, 17, 18,      // page 3  CLOCK
  45, 47, 46, 9, 255,      // page 4  TOOLS
  2, 22, 10, 19, 24,       // page 5  SYSTEM
  12, 13, 14, 7, 8,        // page 6  ADVANCED
  26, 37, 28, 255, 255};   // WIFI sub-menu: wifi change, browser update, web password
static const char *MENU_PAGE_NAMES[MPAGES_ALL] = {"DISPLAY", "RADIO", "CLOCK", "TOOLS", "SYSTEM", "ADVANCED", "WIFI"};
static int menuSlot(uint8_t id) { for (int s = 0; s < MPAGES_ALL * MPAGE_ROWS; s++) if (MENU_ORDER[s] == id) return s; return -1; }
static void drawMenuRow(uint8_t id) {
  int slot = menuSlot(id);
  if (slot < 0 || slot / MPAGE_ROWS != menuPage) return;          // only rows on the page that is showing
  uint8_t i = (uint8_t)(slot % MPAGE_ROWS);
  int y = MROW_Y0 + i * MROW_PITCH;
  tft.fillRect(0, y - 3, 320, 28, C_BG);
  txt(MENU_LABELS[id], 8, y + 11, 2, C_CREAM, C_BG, ML_DATUM);
  switch (id) {
    case 10: menuWide(y, knobFlip ? "FLIPPED" : "NORMAL", knobFlip); return;
    case 12: menuWide(y, blActiveHigh ? "HIGH = ON" : "LOW = ON", false); return;
    case 13: menuWide(y, bfoFlipL ? "FLIPPED" : "NORMAL", bfoFlipL); return;
    case 14: menuWide(y, bfoFlipU ? "FLIPPED" : "NORMAL", bfoFlipU); return;
    case 16: menuWide(y, "RUN", false); return;
    case 37: menuWide(y, "START", false); return;
    case 38: menuWide(y, "OPEN", false); return;
    case 45: menuWide(y, "RUN", false); return;
    case 47: menuWide(y, psOn ? "STOP" : "RUN", psOn); return;
    case 9: menuWide(y, nightDim ? "ON" : "OFF", nightDim); return;
    case 46: menuWide(y, swGuide ? "ON" : "OFF", swGuide); return;
    case 17: menuWide(y, unitsF ? "FAHRENHEIT" : "CELSIUS", false); return;
    case 19: menuWide(y, "RUN", false); return;
    case 26: menuWide(y, wifiSaved ? "CHANGE" : "ENTER", false); return;
    case 32: menuWide(y, autoLoc ? "ON" : "OFF", autoLoc); return;
    case 28: { char t[20]; snprintf(t, sizeof t, "%.12s%s", webPin, strlen(webPin) > 12 ? ".." : ""); txt(t, 186, y + 11, 2, C_AMBER, C_BG, ML_DATUM, 130); return; }
    case 29: {
      char a[24];
      if (WiFi.status() == WL_CONNECTED) snprintf(a, sizeof a, "%s", WiFi.localIP().toString().c_str()); else snprintf(a, sizeof a, "NOT CONNECTED");
      txt(a, 186, y + 11, 2, C_AMBER, C_BG, ML_DATUM, 130);
      return;
    }
    default: break;
  }
  char v[16];
  switch (id) {
    case 0: snprintf(v, sizeof v, "%u", bright); break;
    case 1: snprintf(v, sizeof v, "%s", DIM_NAMES[dimIdx]); break;
    case 2: snprintf(v, sizeof v, "%s", SLEEP_NAMES[sleepIdx]); break;
    case 3: snprintf(v, sizeof v, "%s", THEME_NAMES[theme]); break;
    case 4: snprintf(v, sizeof v, "%s", dialStyle == 3 ? "TREND" : (dialStyle ? (theme == 3 ? "BLOOD" : "GRAPH") : "CLASSIC")); break;
    case 5: snprintf(v, sizeof v, "%s", mode == M_FM ? "AUTO" : (mode == M_AM ? AM_BW_NAMES[amBwIdx] : SSB_BW_NAMES[ssbBwIdx])); break;
    case 6: snprintf(v, sizeof v, "%s", ATT_NAMES[attIdx]); break;
    case 7: snprintf(v, sizeof v, "%.2fV", readBatteryV()); break;
    case 8: snprintf(v, sizeof v, "%s", CHG_NAMES[chgMode]); break;
    case 11: snprintf(v, sizeof v, "%u", encDiv); break;
    case 20: snprintf(v, sizeof v, "%s", SC_SPEED_NAMES[scSpeed]); break;
    case 21: snprintf(v, sizeof v, "%s", ANSCAN_NAMES[anScan]); break;
    case 15: snprintf(v, sizeof v, "%s", CLK_NAMES[clkAuto]); break;
    case 22: snprintf(v, sizeof v, "%s", HWM_NAMES[hwMuteMode]); break;
    case 23: snprintf(v, sizeof v, "%s", SYNC_NAMES[syncIdx]); break;
    case 24: snprintf(v, sizeof v, "%s", SAVER_NAMES[saverIdx]); break;
    case 33: snprintf(v, sizeof v, "%s", SEEK_NAMES[seekLvl]); break;
    case 34: snprintf(v, sizeof v, "%s", fmSnd == 2 ? "AUTO MONO" : (fmSnd ? "MONO" : "AUTO ST")); break;
    case 30: snprintf(v, sizeof v, "%s", rdsQ == 0 ? "FAST" : (rdsQ == 1 ? "NORMAL" : "STRICT")); break;
    default: snprintf(v, sizeof v, "%s", TZ_NAMES[tzIdx]); break;        // 18
  }
  drawKey(186, y, 34, 22, "-", nullptr, false);
  txt(v, 251, y + 11, 2, C_AMBER, C_BG, MC_DATUM, 58);
  drawKey(282, y, 34, 22, "+", nullptr, false);
}
static void drawMenu() {
  tft.fillScreen(C_BG);
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  char h[32];
  if (menuPage >= MPAGES) snprintf(h, sizeof h, "WIFI  v" FW_VERSION);
  else snprintf(h, sizeof h, "%s %u/%u  v" FW_VERSION, MENU_PAGE_NAMES[menuPage], menuPage + 1, MPAGES);
  txt(h, 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
  for (uint8_t k = 0; k < MPAGE_ROWS; k++) { uint8_t rid = MENU_ORDER[menuPage * MPAGE_ROWS + k]; if (rid == 255) break; drawMenuRow(rid); }
  if (menuPage >= MPAGES) { drawKey(2, 196, 316, 40, "BACK", nullptr, false); return; }
  if (menuPage == 0) drawKey(110, 152, 100, 36, "SYSTEM", nullptr, false);
  char pg[8];
  snprintf(pg, sizeof pg, "%u/%u", menuPage + 1, MPAGES);
  drawKey(2, 196, 76, 40, "PAGE", pg, false);
  drawKey(82, 196, 76, 40, "SCOPE", "WATERFALL", false);
  drawKey(162, 196, 76, 40, "WIFI", nullptr, false);
  drawKey(242, 196, 76, 40, "BACK", nullptr, false);
}
static void infoDraw(bool full) {                         // SYSTEM INFO screen (values refresh once a second)
  if (full) {
    tft.fillScreen(C_BG);
    tft.fillRect(0, 0, 320, 20, C_PANEL);
    tft.drawFastHLine(0, 20, 320, C_BRASS);
    txt("SYSTEM INFO", 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
    drawKey(2, 196, 78, 40, "BACK", nullptr, false);
    drawKey(84, 196, 110, 40, "RDS TEST", nullptr, false);
    drawKey(198, 196, 120, 40, "FW UPDATE", nullptr, false);
  }
  static const char *L[9] = {"", "CLOCK", "WEATHER", "PRESETS", "MEMORY", "UPTIME", "BATTERY", "TIME LEFT", "WIFI"};
  char v[9][40];
  snprintf(v[0], 40, "MIKA ATS25X1 V" FW_VERSION "   SSB %s", SSB_ENABLED ? "ON" : "OFF");
  if (timeSynced) { time_t t = time(nullptr); struct tm tmv; localtime_r(&t, &tmv); strftime(v[1], 40, "%H:%M  %a %b %d", &tmv); }
  else snprintf(v[1], 40, "not set yet");
  if (wxValid) snprintf(v[2], 40, "%d F / %d C", (int)lroundf(wxTempC * 9.0f / 5.0f + 32.0f), (int)lroundf(wxTempC)); else snprintf(v[2], 40, "no data yet");
  { int n = 0; for (int k = 0; k < MEM_SLOTS; k++) if (mems[k].used) n++; snprintf(v[3], 40, "%d of %d stored", n, (int)MEM_SLOTS); }
  snprintf(v[4], 40, "%u KB free (low %u)", (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024));
  { uint32_t s = millis() / 1000; snprintf(v[5], 40, "%ud %02uh %02um %02us", (unsigned)(s / 86400), (unsigned)(s / 3600 % 24), (unsigned)(s / 60 % 60), (unsigned)(s % 60)); }
  snprintf(v[6], 40, "%.2fV %u%% %s", batV, (unsigned)batP, charging ? "CHG" : "BATT"); { char t[24]; snprintf(t, sizeof t, " pin%umV", (unsigned)chgMv); strncat(v[6], t, 39 - strlen(v[6])); }
  if (charging) snprintf(v[7], 40, "CHARGING");
  else if (batStepN >= 2 && batMsPerPct > 0) { int mn = (int)((float)batP * batMsPerPct / 60000.0f); snprintf(v[7], 40, "about %dh %02dm", mn / 60, mn % 60); }
  else snprintf(v[7], 40, "MEASURING ...");
  if (WiFi.status() == WL_CONNECTED) snprintf(v[8], 40, "%.14s %ddBm", WiFi.SSID().c_str(), (int)WiFi.RSSI()); else { wl_status_t ws = WiFi.status(); snprintf(v[8], 40, "%s", !wifiUp ? "OFF" : (ws == WL_NO_SSID_AVAIL ? "NETWORK NOT FOUND" : (ws == WL_CONNECT_FAILED ? "WRONG PASSWORD?" : (ws == WL_CONNECTION_LOST ? "LINK LOST" : "CONNECTING")))); }
  for (int i = 0; i < 9; i++) {
    int y = 32 + i * 18;
    if (i == 0) { tft.fillRect(0, y - 8, 320, 16, C_BG); txt(v[0], 8, y, 2, C_AMBER, C_BG, ML_DATUM, 308); continue; }     // title line uses the full width
    if (full) txt(L[i], 8, y, 2, C_CREAM, C_BG, ML_DATUM);
    tft.fillRect(100, y - 8, 220, 16, C_BG);
    txt(v[i], 100, y, 2, C_AMBER, C_BG, ML_DATUM, 218);
  }
}
static void rdsDiagDraw(bool full) {                       // live view of what the chip receives, before any of my filtering
  if (full) {
    tft.fillScreen(C_BG);
    tft.fillRect(0, 0, 320, 20, C_PANEL);
    tft.drawFastHLine(0, 20, 320, C_BRASS);
    txt("RDS TEST", 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
    drawKey(2, 196, 316, 40, "BACK", nullptr, false);
  }
  char v[10][48]; static const char *L[10] = {"SYNC", "GROUPS/S", "PI CODE", "PTY", "RAW PS", "SHOWN PS", "CALL", "LABEL", "TYPES", "RAW RT"};
  snprintf(v[0], 48, "%s  Q%u  %s", dgSync ? "YES" : "NO", (unsigned)rdsQ, rdsLock ? "LOCK" : "no lock");
  snprintf(v[1], 48, "%u   (total %u)", (unsigned)dgGps, (unsigned)dgTot);
  snprintf(v[2], 48, "%04X  (seen %u x)", (unsigned)dgPi, (unsigned)piCnt);
  snprintf(v[3], 48, "%u  %s", (unsigned)dgPty, ptyStr);
  snprintf(v[4], 48, "[%s]", dgPs);
  snprintf(v[5], 48, "[%s]", psName);
  snprintf(v[6], 48, "%s", callSign[0] ? callSign : "-");
  snprintf(v[7], 48, "%s", dynPs ? dynName : (labName[0] ? labName : "-"));
  { char *p = v[8]; int n = 0; p[0] = 0; static const uint8_t SH[4] = {0, 2, 4, 10}; for (int i = 0; i < 4 && n < 40; i++) n += snprintf(p + n, 48 - n, "%u:%u ", (unsigned)SH[i], (unsigned)dgTypes[SH[i]]); }
  snprintf(v[9], 48, "%.20s", dgRt);
  for (int i = 0; i < 10; i++) {
    int y = 30 + i * 16;
    if (full) txt(L[i], 6, y, 2, C_CREAM, C_BG, ML_DATUM);
    tft.fillRect(100, y - 7, 220, 15, C_BG);
    txt(v[i], 100, y, 2, C_AMBER, C_BG, ML_DATUM, 218);
  }
  tft.fillRect(0, 176, 320, 18, C_BG);
  { char t[24]; snprintf(t, sizeof t, "%.20s", dgRt + 20); txt(t, 100, 184, 2, C_AMBER, C_BG, ML_DATUM, 218); }
}
static void touchMenu(uint16_t x, uint16_t y) {
  if (y >= 196) {
    if (menuPage >= MPAGES) { menuPage = menuPrev; drawMenu(); return; }   // leave the WIFI sub-menu: back to the page you came from
    int k = (x < 2) ? 0 : (x - 2) / 80;
    if (k == 0) { menuPage = (menuPage + 1) % MPAGES; drawMenu(); }
    else if (k == 1) enterScope();
    else if (k == 2) { menuPrev = menuPage; menuPage = MPAGES; drawMenu(); }
    else { saveSettings(); menuPage = 0; menuPrev = 0; enterMain(); }     // leaving the menu: next time it opens on page 1
    return;
  }
  if (menuPage == 0 && y >= 152 && y < 188 && x >= 110 && x < 210) { screen = SCR_INFO; infoDraw(true); return; }
  for (uint8_t r = 0; r < MPAGE_ROWS; r++) {
    uint8_t id = MENU_ORDER[menuPage * MPAGE_ROWS + r];
    if (id == 255) break;
    int ry = MROW_Y0 + r * MROW_PITCH;
    if (y < ry || y >= ry + 22) continue;
    int dir = 0;
    if (x >= 186 && x < 220) dir = -1;
    else if (x >= 282) dir = 1;
    bool wide = (x >= 186);
    switch (id) {
      case 0: if (!dir) return; { int b = (int)bright + dir; if (b < 1) b = 1; if (b > 10) b = 10; bright = (uint8_t)b; blSet(bright); } break;
      case 1: if (!dir) return; { int v = (int)dimIdx + dir; if (v < 0) v = 0; if (v > 5) v = 5; dimIdx = (uint8_t)v; } break;
      case 2: if (!dir) return; {
          int v = (int)sleepIdx + dir; if (v < 0) v = 0; if (v > 4) v = 4;
          sleepIdx = (uint8_t)v;
          sleepAt = sleepIdx ? millis() + (uint32_t)SLEEP_MINS[sleepIdx] * 60000UL : 0;
          sleepWarned = false;
        } break;
      case 3: if (!dir) return;
        theme = themeStep(theme, dir);
        applyTheme(theme);
        markSave();
        drawMenu();
        return;
      case 4: if (!dir) return; { static const uint8_t DS[3] = {0, 1, 3}; int k = (dialStyle == 3) ? 2 : (dialStyle == 1 ? 1 : 0); k = (k + 3 + dir) % 3; dialStyle = DS[k]; } dirty |= D_DIAL; break;
      case 20: if (!dir) return; { int v = (int)scSpeed + dir; if (v < 0) v = 0; if (v > 2) v = 2; scSpeed = (uint8_t)v; } break;
      case 21: if (!dir) return; { int v = (int)anScan + dir; if (v < 0) v = 0; if (v > 4) v = 4; anScan = (uint8_t)v; bgNext = millis() + 2000; } break;
      case 22: if (!dir) return; { int v = (int)hwMuteMode + dir; if (v < 0) v = 0; if (v > 2) v = 2; hwMuteMode = (uint8_t)v; hwMute(false); } break;
      case 5: if (!dir) return; changeBandwidth(dir); break;
      case 6: if (!dir) return; { int v = (int)attIdx + dir; if (v < 0) v = 0; if (v > 6) v = 6; attIdx = (uint8_t)v; applyGain(); } break;
      case 7: if (!dir) return;
        batScale += dir * 0.01f;
        if (batScale < 0.5f) batScale = 0.5f;
        if (batScale > 1.5f) batScale = 1.5f;
        batV = 0;                                             // force a refresh on return
        break;
      case 8: if (!dir) return; { int v = (int)chgMode + dir; if (v < 0) v = 0; if (v > 3) v = 3; chgMode = (uint8_t)v; pollCharge(); drawMenuRow(9); } break;
      case 10: if (!wide) return; knobFlip = !knobFlip; break;
      case 11: if (!dir) return; {
          int k = 2;
          for (int q = 0; q < 3; q++) if (ENC_DIVS[q] == encDiv) k = q;
          k += dir; if (k < 0) k = 0; if (k > 2) k = 2;
          encDiv = ENC_DIVS[k];
          noInterrupts(); encAcc = 0; interrupts();
        } break;
      case 12: if (!wide) return; blActiveHigh = !blActiveHigh; blSet(bright); break;
      case 13: if (!wide) return; bfoFlipL = !bfoFlipL; if (mode == M_LSB) tuneRadio(); break;
      case 14: if (!wide) return; bfoFlipU = !bfoFlipU; if (mode == M_USB) tuneRadio(); break;
      case 15: if (!dir) return; {
          int v = (int)clkAuto + dir; if (v < 0) v = 0; if (v > 2) v = 2;
          clkAuto = (uint8_t)v;
          if (clkAuto) syncNextAt = millis() + 1500;
          else if (syState == SY_IDLE && wifiUp) wifiOff();
        } break;
      case 23: if (!dir) return; { int v = (int)syncIdx + dir; if (v < 0) v = 0; if (v > 4) v = 4; syncIdx = (uint8_t)v; syncNextAt = millis() + (uint32_t)SYNC_MINS[syncIdx] * 60000UL; } break;
      case 24: if (!dir) return; { int v = (int)saverIdx + dir; if (v < 0) v = 0; if (v > 5) v = 5; saverIdx = (uint8_t)v; } break;
      case 32: if (!wide) return; autoLoc = !autoLoc; if (autoLoc) { locDone = false; syncNextAt = millis() + 1500; } break;
      case 33: if (!dir) return; { int v = (int)seekLvl + dir; if (v < 0) v = 0; if (v > 2) v = 2; seekLvl = (uint8_t)v; } break;
      case 34: if (!dir) return; { int v = (int)fmSnd + dir; if (v < 0) v = 0; if (v > 2) v = 2; fmSnd = (uint8_t)v; applyFmSound(); } break;
      case 28: if (!wide) return; startKbPass(); return;
      case 30: if (!dir) return; { int v = (int)rdsQ + dir; if (v < 0) v = 0; if (v > 2) v = 2; rdsQ = (uint8_t)v; if (mode == M_FM) { rx.setRdsConfig(1, (uint8_t)(2 - rdsQ), (uint8_t)(2 - rdsQ), (uint8_t)(2 - rdsQ), (uint8_t)(2 - rdsQ)); resetRds(); } } break;
      case 16: if (!wide) return; saveSettings(); enterMain(); clockSyncStart(true); return;
      case 17: if (!wide) return; unitsF = unitsF ? 0 : 1; dirty |= D_CLOCK; break;
      case 18: if (!dir) return; {
          int v = (int)tzIdx + dir; if (v < 0) v = 0; if (v > 4) v = 4;
          tzIdx = (uint8_t)v;
          setenv("TZ", TZ_STR[tzIdx], 1);
          tzset();
          autoLoc = false;
          dirty |= D_CLOCK;
        } break;
      case 19: if (!wide) return; runCalibration(); drawMenu(); return;
      case 37: if (!wide) return; startUpdateScreen(); return;
      case 38: if (!wide) return; screen = SCR_INFO; infoDraw(true); return;
      case 45: if (!wide) return; saveSettings(); enterMain(); seekScanStore(); return;
      case 46: if (!wide) return; swGuide ^= 1; dirty |= D_INFO; break;
      case 47: if (!wide) return; if (psOn) { psOn = false; break; } saveSettings(); enterMain(); presetScanStart(); return;
      case 9: if (!wide) return; nightDim ^= 1; blSet(effBright()); break;
      case 26: if (!wide) return; startKb(); return;
      default: return;
    }
    drawMenuRow(id);
    markSave();
    return;
  }
}


// ================================================================ ON-SCREEN KEYBOARD (home WiFi name + password)
static char kbBuf[66], kbSsid[34];
static uint8_t kbStage = 0, kbLayer = 0;                 // stage 0 name, 1 password; layer 0 abc, 1 ABC, 2 symbols
static const char KB_KEYS[3][41] = {
  "1234567890qwertyuiopasdfghjkl@zxcvbnm._-",
  "1234567890QWERTYUIOPASDFGHJKL@ZXCVBNM._-",
  "!@#$%^&*()-_=+[]{};:'\",<>/?\\|~`.-_@#%&*+"};
static void kbField() {
  tft.fillRect(0, 24, 320, 24, C_BG);
  tft.drawRect(2, 24, 316, 24, C_BRASS);
  size_t n = strlen(kbBuf);
  const char *p = (n > 24) ? kbBuf + (n - 24) : kbBuf;
  char s[32];
  snprintf(s, sizeof s, "%s_", p);
  txt(s, 8, 36, 2, C_CREAM, C_BG, ML_DATUM);
}
static void kbDraw() {
  tft.fillScreen(C_BG);
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  if (kbStage == 0 && wifiSaved) drawKey(176, 1, 96, 18, "FORGET", nullptr, false);
  txt(kbStage == 0 ? "WIFI NAME" : (kbStage == 1 ? "HOME WIFI PASSWORD" : "NEW WEB PASSWORD (8+)"), 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM, 270);
  txt("X", 304, 10, 2, C_RED, C_PANEL, MC_DATUM);
  kbField();
  for (int i = 0; i < 40; i++) {
    char l[2] = {KB_KEYS[kbLayer][i], 0};
    drawKey((i % 10) * 32 + 1, 52 + (i / 10) * 34, 30, 32, l, nullptr, false);
  }
  drawKey(1,   196, 60, 40, "SHIFT", nullptr, kbLayer == 1);
  drawKey(63,  196, 60, 40, "#+=", nullptr, kbLayer == 2);
  drawKey(125, 196, 92, 40, "SPACE", nullptr, false);
  drawKey(219, 196, 48, 40, "DEL", nullptr, false);
  drawKey(269, 196, 50, 40, kbStage == 0 ? "NEXT" : "SAVE", nullptr, false);
}
static void startKb() {
  kbStage = 0; kbLayer = 0;
  String s = prefs.getString("wssid", "");
  s.toCharArray(kbBuf, sizeof kbBuf);
  screen = SCR_KB;
  kbDraw();
}
static void startKbPass() {
  kbStage = 2; kbLayer = 0; kbBuf[0] = 0;
  screen = SCR_KB;
  kbDraw();
}
static void touchKb(uint16_t x, uint16_t y) {
  size_t maxLen = (kbStage == 0) ? 32 : (kbStage == 1 ? 63 : 20);
  size_t n = strlen(kbBuf);
  if (y < 20 && kbStage == 0 && wifiSaved && x >= 176 && x < 274) {          // FORGET the saved home WiFi
    prefs.remove("wssid"); prefs.remove("wpass"); wifiSaved = false;
    if (syState == SY_IDLE) wifiOff();
    if (menuPage >= MPAGES) menuPage = menuPrev;
    screen = SCR_MENU; drawMenu();
    txt("HOME WIFI FORGOTTEN", 160, 10, 2, C_RED, C_PANEL, MC_DATUM, 200);
    return;
  }
  if (y < 20) { if (x >= 280) { if (menuPage >= MPAGES) menuPage = menuPrev; screen = SCR_MENU; drawMenu(); } return; }
  if (y >= 52 && y < 188) {
    int r = (y - 52) / 34, c = x / 32;
    if (r < 4 && c < 10 && n < maxLen) { kbBuf[n] = KB_KEYS[kbLayer][r * 10 + c]; kbBuf[n + 1] = 0; kbField(); }
    return;
  }
  if (y < 196) return;
  if (x < 62) { kbLayer = (kbLayer == 1) ? 0 : 1; kbDraw(); }
  else if (x < 124) { kbLayer = (kbLayer == 2) ? 0 : 2; kbDraw(); }
  else if (x < 218) { if (n < maxLen) { kbBuf[n] = ' '; kbBuf[n + 1] = 0; kbField(); } }
  else if (x < 268) { if (n) { kbBuf[n - 1] = 0; kbField(); } }
  else if (kbStage == 0) {
    if (!n) return;
    strncpy(kbSsid, kbBuf, sizeof kbSsid - 1); kbSsid[sizeof kbSsid - 1] = 0;
    kbStage = 1; kbLayer = 0; kbBuf[0] = 0;
    kbDraw();
  } else if (kbStage == 2) {
    if (n < 8) { txt("PASSWORD NEEDS 8+ CHARACTERS", 8, 10, 2, C_RED, C_PANEL, ML_DATUM, 270); return; }
    strncpy(webPin, kbBuf, sizeof webPin - 1); webPin[sizeof webPin - 1] = 0;
    prefs.putString("pin", webPin);
    if (menuPage >= MPAGES) menuPage = menuPrev;
    screen = SCR_MENU; drawMenu();
  } else {
    prefs.putString("wssid", kbSsid);
    prefs.putString("wpass", kbBuf);
    wifiSaved = true;
    if (clkAuto == 0) clkAuto = 1;
    saveSettings();
    if (syState == SY_IDLE) wifiOff();
    syncNextAt = millis() + 1500;
    enterMain();
    toast("WIFI SAVED - SYNCING SOON", 3500);
  }
}
// ================================================================ WIFI UPDATE (browser OTA)
// WiFi runs ONLY while this screen is open. Leaving it restarts the radio, so normal
// listening never has WiFi running. The new firmware is written to the spare app slot and
// only becomes active after a complete, successful upload; a failed upload keeps the old one.
static WebServer webSrv(80);
static const char updSsid[] = "MIKA-ATS25X1-UPDATE";
static char updPass[24];
static char updUrl[32];
static bool updFailed = false, updFirst = true, updDone = false;
static uint32_t updWritten = 0, updTotal = 0, updDoneAt = 0;
static uint8_t updPct = 255;
static bool updSta = false;                          // true: radio joined your home WiFi; false: radio's own WiFi
static bool updForceAp = false, updRoutes = false;
static char staSsid[34] = "", staPass[66] = "", updIp[24] = "";
static uint32_t updLastReq = 0;
#define UPD_TIMEOUT_MS 600000UL                      // update mode closes itself after 10 idle minutes
// On the home WiFi other devices could reach the page, so every request needs the on-screen PIN
// (browser sign-in box: user "radio"). On the radio's own WPA2 WiFi the WiFi password protects it.
static bool authOk() { return (screen == SCR_UPDATE && !updSta) || webSrv.authenticate("radio", webPin); }
static bool needAuth() {
  updLastReq = millis();
  if (authOk()) return false;
  webSrv.requestAuthentication();
  return true;
}

static const char UPD_PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>MIKA ATS25X1 Update</title>
<style>body{background:#160f0a;color:#eedcb0;font-family:Georgia,serif;text-align:center;padding:24px}
h1,h2{color:#ffb000;letter-spacing:2px}a{color:#ffb000}.box{border:3px solid #b0863e;padding:18px;max-width:420px;margin:12px auto;background:#32231a}
input[type=file]{margin:16px 0;color:#eedcb0}input[type=text],input[type=password]{background:#160f0a;color:#eedcb0;border:2px solid #b0863e;padding:8px;margin:4px;width:80%}
button{background:#ffb000;border:0;padding:12px 28px;font-size:18px;font-weight:bold;color:#160f0a;cursor:pointer}
#bar{height:16px;background:#69440a;margin-top:18px}#fill{height:16px;width:0;background:#ffb000}#msg,#pmsg{margin-top:12px;min-height:24px}</style></head><body>
<div class="box"><h1>MIKA ATS25X1</h1><p>Firmware now on the radio: <b>v%VER%</b></p><p>Choose the new firmware file (<b>.bin</b>) and press Upload.</p>
<input type="file" id="f" accept=".bin"><br><button onclick="up()">UPLOAD</button>
<div id="bar"><div id="fill"></div></div><div id="msg"></div></div>
<div class="box"><h2>Radio settings</h2><p>Changes apply and save as soon as you pick them. (Theme and dial style show on the radio after you leave update mode.)</p>
<p id="clk"></p><button onclick="setclk()" style="font-size:14px;padding:8px 16px">SET RADIO CLOCK FROM THIS DEVICE</button>
<table id="st" style="margin:auto;text-align:left"></table><div id="smsg"></div>
<button onclick="rst()" style="margin-top:12px;font-size:14px;padding:8px 16px">RESTORE DEFAULT SETTINGS</button></div>
<div class="box"><h2>Presets</h2><p><a href="/presets.csv" download>Download presets.csv</a></p>
<p>Edit it in a spreadsheet (columns: slot, freq_khz, mode = FM / AM / LSB / USB; leave freq empty to clear a slot), then upload it back:</p>
<input type="file" id="p" accept=".csv,.txt"><br><button onclick="upp()">UPLOAD PRESETS</button><div id="pmsg"></div></div>
<div class="box"><h2>Backup</h2><p>Save all radio settings, presets and station names in one file, or restore them from one (after a USB re-flash, for example).</p>
<button onclick="bkp()" style="font-size:14px;padding:8px 16px">DOWNLOAD BACKUP</button><br><br><input type="file" id="bk" accept=".json"><br><button onclick="rsb()" style="font-size:14px;padding:8px 16px">RESTORE BACKUP</button><div id="bmsg"></div></div>
<div class="box"><h2>Clock &amp; weather</h2><p>With a saved home WiFi, the radio sets its clock and reads the outside temperature and weather every few minutes (choose how often above, or keep it connected all the time). Your location:</p>
<form method="POST" action="/clock"><input type="text" name="lat" value="%LAT%" placeholder="latitude"><br><input type="text" name="lon" value="%LON%" placeholder="longitude"><br><button type="submit">SAVE</button></form></div>
<div class="box"><h2>Station names</h2><p>One per line: frequency in MHz, a comma, a name of up to 8 letters, and optionally a comma and the city (for example <b>99.5,WXYZ,Springfield</b>; for a city only: <b>99.5,,Springfield</b>). The radio shows this name until the station sends its own, and it also remembers names it has decoded well.</p>
<textarea id="nm" rows="8" style="width:90%;background:#160f0a;color:#eedcb0;border:2px solid #b0863e"></textarea><br><button onclick="svn()" style="font-size:14px;padding:8px 16px">SAVE NAMES</button><div id="nmsg"></div></div>
<div class="box"><h2>Tune by name</h2><div id="nb">Save some station names above, then tap one here to tune the radio.</div></div>
<div class="box"><h2>Browser password</h2><p>Choose your own password (8 to 20 letters and numbers, no spaces). The sign-in name stays <b>radio</b>.</p>
<input id="pw" type="password" style="font-size:16px;padding:6px"> <button onclick="spw()" style="font-size:14px;padding:8px 16px">SAVE PASSWORD</button><div id="pmsg"></div></div>
%WIFIBOX%
<script>
var F=[['vol','Volume (0-30)','n',0,30],['bright','Screen brightness (1-10)','n',1,10],
['dim','Dim the screen after',['Off','15 sec','30 sec','1 min','2 min','5 min']],
['theme','Theme',['Autumn','Spring','Halloween','FRI 13','Shiba Inu','Holidays','Neon','Winter','Default','Summer','Sunset','Night Red','Night Green']],['dial','Dial style',['Classic','Graph (blood on FRI 13)','Signal trend']],
['scsp','Scope sweep speed',['Fine','Normal','Fast']],['ascan','Graph auto scan',['Off','Once per band','Every 30 s','Every 60 s','Live (non-stop)']],
['hwm','Hardware mute pin (try if sweeps chirp)',['Off','High = mute','Low = mute']],
['att','AGC / attenuator',['Auto','ATT 6','ATT 12','ATT 18','ATT 24','ATT 30','ATT 36']],
['amBw','AM filter bandwidth',['6.0k','4.0k','3.0k','2.0k','1.0k','1.8k','2.5k']],['ssbBw','SSB filter bandwidth',['1.2k','2.2k','3.0k','4.0k','0.5k','1.0k']],
['kflip','Knob direction',['Normal','Flipped']],['encd','Knob pulses per click',[[2,'2'],[4,'4'],[8,'8']]],
['blhi','Backlight polarity',['Low = on','High = on']],['bfoL','LSB fine-tune direction',['Normal','Flipped']],['bfoU','USB fine-tune direction',['Normal','Flipped']],
['chg','Charge sense',['Off','High = charging','Low = charging','Auto']],['batK','Battery voltage adjust (percent)','n',50,150],
['clka','Clock and weather WiFi',['Off','Sync every few minutes','Always connected']],['syncm','Sync every',[[0,'5 min'],[1,'10 min'],[2,'15 min'],[3,'30 min'],[4,'60 min']]],['saver','Screensaver after',['Off','2 min','5 min','10 min','15 min','30 min']],['unitf','Temperature units',['Celsius','Fahrenheit']],['aloc','Automatic location and time zone',['Off','On']],['rdsq','RDS accuracy',['Fast','Normal','Strict']],['seekl','Seek sensitivity',['Sensitive','Normal','Strict']],['fmsnd','FM sound',['Auto stereo','Always mono','Auto mono (weak signal)']],['swg','Shortwave station guide',['Off','On']],['tz','Time zone',['Eastern','Central','Mountain','Pacific','UTC']]];
function sset(k,v){var x=new XMLHttpRequest();x.open('POST','/settings');x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');
x.onload=function(){document.getElementById('smsg').textContent=x.responseText;};x.onerror=function(){document.getElementById('smsg').textContent='Connection error';};x.send(k+'='+encodeURIComponent(v));}
function setclk(){var d=new Date(),x=new XMLHttpRequest();x.open('POST','/time');x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');x.onload=function(){document.getElementById('smsg').textContent=x.responseText;sload();};x.send('epoch='+Math.floor(d.getTime()/1000)+'&lh='+d.getHours()+'&lm='+d.getMinutes());}
function sbuild(d){document.getElementById('clk').textContent='Radio time now: '+d.time+' ('+d.tsrc+')  |  Last clock/weather sync: '+d.sync+'  |  Temperature: '+d.wx;var t=document.getElementById('st');t.innerHTML='';F.forEach(function(f){var r=t.insertRow(),c1=r.insertCell(),c2=r.insertCell(),e;c1.textContent=f[1]+'  ';
if(f[2]==='n'){e=document.createElement('input');e.type='number';e.min=f[3];e.max=f[4];e.style.width='70px';e.value=d[f[0]];}
else{e=document.createElement('select');f[2].forEach(function(o,i){var op=document.createElement('option');if(Array.isArray(o)){op.value=o[0];op.text=o[1];}else{op.value=i;op.text=o;}e.appendChild(op);});e.value=d[f[0]];}
e.onchange=function(){sset(f[0],e.value);};c2.appendChild(e);});}
function sload(){var x=new XMLHttpRequest();x.open('GET','/settings');x.onload=function(){try{sbuild(JSON.parse(x.responseText));}catch(e){}};x.send();}
function rst(){if(confirm('Restore all radio settings to their defaults? (Stations, WiFi and touch calibration are kept.)')){var x=new XMLHttpRequest();x.open('POST','/settings');x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');x.onload=function(){document.getElementById('smsg').textContent=x.responseText;sload();};x.send('reset=1');}}
function lnm(){var x=new XMLHttpRequest();x.open('GET','/names.csv');x.onload=function(){var t=x.responseText;document.getElementById('nm').value=t;var h='';t.split('\n').forEach(function(l){var p=l.split(',');if(p.length>1&&p[0])h+='<button style="margin:3px;padding:8px 12px;font-size:14px" onclick="tn(\''+p[0]+'\')">'+p[1]+' '+p[0]+'</button>';});if(h)document.getElementById('nb').innerHTML=h;};x.send();}
function tn(f){var x=new XMLHttpRequest();x.open('POST','/tune');x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');x.onload=function(){document.getElementById('nmsg').textContent=x.responseText;};x.send('f='+f);}
function spw(){var x=new XMLHttpRequest();x.open('POST','/setpass');x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');x.onload=function(){document.getElementById('pmsg').textContent=x.responseText;};x.send('p='+encodeURIComponent(document.getElementById('pw').value));}
function svn(){var x=new XMLHttpRequest();x.open('POST','/names');x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');x.onload=function(){document.getElementById('nmsg').textContent=x.responseText;lnm();};x.send('names='+encodeURIComponent(document.getElementById('nm').value));}
function bkp(){var o={settings:null,presets:'',names:''};var m=document.getElementById('bmsg');
var g=function(u,cb){var x=new XMLHttpRequest();x.open('GET',u);x.onload=function(){cb(x.responseText);};x.onerror=function(){m.textContent='Connection error';};x.send();};
g('/settings',function(s){o.settings=JSON.parse(s);g('/presets.csv',function(p){o.presets=p;g('/names.csv',function(n){o.names=n;
var a=document.createElement('a');a.href=URL.createObjectURL(new Blob([JSON.stringify(o)],{type:'application/json'}));a.download='ats25x1-backup.json';a.click();m.textContent='Backup downloaded';});});});}
function rsb(){var f=document.getElementById('bk').files[0];var m=document.getElementById('bmsg');if(!f){m.textContent='Pick a backup file first';return;}
var r=new FileReader();r.onload=function(){var o;try{o=JSON.parse(r.result);}catch(e){m.textContent='That is not a backup file';return;}
var q=[];F.forEach(function(ff){if(o.settings&&o.settings[ff[0]]!==undefined)q.push(ff[0]+'='+encodeURIComponent(o.settings[ff[0]]));});
var post=function(u,body,cb){var x=new XMLHttpRequest();x.open('POST',u);x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');x.onload=cb;x.send(body);};
post('/settings',q.join('&'),function(){post('/names','names='+encodeURIComponent(o.names||''),function(){var d=new FormData();d.append('presets',new Blob([o.presets||'']),'presets.csv');var x=new XMLHttpRequest();x.open('POST','/presets');x.onload=function(){m.textContent='Backup restored';sload();lnm();};x.send(d);});});};
r.readAsText(f);}
sload();lnm();
function up(){var f=document.getElementById('f').files[0];var m=document.getElementById('msg');if(!f){m.textContent='Pick a .bin file first';return;}
var d=new FormData();d.append('firmware',f,f.name);var x=new XMLHttpRequest();x.open('POST','/update');
x.upload.onprogress=function(e){if(e.lengthComputable){document.getElementById('fill').style.width=(e.loaded*100/e.total)+'%';}};
x.onload=function(){m.textContent=x.responseText;};x.onerror=function(){m.textContent='Connection lost (the radio may be restarting).';};
m.textContent='Uploading... do not close this page';x.send(d);}
function upp(){var f=document.getElementById('p').files[0];var m=document.getElementById('pmsg');if(!f){m.textContent='Pick a .csv file first';return;}
var d=new FormData();d.append('presets',f,f.name);var x=new XMLHttpRequest();x.open('POST','/presets');
x.onload=function(){m.textContent=x.responseText;};x.onerror=function(){m.textContent='Connection error';};x.send(d);}
</script></body></html>)rawliteral";
static const char UPD_WIFI_AP[] PROGMEM = R"rawliteral(<div class="box"><h2>Home WiFi</h2><p>Save or change the home WiFi the radio uses for time, weather and this page. The radio joins it by itself. Leave the name empty and press Save to forget it.</p>
<form method="POST" action="/wifi"><input type="text" name="ssid" placeholder="WiFi name" maxlength="32"><br><input type="password" name="pass" placeholder="WiFi password" maxlength="63"><br><button type="submit">SAVE</button></form></div>)rawliteral";
static const char UPD_WIFI_STA[] PROGMEM = R"rawliteral(<div class="box"><p>The radio is connected through your home WiFi. To change or forget the saved home WiFi, tap RADIO WIFI on the radio.</p></div>)rawliteral";

static void updShow(const char *msg, uint16_t col) {
  txt(msg, 8, 168, 2, col, C_BG, ML_DATUM, 304);
}
static void updBar(uint8_t pct) {
  tft.drawRect(8, 180, 304, 12, C_BRASS);
  tft.fillRect(10, 182, 300, 8, C_AMBER_DK);
  tft.fillRect(10, 182, (300 * pct) / 100, 8, C_AMBER);
}
static void drawUpdate() {
  tft.fillScreen(C_BG);
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  txt("WIFI UPDATE   v" FW_VERSION, 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
  if (updSta) {
    txt("Radio is on your WiFi:", 8, 32, 2, C_CREAM, C_BG, ML_DATUM);
    txt(staSsid, 8, 50, 2, C_AMBER, C_BG, ML_DATUM);
    txt("1. Open in a browser:", 8, 72, 2, C_CREAM, C_BG, ML_DATUM);
    txt(updUrl, 8, 92, 4, C_AMBER, C_BG, ML_DATUM);
    char alt[40]; snprintf(alt, sizeof alt, "or http://%s", updIp);
    txt(alt, 8, 112, 2, C_DIM, C_BG, ML_DATUM);
    txt("2. Sign in:  user  radio   PIN:", 8, 132, 2, C_CREAM, C_BG, ML_DATUM);
    txt(updPass, 8, 152, 4, C_AMBER, C_BG, ML_DATUM);
    drawKey(2, 196, 100, 40, "RADIO WIFI", nullptr, false);
    drawKey(106, 196, 100, 40, "CANCEL", nullptr, false);
    drawKey(210, 196, 108, 40, "DONE", "RESTART", false);
  } else {
    txt("1. Join this WiFi:", 8, 32, 2, C_CREAM, C_BG, ML_DATUM);
    txt(updSsid, 8, 54, 4, C_AMBER, C_BG, ML_DATUM);
    txt("Password (new every time):", 8, 78, 2, C_CREAM, C_BG, ML_DATUM);
    txt(updPass, 8, 100, 4, C_AMBER, C_BG, ML_DATUM);
    txt("2. Then open in a browser:", 8, 126, 2, C_CREAM, C_BG, ML_DATUM);
    txt(updUrl, 8, 148, 4, C_AMBER, C_BG, ML_DATUM);
    drawKey(2, 196, 156, 40, "CANCEL", nullptr, false);
    drawKey(162, 196, 156, 40, "DONE", "RESTART", false);
  }
  updShow("WAITING FOR UPLOAD", C_CREAM);
  updBar(0);
}
static void onUpdateUpload() {
  HTTPUpload &up = webSrv.upload();
  updLastReq = millis();
  if (!authOk() || screen != SCR_UPDATE) { updFailed = true; return; }          // wrong or missing PIN (or update mode not open): ignore the data
  if (up.status == UPLOAD_FILE_START) {
    updFailed = false; updFirst = true; updWritten = 0; updPct = 255;
    updTotal = webSrv.clientContentLength();
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) updFailed = true;
    updShow("RECEIVING...", C_AMBER);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (updFirst) {
      updFirst = false;
      if (up.currentSize == 0 || up.buf[0] != 0xE9) { updFailed = true; Update.abort(); }   // not an ESP32 app image
    }
    if (!updFailed) {
      if (Update.write(up.buf, up.currentSize) != up.currentSize) { updFailed = true; Update.abort(); }
      else updWritten += up.currentSize;
    }
    if (!updFailed && updTotal > 0) {
      uint32_t pc = (uint32_t)(((uint64_t)updWritten * 100ULL) / updTotal);
      if (pc > 100) pc = 100;
      if (pc != updPct && (pc % 2) == 0) {
        updPct = (uint8_t)pc;
        char m[24]; snprintf(m, sizeof m, "RECEIVING %u%%", updPct);
        updShow(m, C_AMBER);
        updBar(updPct);
      }
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (!updFailed) {
      if (updWritten < 200000UL) { updFailed = true; Update.abort(); }                    // far too small to be a real image
      else if (!Update.end(true)) updFailed = true;
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    updFailed = true;
  }
}
static void onUpdateDone() {
  if (needAuth()) return;
  if (screen != SCR_UPDATE) { webSrv.send(403, "text/plain", "To update the firmware, tap MENU > WIFI > BROWSER UPDATE on the radio first, then upload again."); return; }
  webSrv.sendHeader("Connection", "close");
  if (updFailed || Update.hasError()) webSrv.send(500, "text/plain", "UPDATE FAILED. The radio keeps its old firmware. Check you chose firmware.bin and try again.");
  else webSrv.send(200, "text/plain", "UPDATE OK. The radio is restarting. You can close this page.");
  updDone = true;
  updDoneAt = millis();
  if (updFailed || Update.hasError()) updShow("FAILED - OLD FIRMWARE KEPT", C_RED);
  else { updShow("DONE - RESTARTING...", C_GREEN); updBar(100); }
}
// ---- presets as CSV (download / upload through the update page) ----
static char presBuf[3072];
static uint16_t presLen = 0;
static bool presBad = false;
static int presCount = 0;
static bool eqi(const char *a, const char *b) {
  while (*a && *b) { char x = *a++, y = *b++; if (x >= 'a' && x <= 'z') x -= 32; if (y >= 'a' && y <= 'z') y -= 32; if (x != y) return false; }
  return *a == 0 && *b == 0;
}
static int parsePresets(char *buf) {
  MemSlot tmp[MEM_SLOTS];
  memcpy(tmp, mems, sizeof tmp);
  int n = 0;
  char *save = nullptr;
  for (char *line = strtok_r(buf, "\r\n", &save); line; line = strtok_r(nullptr, "\r\n", &save)) {
    char *c1 = strchr(line, ',');
    if (!c1) continue;
    char *c2 = strchr(c1 + 1, ',');
    *c1 = 0;
    int slot = atoi(line);
    if (slot < 1 || slot > MEM_SLOTS) continue;            // also skips the header line
    char *fs = c1 + 1;
    char *ms = (char *)"";
    if (c2) { *c2 = 0; ms = c2 + 1; }
    while (*ms == ' ') ms++;
    for (char *e = ms + strlen(ms); e > ms && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
    while (*fs == ' ' || *fs == '\t') fs++;
    if (*fs == 0) { tmp[slot - 1].used = 0; n++; continue; }     // blank frequency clears the slot
    double khz = atof(fs);
    if (khz <= 0) continue;                                      // garbage: ignore this line
    uint32_t hz = (uint32_t)(khz * 1000.0 + 0.5);
    uint8_t m;
    if (eqi(ms, "FM")) m = M_FM;
    else if (eqi(ms, "AM")) m = M_AM;
    else if (eqi(ms, "LSB")) m = M_LSB;
    else if (eqi(ms, "USB")) m = M_USB;
    else m = (hz >= 64000000UL && hz <= 108000000UL) ? M_FM : M_AM;
    bool ok = (m == M_FM) ? (hz >= 64000000UL && hz <= 108000000UL) : (hz >= 100000UL && hz <= 30000000UL);
    if (!ok) continue;
    tmp[slot - 1].fHz = hz;
    tmp[slot - 1].mode = m;
    tmp[slot - 1].band = bandForFreq(hz, m);
    tmp[slot - 1].used = 1;
    n++;
  }
  if (n) { memcpy(mems, tmp, sizeof tmp); saveMems(); }
  return n;
}
static void onPresetsGet() {
  if (needAuth()) return;
  String csv = "slot,freq_khz,mode\r\n";
  for (uint8_t i = 0; i < MEM_SLOTS; i++) {
    char line[48];
    if (mems[i].used) snprintf(line, sizeof line, "%u,%lu.%03lu,%s\r\n", i + 1, (unsigned long)(mems[i].fHz / 1000UL), (unsigned long)(mems[i].fHz % 1000UL), MODE_NAMES[mems[i].mode]);
    else snprintf(line, sizeof line, "%u,,\r\n", i + 1);
    csv += line;
  }
  webSrv.sendHeader("Content-Disposition", "attachment; filename=presets.csv");
  webSrv.send(200, "text/csv", csv);
}
static void onPresetsUpload() {
  HTTPUpload &up = webSrv.upload();
  updLastReq = millis();
  if (!authOk()) { presBad = true; return; }
  if (up.status == UPLOAD_FILE_START) { presLen = 0; presBad = false; presCount = 0; }
  else if (up.status == UPLOAD_FILE_WRITE) {
    if ((size_t)presLen + up.currentSize < sizeof(presBuf) - 1) { memcpy(presBuf + presLen, up.buf, up.currentSize); presLen += up.currentSize; }
    else presBad = true;
  } else if (up.status == UPLOAD_FILE_END) {
    if (!presBad) { presBuf[presLen] = 0; presCount = parsePresets(presBuf); }
  }
}
static void onPresetsDone() {
  if (needAuth()) return;
  char m[64];
  if (presBad) snprintf(m, sizeof m, "File too large - nothing changed.");
  else if (presCount <= 0) snprintf(m, sizeof m, "No valid lines found - nothing changed.");
  else snprintf(m, sizeof m, "OK: %d preset lines applied.", presCount);
  webSrv.send(presCount > 0 && !presBad ? 200 : 400, "text/plain", m);
  if (presCount > 0 && !presBad) updShow("PRESETS UPDATED", C_GREEN);
}
static void onRoot() {
  if (needAuth()) return;
  String pg(UPD_PAGE);
  pg.replace("%VER%", FW_VERSION);
  pg.replace("%LAT%", wxLat);
  pg.replace("%LON%", wxLon);
  pg.replace("%WIFIBOX%", UPD_WIFI_AP);
  webSrv.send(200, "text/html", pg);
}
// ---- radio settings over the web (same options as the on-radio menu) ----
static void onPassSet() {
  if (needAuth()) return;
  String p = webSrv.arg("p");
  if (p.length() < 8 || p.length() > 20) { webSrv.send(400, "text/plain", "Use 8 to 20 characters."); return; }
  for (size_t i = 0; i < p.length(); i++) if ((unsigned char)p.c_str()[i] < 33 || (unsigned char)p.c_str()[i] > 126) { webSrv.send(400, "text/plain", "No spaces or special symbols, please."); return; }
  p.toCharArray(webPin, sizeof webPin);
  prefs.putString("pin", webPin);
  webSrv.send(200, "text/plain", "Saved. Your browser will ask you to sign in again with the new password.");
}
static void onTune() {
  if (needAuth()) return;
  float mhz = atof(webSrv.arg("f").c_str());
  const Band &fb = bands[BAND_FM];
  uint32_t hz = (uint32_t)lroundf(mhz * 100.0f) * 10000UL;
  if (hz < fb.minHz || hz > fb.maxHz) { webSrv.send(400, "text/plain", "Not an FM frequency."); return; }
  if (screen != SCR_MAIN) { webSrv.send(409, "text/plain", "Open the main screen on the radio first."); return; }
  if (mode != M_FM) selectBand(BAND_FM);
  fHz = hz;
  tuneRadio();
  dirty |= D_ALL;
  markSave();
  webSrv.send(200, "text/plain", "Tuned.");
}
static void onNamesGet() {
  if (needAuth()) return;
  String o;
  for (int i = 0; i < NAME_MAX; i++) {
    if (!names[i].n[0]) continue;
    char l[56];
    const char *cy = cityFor((uint32_t)names[i].f * 10000UL);
    if (cy) snprintf(l, sizeof l, "%u.%02u,%s,%s\n", (unsigned)(names[i].f / 100), (unsigned)(names[i].f % 100), names[i].n, cy);
    else snprintf(l, sizeof l, "%u.%02u,%s\n", (unsigned)(names[i].f / 100), (unsigned)(names[i].f % 100), names[i].n);
    o += l;
  }
  for (int i = 0; i < CITY_MAX; i++) {                          // cities of stations that have no name line
    if (!cities[i].c[0]) continue;
    bool has = false;
    for (int k = 0; k < NAME_MAX; k++) if (names[k].f == cities[i].f && names[k].n[0]) has = true;
    if (has) continue;
    char l[40];
    snprintf(l, sizeof l, "%u.%02u,,%s\n", (unsigned)(cities[i].f / 100), (unsigned)(cities[i].f % 100), cities[i].c);
    o += l;
  }
  webSrv.send(200, "text/plain", o);
}
static void onNamesSave() {
  if (needAuth()) return;
  String t = webSrv.arg("names");
  memset(names, 0, sizeof names);
  memset(cities, 0, sizeof cities);
  int n = 0, nc = 0;
  const char *p = t.c_str();
  while (*p) {
    float mhz = atof(p);
    const char *c = strchr(p, ',');
    const char *e = p;
    while (*e && *e != '\n' && *e != '\r') e++;
    if (c && c < e && mhz > 60.0f && mhz < 110.0f) {
      c++;
      while (c < e && *c == ' ') c++;
      const char *c2 = c;
      while (c2 < e && *c2 != ',') c2++;                              // end of the name; an optional city follows the next comma
      char nm[9];
      int k = 0;
      while (c < c2 && k < 8) { if (*c >= 32 && *c < 127) nm[k++] = *c; c++; }
      while (k > 0 && nm[k - 1] == ' ') k--;
      nm[k] = 0;
      char cy[17];
      int ck = 0;
      if (c2 < e) {
        const char *q = c2 + 1;
        while (q < e && *q == ' ') q++;
        while (q < e && ck < 16) { if (*q >= 32 && *q < 127 && *q != ',') cy[ck++] = *q; q++; }
        while (ck > 0 && cy[ck - 1] == ' ') ck--;
      }
      cy[ck] = 0;
      uint16_t ff = (uint16_t)lroundf(mhz * 100.0f);
      if (k && n < NAME_MAX) { names[n].f = ff; names[n].user = 1; strncpy(names[n].n, nm, 8); n++; }
      if (ck && nc < CITY_MAX) { cities[nc].f = ff; strncpy(cities[nc].c, cy, 16); nc++; }
    }
    p = e;
    while (*p == '\n' || *p == '\r') p++;
  }
  namesSave();
  citiesSave();
  if (mode == M_FM) resetRds();
  dirty |= D_INFO;
  char m[40];
  snprintf(m, sizeof m, "Saved %d station names.", n);
  webSrv.send(200, "text/plain", m);
}
static void onSettingsGet() {
  if (needAuth()) return;
  char tb[16] = "not set";
  int cm = clockMinutes();
  if (cm >= 0) { int h12 = (cm / 60) % 12; if (h12 == 0) h12 = 12; snprintf(tb, sizeof tb, "%d:%02d %s", h12, cm % 60, (cm / 60) >= 12 ? "PM" : "AM"); }
  char wxs[32] = "none";
  if (wxValid) snprintf(wxs, sizeof wxs, "%d F / %d C", (int)lroundf(wxTempC * 9.0f / 5.0f + 32.0f), (int)lroundf(wxTempC));
  const char *tsrc = timeSynced ? "internet or this device" : "no clock yet";
  char j[2200];
  snprintf(j, sizeof j,
    "{\"vol\":%u,\"bright\":%u,\"dim\":%u,\"theme\":%u,\"dial\":%u,\"att\":%u,\"amBw\":%u,\"ssbBw\":%u,\"batK\":%d,"
    "\"chg\":%u,\"kflip\":%u,\"encd\":%u,\"blhi\":%u,\"bfoL\":%u,\"bfoU\":%u,\"clka\":%u,\"unitf\":%u,\"tz\":%u,\"scsp\":%u,\"ascan\":%u,\"hwm\":%u,\"syncm\":%u,\"saver\":%u,\"aloc\":%u,\"rdsq\":%u,\"seekl\":%u,\"fmsnd\":%u,\"swg\":%u,\"time\":\"%s\",\"tsrc\":\"%s\",\"sync\":\"%s\",\"wx\":\"%s\"}",
    vol, bright, dimIdx, theme, (dialStyle == 3 ? 2 : dialStyle), attIdx, amBwIdx, ssbBwIdx, (int)lroundf(batScale * 100.0f),
    chgMode, knobFlip ? 1 : 0, encDiv, blActiveHigh ? 1 : 0, bfoFlipL ? 1 : 0, bfoFlipU ? 1 : 0, clkAuto, unitsF, tzIdx, scSpeed, anScan, hwMuteMode, syncIdx, saverIdx, autoLoc ? 1 : 0, rdsQ, seekLvl, fmSnd, swGuide, tb, tsrc, syInfo, wxs);
  webSrv.send(200, "application/json", j);
}
static bool argInt(const char *k, int lo, int hi, int &out) {
  if (!webSrv.hasArg(k)) return false;
  int v = webSrv.arg(k).toInt();
  if (v < lo || v > hi) return false;
  out = v;
  return true;
}
static void onSettingsSave() {
  if (needAuth()) return;
  int v;
  if (webSrv.hasArg("reset")) {                                    // defaults (stations, WiFi, calibration are kept)
    bright = 8; nightDim = 0; dimIdx = 3; theme = THEME_DEFAULT; dialStyle = 0; scSpeed = 1; anScan = 3; hwMuteMode = 0; attIdx = 0; amBwIdx = 1; ssbBwIdx = 1; batScale = 1.0f;
    chgMode = 3; knobFlip = (ENC_FLIP_DEFAULT != 0); encDiv = ENC_STEPS_DEFAULT; blActiveHigh = (BL_ACTIVE_HIGH_DEFAULT != 0);
    bfoFlipL = false; bfoFlipU = false; clkAuto = 2; syncIdx = 0; saverIdx = 0; autoLoc = true; seekLvl = 1; fmSnd = 0; swGuide = 1; rdsQ = 1; unitsF = 1; tzIdx = 0; vol = 18; muted = false;
    applyTheme(theme); blSet(bright); applyGain(); applyVolume(); pollCharge();
    setenv("TZ", TZ_STR[tzIdx], 1); tzset();
    saveSettings();
    webSrv.send(200, "text/plain", "All radio settings restored to defaults.");
    return;
  }
  if (argInt("vol", 0, VOL_MAX, v))   { vol = (uint8_t)v; muted = false; applyVolume(); }
  if (argInt("bright", 1, 10, v))     { bright = (uint8_t)v; blSet(bright); }
  if (argInt("dim", 0, 5, v))         dimIdx = (uint8_t)v;
  if (argInt("theme", 0, NTHEMES - 1, v)) { theme = (uint8_t)v; applyTheme(theme); }
  if (argInt("dial", 0, 2, v))        { dialStyle = (uint8_t)(v == 2 ? 3 : v); }
  if (argInt("scsp", 0, 2, v))        scSpeed = (uint8_t)v;
  if (argInt("ascan", 0, 4, v))       { anScan = (uint8_t)v; bgNext = millis() + 2000; }
  if (argInt("hwm", 0, 2, v))         { hwMuteMode = (uint8_t)v; hwMute(false); }
  if (argInt("att", 0, 6, v))         { attIdx = (uint8_t)v; applyGain(); }
  if (argInt("amBw", 0, 6, v))        { amBwIdx = (uint8_t)v; if (mode == M_AM) rx.setBandwidth(amBwIdx, 1); }
  if (argInt("ssbBw", 0, 5, v))       {
    ssbBwIdx = (uint8_t)v;
#if SSB_ENABLED
    if (mode >= M_LSB && ssbLoaded) rx.setSSBConfig(ssbBwIdx, 1, 0, 1, 0, 1);
#endif
  }
  if (argInt("batK", 50, 150, v))     batScale = v / 100.0f;
  if (argInt("chg", 0, 3, v))         { chgMode = (uint8_t)v; pollCharge(); }
  if (argInt("kflip", 0, 1, v))       knobFlip = (v != 0);
  if (argInt("encd", 2, 8, v) && (v == 2 || v == 4 || v == 8)) { encDiv = (uint8_t)v; noInterrupts(); encAcc = 0; interrupts(); }
  if (argInt("blhi", 0, 1, v))        { blActiveHigh = (v != 0); blSet(bright); }
  if (argInt("bfoL", 0, 1, v))        { bfoFlipL = (v != 0); if (mode == M_LSB) tuneRadio(); }
  if (argInt("bfoU", 0, 1, v))        { bfoFlipU = (v != 0); if (mode == M_USB) tuneRadio(); }
  if (argInt("clka", 0, 2, v))        { clkAuto = (uint8_t)v; if (clkAuto) syncNextAt = millis() + 1500; }
  if (argInt("syncm", 0, 4, v))       syncIdx = (uint8_t)v;
  if (argInt("aloc", 0, 1, v))        { autoLoc = (v != 0); if (autoLoc) { locDone = false; syncNextAt = millis() + 1500; } }
  if (argInt("seekl", 0, 2, v))       seekLvl = (uint8_t)v;
  if (argInt("fmsnd", 0, 2, v))       { fmSnd = (uint8_t)v; applyFmSound(); }
  if (argInt("swg", 0, 1, v))         { swGuide = (uint8_t)v; dirty |= D_INFO; }
  if (argInt("rdsq", 0, 2, v))        { rdsQ = (uint8_t)v; if (mode == M_FM) { rx.setRdsConfig(1, (uint8_t)(2 - rdsQ), (uint8_t)(2 - rdsQ), (uint8_t)(2 - rdsQ), (uint8_t)(2 - rdsQ)); } }
  if (argInt("saver", 0, 5, v))       saverIdx = (uint8_t)v;
  if (argInt("unitf", 0, 1, v))       unitsF = (uint8_t)v;
  if (argInt("tz", 0, 4, v))          { autoLoc = false; tzIdx = (uint8_t)v; setenv("TZ", TZ_STR[tzIdx], 1); tzset(); }
  saveSettings();
  webSrv.send(200, "text/plain", "Saved.");
}
static void onTimeSet() {                         // the page sends this device's clock: epoch seconds + local hour/minute
  if (needAuth()) return;
  if (!webSrv.hasArg("epoch") || !webSrv.hasArg("lh") || !webSrv.hasArg("lm")) { webSrv.send(400, "text/plain", "Missing time."); return; }
  long long ep = atoll(webSrv.arg("epoch").c_str());
  int lh = webSrv.arg("lh").toInt(), lm = webSrv.arg("lm").toInt();
  if (ep < 1700000000LL || lh < 0 || lh > 23 || lm < 0 || lm > 59) { webSrv.send(400, "text/plain", "That time does not look right."); return; }
  struct timeval tv;
  tv.tv_sec = (time_t)ep;
  tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
  int best = -1;                                                    // find the US zone whose local time matches this device
  for (int k = 0; k < 5 && best < 0; k++) {
    int z = (tzIdx + k) % 5;
    setenv("TZ", TZ_STR[z], 1);
    tzset();
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    int diff = (tmv.tm_hour * 60 + tmv.tm_min) - (lh * 60 + lm);
    if (diff < 0) diff = -diff;
    if (diff > 720) diff = 1440 - diff;
    if (diff <= 1) best = z;
  }
  if (best < 0) best = 4;                                           // not a US zone: show UTC
  tzIdx = (uint8_t)best;
  setenv("TZ", TZ_STR[tzIdx], 1);
  tzset();
  timeSynced = true;
  dirty |= D_CLOCK;
  saveSettings();
  saveClock();
  snprintf(syInfo, sizeof syInfo, "clock set from the browser");
  char m[64];
  snprintf(m, sizeof m, "Clock set. Time zone: %s.", TZ_NAMES[tzIdx]);
  webSrv.send(200, "text/plain", m);
}
static void onClockSave() {
  if (needAuth()) return;
  String la = webSrv.arg("lat"), lo = webSrv.arg("lon");
  float fa = la.toFloat(), fo = lo.toFloat();
  if (la.length() == 0 || lo.length() == 0 || la.length() > 10 || lo.length() > 10 || fa < -90 || fa > 90 || fo < -180 || fo > 180) {
    webSrv.send(400, "text/plain", "Please enter a latitude (-90 to 90) and longitude (-180 to 180), for example 48.85 and 2.35.");
    return;
  }
  autoLoc = false;                                                 // typed coordinates win over the automatic location
  saveSettings();
  la.toCharArray(wxLat, sizeof wxLat);
  lo.toCharArray(wxLon, sizeof wxLon);
  prefs.putString("lat", la);
  prefs.putString("lon", lo);
  webSrv.send(200, "text/plain", "Saved. The radio will use this location the next time it syncs.");
}
static void onWifiSave() {
  if (needAuth()) return;
  String ssid = webSrv.arg("ssid"), pass = webSrv.arg("pass");
  if (ssid.length() > 32 || pass.length() > 63) { webSrv.send(400, "text/plain", "WiFi name or password too long."); return; }
  if (ssid.length() == 0) {
    prefs.remove("wssid");
    prefs.remove("wpass");
    wifiSaved = false;
    webSrv.send(200, "text/plain", "Home WiFi forgotten. You can close this page.");
    if (screen != SCR_UPDATE) wifiNewCreds = true;
  } else {
    prefs.putString("wssid", ssid);
    prefs.putString("wpass", pass);
    wifiSaved = true;
    if (screen == SCR_UPDATE) webSrv.send(200, "text/plain", "Saved. On the radio tap CANCEL, then open BROWSER UPDATE again. It will join your home WiFi.");
    else { webSrv.send(200, "text/plain", "Saved. The radio is joining that WiFi now - this page will stop answering until you open mika-ats25x1.local again."); wifiNewCreds = true; }
  }
}
static void webRoutes() {
  if (!updRoutes) {
    webSrv.on("/", HTTP_GET, onRoot);
    webSrv.on("/update", HTTP_POST, onUpdateDone, onUpdateUpload);
    webSrv.on("/presets.csv", HTTP_GET, onPresetsGet);
    webSrv.on("/presets", HTTP_POST, onPresetsDone, onPresetsUpload);
    webSrv.on("/wifi", HTTP_POST, onWifiSave);
    webSrv.on("/clock", HTTP_POST, onClockSave);
    webSrv.on("/time", HTTP_POST, onTimeSet);
    webSrv.on("/setpass", HTTP_POST, onPassSet);
    webSrv.on("/tune", HTTP_POST, onTune);
    webSrv.on("/names.csv", HTTP_GET, onNamesGet);
    webSrv.on("/names", HTTP_POST, onNamesSave);
    webSrv.on("/settings", HTTP_GET, onSettingsGet);
    webSrv.on("/settings", HTTP_POST, onSettingsSave);
    updRoutes = true;
  }
}
static void webStartNormal() {                                      // the settings page is also served while the radio is just listening
  webRoutes();
  MDNS.begin("mika-ats25x1");
  webSrv.begin();
  webOn = true;
}
static void webStopNormal() {
  webSrv.close();
  MDNS.end();
  webOn = false;
}
static void startUpdateScreen() {
  batLoadEvent();
  saveSettings();
  audioSweepMute(true);                                             // no static from the radio chip while WiFi and flash writing run
  if (dialOk) { dialSpr.deleteSprite(); dialOk = false; }           // free RAM for WiFi
  tickAllowed = false;
  tickFree();
  if (updRoutes) webSrv.close();                                    // switching between home WiFi and radio WiFi
  webOn = false;
  MDNS.end();
  syState = SY_IDLE;
  wifiUp = false;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  snprintf(updPass, sizeof updPass, "%s", webPin);
  updSta = false;
  updIp[0] = 0;
  String ss = prefs.getString("wssid", "");
  String pp = prefs.getString("wpass", "");
  ss.toCharArray(staSsid, sizeof staSsid);
  pp.toCharArray(staPass, sizeof staPass);
  screen = SCR_UPDATE;
  if (staSsid[0] && !updForceAp) {                                  // try your home WiFi first
    tft.fillScreen(C_BG);
    txt("CONNECTING TO HOME WIFI...", 160, 100, 2, C_CREAM, C_BG, MC_DATUM);
    txt(staSsid, 160, 124, 2, C_AMBER, C_BG, MC_DATUM);
    WiFi.mode(WIFI_STA);
    WiFi.begin(staSsid, staPass);
    WiFi.setTxPower(WIFI_POWER_11dBm);                              // weaker WiFi transmitter = less buzz in the speaker
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) delay(200);
    if (WiFi.status() == WL_CONNECTED) {
      updSta = true;
      snprintf(updIp, sizeof updIp, "%s", WiFi.localIP().toString().c_str());
      snprintf(updUrl, sizeof updUrl, "http://mika-ats25x1.local");
      MDNS.begin("mika-ats25x1");
    } else {
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      txt("HOME WIFI NOT FOUND - USING RADIO WIFI", 160, 160, 2, C_RED, C_BG, MC_DATUM);
      delay(1800);
    }
  }
  updForceAp = false;
  if (!updSta) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(updSsid, updPass, 1, 0, 1);                         // channel 1, visible, ONE client at a time
    WiFi.setTxPower(WIFI_POWER_8_5dBm);                             // keep this close to the radio: weaker transmitter = less buzz in the speaker
    snprintf(updUrl, sizeof updUrl, "http://%s", WiFi.softAPIP().toString().c_str());
  }
  webRoutes();
  webSrv.begin();
  updFailed = false; updFirst = true; updDone = false; updWritten = 0; updTotal = 0; updPct = 255;
  updLastReq = millis();
  drawUpdate();
}
static void cancelUpdate(bool restart) {
  saveSettings();
  saveClock();
  if (restart) ESP.restart();                                       // DONE: clean exit, WiFi off, normal firmware back
  webSrv.close();                                                   // CANCEL: close update mode and go straight back to the radio screen
  MDNS.end();
  webOn = false;
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiUp = false;
  syState = SY_IDLE;
  updSta = false; updForceAp = false;
  uiSpritesBack();
  audioSweepMute(false);                                            // sound back on
  lastActivity = millis();
  enterMain();
}
static void updService() {
  webSrv.handleClient();
  if (millis() - updLastReq > UPD_TIMEOUT_MS) cancelUpdate(false);       // auto-close after 10 idle minutes
  if (updDone && millis() - updDoneAt > 1500) {
    if (!updFailed && !Update.hasError()) { delay(300); ESP.restart(); }
    updDone = false;                                                 // failed: stay on the screen so you can retry
  }
}


// ================================================================ SCOPE (band sweep + waterfall)
// The Si4732 has no spectrum output, so this tunes step by step across the band and reads the
// signal strength at each step. It is NOT real time (a sweep takes a few seconds) and the audio is
// muted while the scope is open. Tap a peak to tune it.
#define SC_W      300           // pixels wide
#define SC_ROWS   48            // waterfall history rows (2 px each)
#define SC_SPEC_Y 26
#define SC_SPEC_H 44
#define SC_WF_Y   76
static uint8_t  scRow[SC_W], scHist[SC_ROWS][SC_W];
static uint16_t scPal[64];
static uint16_t scBuf[SC_W * 2];
static uint16_t scN = 1, scIdx = 0, scColW = 1, scX0 = 0, scMark = 0, scRows = 0;
static uint32_t scMin = 0, scStep = 1000;
static bool     scRun = true;
static uint32_t scMsgUntil = 0;
static char     scMsg[20] = "";

static void scopePalette() {                      // dark -> accent -> bright, from the current theme
  const uint8_t *lo = THEMES[theme][0], *mid = THEMES[theme][SC_MID[theme]], *hi = THEMES[theme][SC_HI[theme]];
  for (int i = 0; i < 64; i++) {
    float t = i / 63.0f, k;
    uint8_t r, g, b;
    if (t < 0.5f) {
      k = t * 2;
      r = (uint8_t)(lo[0] + (mid[0] - lo[0]) * k); g = (uint8_t)(lo[1] + (mid[1] - lo[1]) * k); b = (uint8_t)(lo[2] + (mid[2] - lo[2]) * k);
    } else {
      k = (t - 0.5f) * 2;
      r = (uint8_t)(mid[0] + (hi[0] - mid[0]) * k); g = (uint8_t)(mid[1] + (hi[1] - mid[1]) * k); b = (uint8_t)(mid[2] + (hi[2] - mid[2]) * k);
    }
    scPal[i] = RGB565(r, g, b);
  }
}
static void scopeAxis(char *o, size_t n, uint32_t hz) {
  if (hz >= 1000000UL) snprintf(o, n, "%.1fM", hz / 1e6);
  else snprintf(o, n, "%luk", (unsigned long)(hz / 1000UL));
}
static const uint16_t SC_MAXPTS[3] = {300, 150, 75};   // fine / normal / fast: most points per sweep
static void scopeInit() {
  const Band &b = bands[bandIdx];
  uint32_t span = b.maxHz - b.minHz;
  uint32_t base = (mode == M_FM) ? 200000UL : (mode == M_AM ? b.stepHz : 1000UL);
  scStep = base;
  while (span / scStep + 1 > SC_MAXPTS[scSpeed]) scStep += base;
  scMin = b.minHz;
  scN = (uint16_t)(span / scStep + 1);
  scColW = SC_W / scN; if (scColW < 1) scColW = 1;
  scX0 = (SC_W - scColW * scN) / 2;
  uint32_t m = (fHz > scMin) ? (fHz - scMin + scStep / 2) / scStep : 0;
  scMark = (uint16_t)(m >= scN ? scN - 1 : m);
  scIdx = 0; scRows = 0; scRun = true;
  memset(scRow, 0, sizeof scRow);
  memset(scHist, 0, sizeof scHist);
}
static void scopeHeader() {
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  char s[32];
  snprintf(s, sizeof s, "SCOPE  %s", bands[bandIdx].name);
  txt(s, 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
  if (scMsgUntil && millis() < scMsgUntil) txt(scMsg, 312, 10, 2, C_CREAM, C_PANEL, MR_DATUM, 130);
  else txt(scRun ? "SWEEPING" : "PAUSED", 312, 10, 2, scRun ? C_GREEN : C_RED, C_PANEL, MR_DATUM, 130);
}
static void scopeDrawWater() {
  for (uint16_t r = 0; r < scRows; r++) {
    for (int i = 0; i < SC_W; i++) scBuf[i] = scPal[0];
    for (uint16_t i = 0; i < scN; i++) {
      uint16_t col = scPal[scHist[r][i] > 63 ? 63 : scHist[r][i]];
      for (uint16_t k = 0; k < scColW; k++) scBuf[scX0 + i * scColW + k] = col;
    }
    memcpy(&scBuf[SC_W], scBuf, SC_W * sizeof(uint16_t));
    tft.pushImage(10, SC_WF_Y + r * 2, SC_W, 2, scBuf);
  }
  // marker line over the waterfall at the tuned frequency
  tft.drawFastVLine(10 + scX0 + scMark * scColW + scColW / 2, SC_WF_Y, SC_ROWS * 2, C_RED);
}
static void drawScope() {
  tft.fillScreen(C_BG);
  scopeHeader();
  tft.fillRect(8, SC_SPEC_Y - 2, 304, SC_SPEC_H + 4, C_KEY_LO);
  tft.fillRect(10, SC_SPEC_Y, SC_W, SC_SPEC_H, C_BG);
  tft.fillRect(8, SC_WF_Y - 2, 304, SC_ROWS * 2 + 4, C_KEY_LO);
  tft.fillRect(10, SC_WF_Y, SC_W, SC_ROWS * 2, scPal[0]);
  char a[12], c[12], d[12];
  const Band &b = bands[bandIdx];
  scopeAxis(a, sizeof a, b.minHz);
  scopeAxis(c, sizeof c, (b.minHz + b.maxHz) / 2);
  scopeAxis(d, sizeof d, b.maxHz);
  txt(a, 10, 180, 1, C_CREAM, C_BG, ML_DATUM);
  txt(c, 160, 180, 1, C_CREAM, C_BG, MC_DATUM);
  txt(d, 310, 180, 1, C_CREAM, C_BG, MR_DATUM);
  txt("tap a signal to tune it", 160, 190, 1, C_DIM, C_BG, MC_DATUM);
  drawKey(2, 196, 76, 40, scRun ? "PAUSE" : "RUN", nullptr, false);
  drawKey(82, 196, 76, 40, "CLEAR", nullptr, false);
  drawKey(162, 196, 76, 40, "STORE", "PEAKS", false);
  drawKey(242, 196, 76, 40, "BACK", nullptr, false);
  scopeDrawWater();
}
static void enterScope() {
  screen = SCR_SCOPE;
  audioSweepMute(true);                                 // sweeping is noisy: total silence while the scope is open
#if SSB_ENABLED
  if (mode >= M_LSB) rx.setSSBBfo(0);
#endif
  scopePalette();
  scopeInit();
  drawScope();
}
static void exitScope(bool tuneHere) {
  if (tuneHere) markSave();
  tuneRadio();                                          // back to the (possibly new) frequency
  delay(80);                                            // let the receiver settle so no chirp leaks out
  audioSweepMute(false);
  enterMain();
}
static void anCapture() {                         // keep the latest sweep for the graph dial
  uint16_t n = scN > 300 ? 300 : scN;
  memcpy(anRow, scRow, n);
  anN = n; anMin = scMin; anStep = scStep; anBand = bandIdx; anFm = (mode == M_FM); anValid = true;
  if (dialStyle) dirty |= D_DIAL;
}
static void scopeStep() {
  if (!scRun) return;
  uint32_t f = scMin + (uint32_t)scIdx * scStep;
  if (mode == M_FM) rx.setFrequency((uint16_t)(f / 10000UL));
  else rx.setFrequency((uint16_t)(f / 1000UL));
  rx.getCurrentReceivedSignalQuality();
  uint8_t r = rx.getCurrentRSSI();
  if (r > 63) r = 63;
  scRow[scIdx] = r;
  int x = 10 + scX0 + scIdx * scColW;
  int h = (r * SC_SPEC_H) / 63;
  tft.fillRect(x, SC_SPEC_Y, scColW, SC_SPEC_H - h, C_BG);
  if (h > 0) tft.fillRect(x, SC_SPEC_Y + SC_SPEC_H - h, scColW, h, (scIdx == scMark) ? C_RED : C_AMBER);
  scIdx++;
  if (scIdx >= scN) {
    scIdx = 0;
    memmove(scHist[1], scHist[0], (size_t)(SC_ROWS - 1) * SC_W);
    memcpy(scHist[0], scRow, SC_W);
    anCapture();
    if (scRows < SC_ROWS) scRows++;
    scopeDrawWater();
  }
}
static void scopeMsg(const char *m) {
  strncpy(scMsg, m, sizeof(scMsg) - 1);
  scMsg[sizeof(scMsg) - 1] = 0;
  scMsgUntil = millis() + 2000;
  scopeHeader();
}
static void scopeAutoStore() {                    // save the strongest peaks of the last sweep into free presets
  if (scRows == 0) { scopeMsg("SWEEP FIRST"); return; }
  const uint8_t *row = scHist[0];
  uint32_t sum = 0;
  for (uint16_t i = 0; i < scN; i++) sum += row[i];
  uint8_t thr = (uint8_t)(sum / scN + 10);
  if (thr < 20) thr = 20;
  static uint16_t pk[SC_W];
  static uint8_t pv[SC_W];
  uint16_t np = 0;
  for (uint16_t i = 0; i < scN; i++) {
    uint8_t v = row[i];
    if (v < thr) continue;
    if (i > 0 && row[i - 1] >= v) continue;           // not a rising edge / plateau start
    if (i + 1 < scN && row[i + 1] > v) continue;      // not a peak
    pk[np] = i; pv[np] = v; np++;
  }
  if (np == 0) { scopeMsg("NO PEAKS FOUND"); return; }
  uint8_t stored = 0;
  bool full = false;
  while (stored < 12) {
    int best = -1;
    for (uint16_t j = 0; j < np; j++) if (pv[j] > 0 && (best < 0 || pv[j] > pv[best])) best = j;
    if (best < 0) break;
    int slot = -1;
    for (uint8_t sIdx = 0; sIdx < MEM_SLOTS; sIdx++) if (!mems[sIdx].used) { slot = sIdx; break; }
    if (slot < 0) { full = true; break; }
    mems[slot].fHz = scMin + (uint32_t)pk[best] * scStep;
    mems[slot].band = bandIdx;
    mems[slot].mode = mode;
    mems[slot].used = 1;
    pv[best] = 0;
    stored++;
  }
  if (stored) saveMems();
  char m[20];
  if (stored) snprintf(m, sizeof m, "STORED %u%s", stored, full ? " (FULL)" : "");
  else snprintf(m, sizeof m, "NO FREE SLOTS");
  scopeMsg(m);
}
static void touchScope(uint16_t x, uint16_t y) {
  if (y >= 196) {
    int k = (x < 2) ? 0 : (x - 2) / 80;
    if (k == 0) { scRun = !scRun; drawScope(); }
    else if (k == 1) { scRows = 0; scIdx = 0; memset(scHist, 0, sizeof scHist); drawScope(); }
    else if (k == 2) scopeAutoStore();
    else exitScope(false);
    return;
  }
  if (y >= SC_SPEC_Y && y < SC_WF_Y + SC_ROWS * 2 && x >= 10 + scX0 && x < 10 + scX0 + scColW * scN) {
    uint16_t i = (x - 10 - scX0) / scColW;
    if (i >= scN) i = scN - 1;
    fHz = scMin + (uint32_t)i * scStep;
    exitScope(true);
  }
}

// ================================================================ DIMMING + SLEEP
static uint8_t effBright() {                      // screen level, lowered at night when NIGHT DIM is on (22:00 - 06:00 by the clock)
  if (!nightDim) return bright;
  int m = clockMinutes();
  if (m >= 0 && (m >= 22 * 60 || m < 6 * 60) && bright > 2) return 2;
  return bright;
}
static bool wake() {                              // call on any user input; true if the screen was dimmed or the screensaver ran
  if (saverActive) { saverStop(); return true; }
  lastActivity = millis();
  if (dimmed) { dimmed = false; blSet(effBright()); return true; }
  return false;
}
static void goToSleep() {                           // deep sleep: wake by pressing the knob
  saveSettings();
  saveClock();
  tft.fillScreen(C_BG);
  txt("SLEEPING", 160, 105, 4, C_AMBER, C_BG, MC_DATUM);
  txt("press the knob to wake", 160, 140, 2, C_DIM, C_BG, MC_DATUM);
  delay(900);
  rx.setVolume(0);
  rx.powerDown();
  tft.writecommand(0x28);                         // display off
  tft.writecommand(0x10);                         // display sleep
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcDetach(PIN_BL);
#else
  ledcDetachPin(PIN_BL);
#endif
  pinMode(PIN_BL, OUTPUT);
  digitalWrite(PIN_BL, blActiveHigh ? LOW : HIGH);
  gpio_hold_en((gpio_num_t)PIN_BL);
  gpio_deep_sleep_hold_en();
  while (digitalRead(PIN_ENC_SW) == LOW) delay(10);   // wait until the knob is released
  delay(50);
  rtc_gpio_pullup_en((gpio_num_t)PIN_ENC_SW);
  rtc_gpio_pulldown_dis((gpio_num_t)PIN_ENC_SW);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_ENC_SW, 0);
  esp_deep_sleep_start();
}

// ================================================================ CLOCK + WEATHER SYNC (home WiFi)
// SYNC mode: joins the saved home WiFi every few minutes, sets the clock from the internet, reads the outside
// temperature and weather, then switches WiFi off again. ALWAYS mode: stays connected (more battery, more radio noise).

static volatile bool ntpDone = false;
static void ntpCb(struct timeval *) { ntpDone = true; }
static int netErr = 0;
static int64_t daysFromCivil(int y, int m, int d) {
  y -= (m <= 2);
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}
static bool httpTime() {                           // fallback when the time-server port is blocked: read the Date header of a tiny web reply
  WiFiClient client;
  HTTPClient http;
  if (!http.begin(client, "http://connectivitycheck.gstatic.com/generate_204")) { netErr = -100; return false; }
  const char *hk[] = {"Date"};
  http.collectHeaders(hk, 1);
  http.setTimeout(6000);
  int code = http.GET();
  netErr = code;
  bool ok = false;
  if (code > 0) {
    String d = http.header("Date");                 // "Wed, 23 Dec 2026 19:01:02 GMT"
    const char *p = d.c_str();
    int dd, yy, hh, mi, ss;
    char mon[4] = "";
    if (strlen(p) > 20 && sscanf(p + 5, "%d %3s %d %d:%d:%d", &dd, mon, &yy, &hh, &mi, &ss) == 6) {
      static const char *MN = "JanFebMarAprMayJunJulAugSepOctNovDec";
      int mm = 0;
      for (int k = 0; k < 12; k++) if (strncmp(mon, MN + k * 3, 3) == 0) mm = k + 1;
      if (mm && yy >= 2024) {
        struct timeval tv;
        tv.tv_sec = (time_t)(daysFromCivil(yy, mm, dd) * 86400LL + hh * 3600 + mi * 60 + ss);
        tv.tv_usec = 0;
        settimeofday(&tv, nullptr);
        ok = true;
      }
    }
  }
  http.end();
  client.stop();
  return ok;
}
static void ntpBegin() {
  ntpDone = false;
  sntp_set_time_sync_notification_cb(ntpCb);
  configTzTime(TZ_STR[tzIdx], "time.google.com", "pool.ntp.org", "time.nist.gov");
}
static void saveClock();
static void uiSpritesFree() {
  tickAllowed = false;
  tickFree();
  if (dialOk) { dialSpr.deleteSprite(); dialOk = false; }
}
static void uiSpritesBack() {
  tickAllowed = !saverActive;
  if (saverActive) return;
  if (!dialOk) dialOk = (dialSpr.createSprite(300, 42) != nullptr);
  if (!tickOk) tickCreate(tickAW);
}
// ================================================================ UPDATE FROM GITHUB (on the radio, no computer needed)
#define GH_RELEASE_API "https://api.github.com/repos/DarthShibas/MIKA-ATS25X1/releases/latest"
#define GH_DOWNLOAD_PREFIX "https://github.com/DarthShibas/MIKA-ATS25X1/releases/download/"
#define GH_DOWNLOAD_PREFIX_OLD "https://github.com/DarthShibas/ATS25X1---Retro/releases/download/"
static void ghScreen(const char *l1, const char *l2, const char *l3, uint16_t col) {
  tft.fillScreen(C_BG);
  tft.fillRect(0, 0, 320, 20, C_PANEL);
  tft.drawFastHLine(0, 20, 320, C_BRASS);
  txt("UPDATE FROM GITHUB", 8, 10, 2, C_AMBER, C_PANEL, ML_DATUM);
  if (l1) txt(l1, 160, 70, 4, col, C_BG, MC_DATUM, 300);
  if (l2) txt(l2, 160, 110, 2, C_CREAM, C_BG, MC_DATUM, 310);
  if (l3) txt(l3, 160, 140, 2, C_DIM, C_BG, MC_DATUM, 310);
}
static int ghKeys(const char *k1, const char *k2, uint32_t ms) {   // draws one or two keys, returns 0 / 1 for the one tapped, -1 on timeout
  if (k2) { drawKey(2, 196, 156, 40, k1, nullptr, false); drawKey(162, 196, 156, 40, k2, nullptr, false); }
  else drawKey(2, 196, 316, 40, k1, nullptr, false);
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    uint16_t x, y;
    if (tft.getTouch(&x, &y, 500) && y >= 190) {
      int r = (k2 && x >= 160) ? 1 : 0;
      uint32_t t1 = millis();
      while (millis() - t1 < 600 && tft.getTouch(&x, &y, 500)) delay(10);     // wait for the finger to lift
      return r;
    }
    delay(15);
  }
  return -1;
}
static void ghProgress(uint32_t done, uint32_t total) {
  int w = total ? (int)((uint64_t)done * 300 / total) : 0;
  if (w > 300) w = 300;
  tft.drawRect(8, 160, 304, 14, C_BRASS);
  tft.fillRect(10, 162, w, 10, C_AMBER);
  char t[24]; snprintf(t, sizeof t, "%u%%", (unsigned)(total ? (uint64_t)done * 100 / total : 0));
  txt(t, 160, 186, 2, C_CREAM, C_BG, MC_DATUM, 80);
}
static void ghUpdate() {
  batLoadEvent();
  audioSweepMute(true);
  uiSpritesFree();
  if (bgActive) bgStop(true);
  if (webOn) { webSrv.close(); MDNS.end(); webOn = false; }
  syState = SY_IDLE;
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF); wifiUp = false;
  auto finish = [&]() { wifiOff(); audioSweepMute(false); uiSpritesBack(); lastActivity = millis(); };
  String ss = prefs.getString("wssid", ""), pp = prefs.getString("wpass", "");
  if (!ss.length()) {
    ghScreen("NO HOME WIFI SAVED", "MENU > WIFI > WIFI CHANGE", "save your WiFi first", C_RED);
    ghKeys("BACK", nullptr, 60000); finish(); return;
  }
  ghScreen("CONNECTING ...", ss.c_str(), nullptr, C_AMBER);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ss.c_str(), pp.c_str());
  WiFi.setTxPower(WIFI_POWER_11dBm);
  { uint32_t t0 = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100); }
  if (WiFi.status() != WL_CONNECTED) {
    ghScreen("WIFI NOT CONNECTED", ss.c_str(), "check the password or the router", C_RED);
    ghKeys("BACK", nullptr, 60000); finish(); return;
  }
  if (ESP.getMaxAllocHeap() < 50000) {
    ghScreen("NOT ENOUGH MEMORY", "restart the radio and try again", nullptr, C_RED);
    ghKeys("BACK", nullptr, 60000); finish(); return;
  }
  ghScreen("CHECKING FOR UPDATES ...", nullptr, nullptr, C_AMBER);
  char tag[16] = "", url[300] = "";
  int code = 0;
  {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    if (http.begin(client, GH_RELEASE_API)) {
      http.setUserAgent("ATS25X1");
      http.addHeader("Accept", "application/vnd.github+json");
      http.setTimeout(12000);
      code = http.GET();
      if (code == 200 && http.getSize() < 30000) {
        String body = http.getString();
        int a = body.indexOf("\"tag_name\":\"");
        if (a >= 0) { a += 12; int b = body.indexOf('"', a); if (b > a && b - a < (int)sizeof tag) snprintf(tag, sizeof tag, "%s", body.substring(a, b).c_str()); }
        int k = 0;
        while ((k = body.indexOf("\"browser_download_url\":\"", k)) >= 0) {
          k += 24; int b = body.indexOf('"', k);
          if (b < 0) break;
          String u = body.substring(k, b);
          if (u.indexOf("/ats25x1_update_v") >= 0 && (u.startsWith(GH_DOWNLOAD_PREFIX) || u.startsWith(GH_DOWNLOAD_PREFIX_OLD)) && u.length() < sizeof url) { snprintf(url, sizeof url, "%s", u.c_str()); break; }
          k = b;
        }
      }
      http.end();
    }
    client.stop();
  }
  int nMaj = 0, nMin = 0, cMaj = 0, cMin = 0;
  bool haveNew = tag[0] && url[0] && sscanf(tag[0] == 'v' ? tag + 1 : tag, "%d.%d", &nMaj, &nMin) == 2;
  sscanf(FW_VERSION, "%d.%d", &cMaj, &cMin);
  if (!haveNew) {
    char e[32]; snprintf(e, sizeof e, "GitHub answered %d", code);
    ghScreen("COULD NOT CHECK", e, "try again later", C_RED);
    ghKeys("BACK", nullptr, 60000); finish(); return;
  }
  if (nMaj < cMaj || (nMaj == cMaj && nMin <= cMin)) {
    char e[40]; snprintf(e, sizeof e, "you have version %s", FW_VERSION);
    ghScreen("YOU ARE UP TO DATE", e, nullptr, C_GREEN);
    ghKeys("BACK", nullptr, 60000); finish(); return;
  }
  { char e1[40], e2[40]; snprintf(e1, sizeof e1, "NEW VERSION %s", tag[0] == 'v' ? tag + 1 : tag); snprintf(e2, sizeof e2, "you have %s", FW_VERSION);
    ghScreen(e1, e2, "the radio restarts when it is done", C_AMBER);
    if (ghKeys("INSTALL", "CANCEL", 120000) != 0) { finish(); return; } }
  ghScreen("DOWNLOADING ...", "do not switch the radio off", nullptr, C_AMBER);
  bool ok = false; const char *why = "download failed";
  {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setUserAgent("ATS25X1");
    http.setTimeout(15000);
    if (http.begin(client, url)) {
      int c2 = http.GET();
      int len = http.getSize();
      if (c2 == 200 && len > 200000 && len < 1900000) {
        if (Update.begin((size_t)len)) {
          WiFiClient *st = http.getStreamPtr();
          uint8_t buf[1024];
          int done = 0, lastPct = -1; uint32_t lastData = millis();
          while (done < len && millis() - lastData < 20000) {
            size_t av = st->available();
            if (!av) { delay(5); continue; }
            int n = st->readBytes(buf, av > sizeof buf ? sizeof buf : av);
            if (n <= 0) continue;
            lastData = millis();
            if (Update.write(buf, n) != (size_t)n) { why = "could not write the update"; break; }
            done += n;
            int pct = (int)((uint64_t)done * 100 / len);
            if (pct != lastPct) { lastPct = pct; ghProgress(done, len); }
          }
          if (done == len && Update.end(true)) ok = true;
          else { if (done != len) why = "download was cut off"; Update.abort(); }
        } else why = "no room for the update";
      } else { static char w[32]; snprintf(w, sizeof w, "GitHub answered %d", c2); why = w; }
      http.end();
    }
    client.stop();
  }
  if (ok) {
    ghScreen("UPDATE INSTALLED", "restarting ...", nullptr, C_GREEN);
    delay(1500);
    ESP.restart();
  }
  ghScreen("UPDATE FAILED", why, "the old version still works", C_RED);
  ghKeys("BACK", nullptr, 60000);
  finish();
}
static void syEnd(bool timeOk, bool wxOk, const char *why) {
  if (clkAuto != 2) wifiOff();
  syState = SY_IDLE;
  toastUntil = 0;
  uiSpritesBack();
  syncNextAt = millis() + ((timeOk && wxOk) ? (uint32_t)SYNC_MINS[syncIdx] * 60000UL : 120000UL);   // after a problem: retry in 2 min
  syGood = timeOk;
  if (timeOk && wxOk) snprintf(syInfo, sizeof syInfo, "OK");
  else if (timeOk) snprintf(syInfo, sizeof syInfo, "clock OK, weather failed (code %d)", wxErr);
  else snprintf(syInfo, sizeof syInfo, "%s", why);
  if (timeOk) saveClock();
  if (syManual) {
    if (timeOk && wxOk) toast("CLOCK AND WEATHER UPDATED", 3000);
    else toast(why, 4500, true);
  }
  dirty |= D_ALL;
  tkForce = true;
}
static bool wxOpenMeteo() {                         // HTTPS (needs ~58 kB of free memory)
  if (ESP.getMaxAllocHeap() < 46000) { wxErr = -101; return false; }
  if (!wxLat[0] || !wxLon[0]) return false;         // no location yet
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  char url[240];
  snprintf(url, sizeof url, "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s&current=temperature_2m,is_day,weather_code", wxLat, wxLon);
  if (!http.begin(client, url)) { wxErr = -100; return false; }
  http.setTimeout(6000);
  int code = http.GET();
  wxErr = code;
  bool ok = false;
  if (code == 200) {
    String body = http.getString();
    int c = body.indexOf("\"current\":{");
    if (c >= 0) {
      int k = body.indexOf("\"temperature_2m\":", c);
      if (k >= 0) {
        float v = body.substring(k + 17).toFloat();
        if (v > -80 && v < 70) {
          wxTempC = v; ok = true;
          int d = body.indexOf("\"is_day\":", c), w = body.indexOf("\"weather_code\":", c);
          bool day = (d >= 0) ? (body.substring(d + 9).toInt() != 0) : isDayNow();
          wxKind = (w >= 0) ? wxKindFromCode(body.substring(w + 15).toInt(), day) : 4;
        }
      }
    }
  }
  http.end();
  client.stop();
  return ok;
}
static bool wxWttr() {                             // plain HTTP fallback: answers like "+3C Partly cloudy"
  if (!wxLat[0] || !wxLon[0]) return false;
  WiFiClient client;
  HTTPClient http;
  char url[140];
  snprintf(url, sizeof url, "http://wttr.in/%s,%s?format=%%t+%%C&m", wxLat, wxLon);
  if (!http.begin(client, url)) return false;
  http.setUserAgent("curl/7.81.0");
  http.setTimeout(6000);
  int code = http.GET();
  bool ok = false;
  if (code == 200) {
    String body = http.getString();
    const char *c = body.c_str();
    while (*c && *c != '-' && !(*c >= '0' && *c <= '9')) c++;
    if (*c) { float v = atof(c); if (v > -80 && v < 70) { wxTempC = v; ok = true; wxKind = wxKindFromText(body, isDayNow()); } }
  } else if (wxErr == 0) wxErr = code;
  http.end();
  client.stop();
  return ok;
}
static bool fetchWeather() {
  wxErr = 0;
  if (wxOpenMeteo()) { wxValid = true; return true; }
  if (wxWttr()) { wxValid = true; return true; }
  return false;
}
// location and time zone from your internet address (city level): used when AUTO LOCATION is on
static volatile bool geoOk = false;
static char geoLat[12], geoLon[12];
static int8_t geoTz = -1;
static int tzFromName(const char *n) {
  if (strstr(n, "New_York") || strstr(n, "Detroit") || strstr(n, "Toronto") || strstr(n, "Indiana") || strstr(n, "Kentucky") || strstr(n, "Montreal")) return 0;
  if (strstr(n, "Chicago") || strstr(n, "Winnipeg") || strstr(n, "Menominee") || strstr(n, "Knox")) return 1;
  if (strstr(n, "Denver") || strstr(n, "Boise") || strstr(n, "Edmonton") || strstr(n, "Phoenix")) return 2;
  if (strstr(n, "Los_Angeles") || strstr(n, "Vancouver") || strstr(n, "Tijuana")) return 3;
  return -1;
}
static bool geoLocate() {
  WiFiClient client;
  HTTPClient http;
  if (!http.begin(client, "http://ip-api.com/json/?fields=status,lat,lon,timezone")) return false;
  http.setTimeout(6000);
  int code = http.GET();
  bool ok = false;
  if (code == 200) {
    String b = http.getString();
    int la = b.indexOf("\"lat\":"), lo = b.indexOf("\"lon\":"), tz = b.indexOf("\"timezone\":\"");
    if (la >= 0 && lo >= 0) {
      float fa = b.substring(la + 6).toFloat(), fo = b.substring(lo + 6).toFloat();
      if (fa != 0 || fo != 0) { snprintf(geoLat, sizeof geoLat, "%.2f", fa); snprintf(geoLon, sizeof geoLon, "%.2f", fo); ok = true; }
    }
    geoTz = -1;
    if (tz >= 0) { String z = b.substring(tz + 12); int q = z.indexOf("\""); if (q > 0) z = z.substring(0, q); geoTz = (int8_t)tzFromName(z.c_str()); }
  }
  http.end();
  client.stop();
  return ok;
}
// network job: runs in its own task so the knob and touch stay responsive
static volatile uint8_t netJob = 0;                 // 0 idle, 1 running, 2 done
static volatile bool netNeedTime = false, netTimeOk = false, netWxOk = false, netGeoTry = false;
static void netTask(void *) {
  netTimeOk = false;
  if (netNeedTime) netTimeOk = httpTime();
  geoOk = false;
  if (netGeoTry) {
    geoOk = geoLocate();
    if (geoOk) { snprintf(wxLat, sizeof wxLat, "%s", geoLat); snprintf(wxLon, sizeof wxLon, "%s", geoLon); }
  }
  netWxOk = fetchWeather();
  netJob = 2;
  vTaskDelete(nullptr);
}
// The radio has no clock battery. The clock is kept in settings memory whenever it is trusted, so a restart
// (leaving update mode, an update, or deep sleep) does not lose it. After a real power-off it must be set again.
static void saveClock() {
  if (!timeSynced) return;
  prefs.putUInt("tepoch", (uint32_t)time(nullptr));
  prefs.putUChar("tok", 1);
}
static void restoreClock() {
  esp_reset_reason_t rr = esp_reset_reason();
  bool warm = (rr == ESP_RST_SW || rr == ESP_RST_DEEPSLEEP || rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT);
  if (!warm) { prefs.putUChar("tok", 0); return; }                  // cold power-up: whatever was stored is out of date
  if (prefs.getUChar("tok", 0) == 0) return;
  time_t cur = time(nullptr);
  if (cur < 1700000000L) {                                          // system time did not survive: use the stored one
    uint32_t te = prefs.getUInt("tepoch", 0);
    if (te < 1700000000UL) return;
    struct timeval tv;
    tv.tv_sec = (time_t)(te + 2);
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
  }
  timeSynced = true;
}
static char wSid[34] = "", wPass[66] = "";
static void wifiJoin() {
  batLoadEvent();
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(clkAuto != 2);                       // ALWAYS: no modem sleep, so routers do not drop the radio
  WiFi.begin(wSid, wPass);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);               // full power for the home WiFi
  wifiUp = true;
}
static void clockSyncStart(bool manual) {
  if (syState != SY_IDLE || screen == SCR_UPDATE) return;
  String ss = prefs.getString("wssid", "");
  String pp = prefs.getString("wpass", "");
  if (ss.length() == 0) {
    syncNextAt = millis() + 3600000UL;
    snprintf(syInfo, sizeof syInfo, "no home WiFi saved (use the update page)");
    if (manual) toast("SAVE HOME WIFI ON UPDATE PAGE FIRST", 4000, true);
    return;
  }
  char sid[34], pw[66];
  ss.toCharArray(wSid, sizeof wSid);
  pp.toCharArray(wPass, sizeof wPass);
  (void)sid; (void)pw;
  syManual = manual;
  setenv("TZ", TZ_STR[tzIdx], 1);
  tzset();
  syT0 = millis();
  if (WiFi.status() == WL_CONNECTED) {                              // already connected (ALWAYS mode)
    ntpBegin();
    syState = SY_NTP;
  } else {
    wifiJoin();
    syState = SY_CONNECT;
  }
  if (manual) toast("SYNCING CLOCK AND WEATHER...", 20000);
}
static void clockSyncService(uint32_t now) {
  switch (syState) {
    case SY_CONNECT:
      if (WiFi.status() == WL_CONNECTED) { ntpBegin(); syState = SY_NTP; syT0 = now; }
      else if ((int32_t)(now - syT0) > 30000) { snprintf(syShort, sizeof syShort, "WIFI NOT JOINED"); syEnd(false, false, "HOME WIFI NOT FOUND OR WRONG PASSWORD"); }
      break;
    case SY_NTP: {
      if (ntpDone) { timeSynced = true; dirty |= D_CLOCK; syState = SY_FETCH; }      // the internet really answered
      else if ((int32_t)(now - syT0) > 8000) { netNeedTime = true; syState = SY_FETCH; }      // the time-server port seems blocked: read the time from a web reply instead
      break;
    }
    case SY_FETCH: {
      if (netJob == 0) {
        netGeoTry = autoLoc && !locDone;
        if (ESP.getMaxAllocHeap() < 62000 && !saverActive) uiSpritesFree();     // make room for the secure connection
        netJob = 1;
        if (xTaskCreatePinnedToCore(netTask, "net", 10240, nullptr, 1, nullptr, 0) != pdPASS) netJob = 2;
      } else if (netJob == 2) {
        netJob = 0;
        if (netNeedTime) {
          if (netTimeOk) { ntpDone = true; timeSynced = true; dirty |= D_CLOCK; }
          else snprintf(syShort, sizeof syShort, "NO TIME E%d", netErr < 0 ? -netErr : netErr);
          netNeedTime = false;
        }
        if (geoOk) {
          prefs.putString("lat", wxLat); prefs.putString("lon", wxLon);
          locDone = true;
          if (geoTz >= 0 && geoTz != (int8_t)tzIdx) { tzIdx = (uint8_t)geoTz; setenv("TZ", TZ_STR[tzIdx], 1); tzset(); saveSettings(); dirty |= D_CLOCK; }
        }
        bool wx = netWxOk;
        if (ntpDone && !wx) snprintf(syShort, sizeof syShort, "WX E%d", wxErr < 0 ? -wxErr : wxErr);
        else if (ntpDone) syShort[0] = 0;
        syEnd(ntpDone, wx, timeSynced ? "CLOCK OK - WEATHER FAILED" : "NO INTERNET TIME - CHECK WIFI");
      }
      break;
    }
    default: break;
  }
}

// ================================================================ SCREENSAVER (bouncing clock + weather + theme picture)
#define SV_W 224
#define SV_H 116
static TFT_eSprite saverSpr = TFT_eSprite(&tft);
static int svX = 40, svY = 60, svDx = 2, svDy = 1;
static uint32_t svAt = 0;
static uint16_t svFrame = 0;
static int svWx = 0, svWdir = 1;                         // walking character position inside the saver picture
static void saverDraw() {
  saverSpr.fillSprite(C_BG);
  saverSpr.drawFastHLine(0, SV_H - 3, SV_W, C_BRASS);                              // ground line
  drawWalker(saverSpr, svWx, SV_H - 3 - 32, svWdir > 0, (svFrame / 2) & 1, 2, svFrame / 2);   // theme character walks back and forth
  saverSpr.setTextDatum(TL_DATUM);
  saverSpr.setTextColor(C_AMBER, C_BG);
  int m = clockMinutes();
  char s[16] = "--:--";
  if (m >= 0) { int h12 = (m / 60) % 12; if (h12 == 0) h12 = 12; snprintf(s, sizeof s, "%d:%02d %s", h12, m % 60, (m / 60) >= 12 ? "PM" : "AM"); }
  saverSpr.drawString(s, 4, 2, 4);
  if (wxValid) {
    drawWeatherIcon(saverSpr, 4, 28, wxKind, C_BG);
    int tv = unitsF ? (int)lroundf(wxTempC * 9.0f / 5.0f + 32.0f) : (int)lroundf(wxTempC);
    snprintf(s, sizeof s, "%d%c", tv, unitsF ? 'F' : 'C');
    saverSpr.drawString(s, 34, 28, 4);
  } else {
    saverSpr.setTextColor(C_DIM, C_BG);
    saverSpr.drawString("NO WEATHER YET", 4, 32, 2);
  }
  saverSpr.setSwapBytes(true);
  drawMika(saverSpr, SV_W - 4 - MIKA_SMALL_W, 0, MIKA_SMALL, MIKA_SMALL_W);   // MIKA fox, version underneath
  saverSpr.setTextDatum(TC_DATUM);
  saverSpr.setTextColor(C_CREAM, C_BG);
  saverSpr.drawString("V" FW_VERSION, SV_W - 4 - MIKA_SMALL_W / 2, 62, 2);
}
static void saverStart() {
  if (saverActive) return;
  if (bgActive) bgStop(true);
  uiSpritesFree();
  saverSpr.setColorDepth(16);
  if (saverSpr.createSprite(SV_W, SV_H) == nullptr) { uiSpritesBack(); lastActivity = millis(); return; }
  saverActive = true;
  dimmed = true;
  blSet(3);
  tft.fillScreen(C_BG);
  svAt = 0; svWx = 0; svWdir = 1;
  fxInit();
}
static void saverStop() {
  if (!saverActive) return;
  saverActive = false;
  saverSpr.deleteSprite();
  dimmed = false;
  blSet(bright);
  lastActivity = millis();
  tickAllowed = true;
  if (!dialOk) dialOk = (dialSpr.createSprite(300, 42) != nullptr);
  enterMain();
}
static void saverTick(uint32_t now) {
  if ((int32_t)(now - svAt) < 70) return;
  svAt = now;
  svFrame++;
  svWx += 3 * svWdir;
  if (svWx > SV_W - 52) { svWx = SV_W - 52; svWdir = -1; }
  if (svWx < 0) { svWx = 0; svWdir = 1; }
  int ox = svX, oy = svY;
  svX += svDx; svY += svDy;
  if (svX < 0) { svX = 0; svDx = -svDx; }
  if (svX > 320 - SV_W) { svX = 320 - SV_W; svDx = -svDx; }
  if (svY < 0) { svY = 0; svDy = -svDy; }
  if (svY > 240 - SV_H) { svY = 240 - SV_H; svDy = -svDy; }
  if (svX > ox) tft.fillRect(ox, oy, svX - ox, SV_H, C_BG); else if (svX < ox) tft.fillRect(svX + SV_W, oy, ox - svX, SV_H, C_BG);
  if (svY > oy) tft.fillRect(ox, oy, SV_W, svY - oy, C_BG); else if (svY < oy) tft.fillRect(ox, svY + SV_H, SV_W, oy - svY, C_BG);
  fxSaverTick();
  saverDraw();
  saverSpr.pushSprite(svX, svY);
}

// ---- graph auto scan: refreshes the band picture by itself (silent while it sweeps) ----
static const uint32_t AS_INTERVAL[5] = {0, 0, 30000UL, 60000UL, 1500UL};
static void bgRestore() {                         // back to the listening frequency (RDS data is kept)
  if (mode == M_FM) rx.setFrequency((uint16_t)(fHz / 10000UL));
  else { rx.setFrequency((uint16_t)(fHz / 1000UL)); if (mode >= M_LSB) rx.setSSBBfo(bfoValue()); }
}
static void bgStop(bool restore) {
  if (!bgActive) return;
  bgActive = false;
  if (restore) {
    bgRestore();
    delay(80);                                    // let the receiver settle so no chirp comes out when the sound returns
    if (mode == M_FM) { rx.rdsClearFifo(); stabReset(); }
  }
  audioSweepMute(false);
  dirty |= D_DIAL;
}
static void bgStart() {
  const Band &b = bands[bandIdx];
  uint32_t span = b.maxHz - b.minHz;
  uint32_t base = (mode == M_FM) ? 200000UL : (mode == M_AM ? b.stepHz : 1000UL);
  uint32_t step = base;
  while (span / step + 1 > SC_MAXPTS[scSpeed]) step += base;
  bgMin = b.minHz; bgStepHz = step; bgN = (uint16_t)(span / step + 1);
  if (!(anValid && anBand == bandIdx && anFm == (mode == M_FM) && anStep == bgStepHz && anN == bgN)) memset(anRow, 0, sizeof anRow);
  anN = bgN; anMin = bgMin; anStep = bgStepHz; anBand = bandIdx; anFm = (mode == M_FM); anValid = true;
  bgBand = bandIdx; bgMode = mode; bgF0 = fHz; bgIdx = 0;
  bgActive = true;
  audioSweepMute(true);
  dirty |= D_DIAL;
}
static void bgService(uint32_t now) {
  if (saverActive) { if (bgActive) bgStop(true); return; }
  if (bgActive) {
    if (dialStyle != 1 || screen != SCR_MAIN || bandIdx != bgBand || mode != bgMode || fHz != bgF0 || syState != SY_IDLE) {
      bgStop(true);                               // you changed something: stop at once and go back
      bgNext = now + 5000;
      return;
    }
    for (int k = 0; k < 2 && bgActive; k++) {
      uint32_t f = bgMin + (uint32_t)bgIdx * bgStepHz;
      if (mode == M_FM) rx.setFrequency((uint16_t)(f / 10000UL)); else rx.setFrequency((uint16_t)(f / 1000UL));
      rx.getCurrentReceivedSignalQuality();
      uint8_t r = rx.getCurrentRSSI();
      anRow[bgIdx] = r > 63 ? 63 : r;
      bgIdx++;
      if (bgIdx >= bgN) { bgStop(true); bgNext = now + AS_INTERVAL[anScan]; }
    }
    dirty |= D_DIAL;
    return;
  }
  if (dialStyle != 1 || screen != SCR_MAIN || anScan == 0 || dimmed || syState != SY_IDLE || !dialOk) return;
  if ((uint32_t)(millis() - lastActivity) < 3000 || (int32_t)(now - bgNext) < 0) return;   // not while you are tuning (fresh millis(): 'now' can be older than lastActivity)
  bool have = anValid && anBand == bandIdx && anFm == (mode == M_FM);
  if (!have || anScan >= 2) bgStart();
}

// ---- quick save: long-press the frequency area to put the current station into the next free memory slot ----
static void quickStore() {
  char m[40];
  for (uint8_t i = 0; i < MEM_SLOTS; i++) {
    if (mems[i].used && mems[i].fHz == fHz && mems[i].mode == mode) {
      snprintf(m, sizeof m, "ALREADY SAVED IN M%02u", (unsigned)(i + 1));
      toast(m, 1800);
      return;
    }
  }
  for (uint8_t i = 0; i < MEM_SLOTS; i++) {
    if (!mems[i].used) {
      mems[i].fHz = fHz; mems[i].band = bandIdx; mems[i].mode = mode; mems[i].used = 1;
      saveMems();
      snprintf(m, sizeof m, "SAVED TO MEMORY M%02u", (unsigned)(i + 1));
      toast(m, 1800);
      dirty |= D_DIAL;
      return;
    }
  }
  toast("MEMORY FULL - USE MEM > STORE", 2500, true);
}

// ================================================================ INPUT
static void onTouchMain(uint16_t x, uint16_t y) {
  if (y < 20) { if (x >= 192 && x < 250) toggleMute(); return; }
  if (y >= 26 && y <= 74) {
    if (x <= 38) { seekOrFast(false); return; }
    if (x >= 282) { seekOrFast(true); return; }
  }
  if (y >= 26 && y <= 74 && x > 38 && x < 282) { freqKeypad(); return; }
  if (y >= 124 && y <= 174 && x >= 10 && x < 310) { if (dialStyle < 2) tuneFromDial(x); return; }
  if (y >= 176 && y <= 194) { enterScope(); return; }
  if (y >= 196) {
    int idx = (x < 2) ? 0 : (x - 2) / 64;
    if (idx > 4 || ((x - 2) % 64) >= 60) return;
    switch (idx) {
      case 0: bandPage = bandIdx / 16; screen = SCR_BANDS; drawBands(); break;
      case 1: cycleMode(); break;
      case 2: cycleStep(); break;
      case 3: screen = SCR_MEM; memStore = false; drawMem(); break;
      case 4: if (menuPage >= MPAGES) menuPage = menuPrev; screen = SCR_MENU; drawMenu(); break;
    }
  }
}
static void onTouch(uint16_t x, uint16_t y) {
  switch (screen) {
    case SCR_MAIN:  onTouchMain(x, y); break;
    case SCR_BANDS: touchBands(x, y); break;
    case SCR_MEM:   touchMem(x, y); break;
    case SCR_MENU:  touchMenu(x, y); break;
    case SCR_UPDATE:
      if (y >= 196) {
        if (updSta && x < 104) { updForceAp = true; startUpdateScreen(); }   // switch to the radio's own WiFi
        else if (x >= (updSta ? 208 : 160)) cancelUpdate(true);      // DONE RESTART
        else cancelUpdate(false);                                    // CANCEL: back to the main screen
      }
      break;
    case SCR_SCOPE: touchScope(x, y); break;
    case SCR_KB:    touchKb(x, y); break;
    case SCR_INFO:  if (y >= 196) { if (x >= 196) { saveSettings(); ghUpdate(); infoDraw(true); } else if (x >= 82) { screen = SCR_RDS; rdsDiagDraw(true); } else { screen = SCR_MENU; drawMenu(); } } break;
    case SCR_RDS:   if (y >= 196) { screen = SCR_INFO; infoDraw(true); } break;
  }
}
static uint8_t touchPoll(uint16_t &x, uint16_t &y) {   // 0 nothing, 1 new press, 2 long press (about 0.8 s), 3 released without a long press
  static bool down = false, fired = false;
  static uint32_t last = 0, downAt = 0, seenAt = 0;
  static uint16_t lx = 0, ly = 0;
  uint16_t tx = 0, ty = 0;
  bool p = tft.getTouch(&tx, &ty, 500);
  uint32_t now = millis();
  if (p) {
    seenAt = now;
    lx = tx; ly = ty;
    if (!down && (int32_t)(now - last) > 150) { down = true; fired = false; downAt = now; last = now; x = tx; y = ty; return 1; }
    if (down && !fired && (int32_t)(now - downAt) > 800) { fired = true; x = lx; y = ly; return 2; }
  } else if (down && (int32_t)(now - seenAt) > 150) {              // a finger that flickers off for a moment is still "held"
    down = false;
    if (!fired) { x = lx; y = ly; return 3; }
  }
  return 0;
}
static void onLongPress(uint16_t x, uint16_t y) {
  if (screen == SCR_MAIN) {
    if (y >= 24 && y <= 122 && x >= 40 && x <= 282) quickStore();
  } else if (screen == SCR_MEM) {
    memLongPress(x, y);
  }
}
static void onRotate(int d) {
  if (screen != SCR_MAIN) return;
  if (focusVol) { changeVolume(d); focusAt = millis(); }
  else tuneBy(d);
}
static void onShortPress() {
  if (screen == SCR_MAIN) { focusVol = !focusVol; focusAt = millis(); dirty |= D_STATUS | D_FREQ; }
  else if (screen == SCR_MENU) { saveSettings(); menuPage = 0; menuPrev = 0; enterMain(); }
  else if (screen == SCR_UPDATE) cancelUpdate(false);
  else if (screen == SCR_SCOPE) exitScope(false);
  else if (screen == SCR_RDS) { screen = SCR_INFO; infoDraw(true); }
  else if (screen == SCR_KB || screen == SCR_INFO) { screen = SCR_MENU; drawMenu(); }
  else enterMain();
}
static void handleButton(uint32_t now) {
  static bool down = false, longDone = false, woke = false;
  static uint32_t t0 = 0;
  bool p = (digitalRead(PIN_ENC_SW) == LOW);
  if (p && !down) { down = true; longDone = false; t0 = now; woke = wake(); }
  else if (p && down && !longDone && (int32_t)(now - t0) > 700) { longDone = true; if (!woke && screen == SCR_MAIN) toggleMute(); }
  else if (!p && down) { down = false; if (!longDone && !woke && (int32_t)(now - t0) > 25) onShortPress(); }
}

// ================================================================ SETUP / LOOP
static void splash() {
  uint16_t panel = (theme == 4) ? RGB565(70, 44, 28) : C_BG;              // dark cocoa so the white text shows on the light SHIBA theme
  uint16_t titleC = (theme == 4) ? C_BRASS : C_AMBER;
  uint16_t subC = (theme == 4) ? RGB565(250, 236, 205) : C_CREAM;
  tft.fillScreen(panel);
  tft.fillRect(12, 8, 296, 224, C_BRASS);
  tft.fillRect(16, 12, 288, 216, panel);
  drawMika(tft, 160 - MIKA_BIG_W / 2, 18, MIKA_BIG, MIKA_BIG_W);   // MIKA fox on every boot screen
  tft.setTextSize(2);
  tft.setTextSize(1);
  txt("MIKA", 160, 94, 4, subC, panel, MC_DATUM);
  tft.setTextSize(2);
  txt("ATS25X1", 160, 132, 4, titleC, panel, MC_DATUM);
  tft.setTextSize(1);
  static const char *TAGS[NTHEMES] = {"AUTUMN EDITION", "SPRING EDITION", "HAPPY HALLOWEEN EDITION", "FRIDAY THE 13TH EDITION", "SHIBA INU EDITION",
    "HAPPY HOLIDAYS EDITION", "NEON NIGHTS EDITION", "WINTER EDITION", "FM RDS   AM   SSB", "SUMMER EDITION", "SUNSET EDITION", "NIGHT EDITION", "NIGHT EDITION"};
  const char *tag = TAGS[theme];
  txt(tag, 160, 200, 2, nightColor(0xFFFF), panel, MC_DATUM);                         // edition line in white
  txt("SOFTWARE VERSION " FW_VERSION, 160, 218, 2, subC, panel, MC_DATUM);   // version on every boot screen
  for (int i = 0; i < 20; i++) { tft.fillRect(60 + i * 10, 180, 8, 10, titleC); delay(30); }
}
static void fatal(const char *msg) {
  tft.fillScreen(C_BG);
  txt("ERROR", 160, 90, 4, C_RED, C_BG, MC_DATUM);
  txt(msg, 160, 130, 2, C_CREAM, C_BG, MC_DATUM);
  txt("Restarting...", 160, 160, 2, C_DIM, C_BG, MC_DATUM);
  delay(5000);
  ESP.restart();
}

// If the firmware crashes three starts in a row, go back to the previous firmware slot (if it holds a valid image).
static void crashGuard() {
  esp_reset_reason_t rr = esp_reset_reason();
  bool crash = (rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT);
  uint8_t n = prefs.getUChar("crashn", 0);
  uint8_t nn = crash ? (uint8_t)(n + 1) : 0;
  if (nn != n) prefs.putUChar("crashn", nn);
  if (nn >= 3) {
    prefs.putUChar("crashn", 0);
    const esp_partition_t *other = esp_ota_get_next_update_partition(nullptr);
    uint8_t magic = 0;
    if (other && esp_partition_read(other, 0, &magic, 1) == ESP_OK && magic == 0xE9) {
      esp_ota_set_boot_partition(other);
      delay(100);
      ESP.restart();
    }
  }
}
void setup() {
  Serial.begin(115200);
  gpio_hold_dis((gpio_num_t)PIN_BL);                 // release the backlight pin after deep sleep
  gpio_deep_sleep_hold_dis();
  bool wokeFromSleep = (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  analogSetPinAttenuation(PIN_BAT, ADC_11db);
  analogSetPinAttenuation(PIN_CHG, ADC_11db);

  prefs.begin("ats25x1", false);
  { static const char *OLD[] = {"aueng", "aueng2", "aupin", "aupin2", "chg", "cities", "cities2"};   // settings of older firmware versions that are no longer used
    for (uint8_t i = 0; i < sizeof OLD / sizeof OLD[0]; i++) prefs.remove(OLD[i]); }
  crashGuard();
  loadSettings();
  if (hwMuteMode) hwMute(false);
  applyTheme(theme);
  setenv("TZ", TZ_STR[tzIdx], 1);
  tzset();
  restoreClock();
  prefs.getString("pin", "").toCharArray(webPin, sizeof webPin);
  if (strlen(webPin) < 8) {
    snprintf(webPin, sizeof webPin, "%08lu", (unsigned long)(esp_random() % 100000000UL));
    prefs.putString("pin", webPin);
  }
  wifiSaved = prefs.getString("wssid", "").length() > 0;

  blInit();
  blSet(bright);
  tft.init();
  tft.setRotation(SCREEN_ROTATION);
  tft.setSwapBytes(true);                        // correct colours for pushImage (waterfall)
#if INVERT_DISPLAY
  tft.invertDisplay(true);
#endif
  splash();

  bool haveCal = (prefs.getBytesLength("cal") == sizeof(calData));
  if (haveCal) { prefs.getBytes("cal", calData, sizeof(calData)); tft.setTouch(calData); }
  if (!haveCal || (!wokeFromSleep && digitalRead(PIN_ENC_SW) == LOW)) runCalibration();   // hold the encoder at power-on to recalibrate
  if (wokeFromSleep) { uint32_t tw = millis(); while (digitalRead(PIN_ENC_SW) == LOW && millis() - tw < 2000) delay(10); }

  dialOk = (dialSpr.createSprite(300, 42) != nullptr);
  tickCreate(200);

  Wire.begin(PIN_SDA, PIN_SCL);
  int16_t addr = 0;
  for (int i = 0; i < 4 && addr == 0; i++) {          // detect at standard speed, with retries
    addr = rx.getDeviceI2CAddress(PIN_SI_RESET);
    if (addr == 0) delay(250);
  }
  if (addr == 0) fatal("Si4732 not found on I2C");
  if (hwMuteMode) hwMute(true);
  // Same start-up steps as rx.setup(PIN_SI_RESET, 0), but the chip is muted the moment it is on. The library's own setup
  // leaves it playing static at volume 30 for about 300 ms, which was the loud pop at power-on.
  rx.setPowerUp(0, 0, 0, XOSCEN_CRYSTAL, 0, SI473X_ANALOG_AUDIO);
  rx.reset();
  rx.radioPowerUp();
  rx.setAudioMute(true); rx.setVolume(0);
  rx.getFirmware();
  delay(250);
#if I2C_FAST_MODE
  rx.setI2CFastMode();
#endif
  chipMode = CM_FM;

#if !SSB_ENABLED
  if (mode >= M_LSB) mode = M_AM;
#endif
  applyMode();
  rx.setAudioMute(true); rx.setVolume(0);
  delay(350);                                        // let the tuner settle, then tune again (the first tune after power-up can miss the station)
  tuneRadio();
  delay(120);
  rx.setAudioMute(false);
  { uint8_t tv = chipVolume();                       // fade the sound in instead of switching it on
    for (int i = 1; i <= 8; i++) { rx.setVolume((uint8_t)((uint16_t)tv * i / 8)); delay(25); } }
  hwMute(false);
  batLoadEvent();
  pollCharge();
  pollBattery();
  pollSignal();

  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), encIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), encIsr, CHANGE);

  lastActivity = millis();
  enterMain();
}

void loop() {
  uint32_t now = millis();
  static uint32_t tSig = 0, tBat = 0, tBlink = 0, tRds = 0, tChg = 0, tClk = 0, tAud = 0, tPup = 0, tWifi = 0, tNames = 0;
  static int lastMin = -2;

  int16_t d;
  noInterrupts();
  d = encAcc / (int16_t)encDiv;
  encAcc -= d * (int16_t)encDiv;
  interrupts();
  if (knobFlip) d = -d;
  if (d != 0) { bool sv = saverActive; wake(); if (!sv) onRotate(d); }       // a turn that ends the screensaver only wakes the radio

  handleButton(now);

  uint16_t tx, ty;
  uint8_t te = touchPoll(tx, ty);
  if (te == 1) {                                               // the first touch only wakes a dimmed screen
    if (!wake()) {
      if (screen == SCR_MEM && memSlotHit(tx, ty)) { memPending = true; memPx = tx; memPy = ty; }   // wait: tap = recall, hold = store
      else onTouch(tx, ty);
    }
  } else if (te == 2) {
    bool wasDim = dimmed; wake();
    if (!wasDim) { memPending = false; onLongPress(tx, ty); }
  } else if (te == 3) {
    if (memPending) { memPending = false; onTouch(memPx, memPy); }
  }

  bgService(now);
  if (screen == SCR_MAIN && dialOk && !saverActive && (int32_t)(now - tPup) > 100) { tPup = now; puppyTick(); dirty |= D_DIAL; }
  if (saverActive) {
    saverTick(now);
  } else if (screen == SCR_MAIN) {
    if ((int32_t)(now - tSig) > 200 && !bgActive) { tSig = now; pollSignal(); }
    if ((int32_t)(now - tRds) > 40 && !bgActive) { tRds = now; pollRds(); }
    if ((int32_t)(now - tClk) > 1000) { tClk = now; int m = clockMinutes(); if (m != lastMin) { lastMin = m; dirty |= D_CLOCK; } }
    if (toastUntil && now > toastUntil) { toastUntil = 0; dirty |= D_INFO; }
    if (focusVol && (int32_t)(now - focusAt) > 5000) { focusVol = false; dirty |= D_STATUS | D_FREQ; }   // unused for 5 s: the knob tunes again
    if (dialStyle >= 2 && dialOk && (int32_t)(now - tAud) > 250) { tAud = now; trendPush(); dirty |= D_DIAL; }
    serviceMain();
  } else if (screen == SCR_RDS) {
    static uint32_t tDg = 0, tDgP = 0;
    if ((int32_t)(now - tDgP) > 40) { tDgP = now; pollRds(); }
    if ((int32_t)(now - tDg) > 500) { tDg = now; rdsDiagDraw(false); }
  } else if (screen == SCR_INFO) {
    static uint32_t tInfo = 0;
    if ((int32_t)(now - tInfo) > 1000) { tInfo = now; infoDraw(false); }
  } else if (screen == SCR_UPDATE) {
    updService();
  } else if (screen == SCR_SCOPE) {
    scopeStep();
    scopeStep();                                    // two points per pass: less loop overhead, a faster sweep
    if (scMsgUntil && now > scMsgUntil) { scMsgUntil = 0; scopeHeader(); }
  } else if (screen == SCR_MEM && memMsgUntil && now > memMsgUntil) {
    memMsgUntil = 0;
    drawMemHeader();
  }
  if ((int32_t)(now - tBat) > 4000) { tBat = now; pollBattery(); }
  if ((int32_t)(now - tChg) > 2000) { tChg = now; pollCharge(); }
  if ((int32_t)(now - tWifi) > 3000) {                                    // WiFi signal bars
    tWifi = now;
    int8_t l = -1;
    if (WiFi.status() == WL_CONNECTED) { int r = WiFi.RSSI(); l = (r >= -55) ? 4 : (r >= -65) ? 3 : (r >= -75) ? 2 : 1; }
    else if (wifiUp || (clkAuto == 2 && wifiWanted())) l = 0;   // WiFi is switched on but not connected: red slash (hidden while it is off between syncs)
    if (l != wifiLvl) { wifiLvl = l; dirty |= D_STATUS; }
  }
  {                                                            // ALWAYS mode: if the link drops, join again
    static uint32_t downSince = 0, tRe = 0;
    if (clkAuto == 2 && wifiWanted() && wifiUp && syState == SY_IDLE && screen != SCR_UPDATE && wSid[0]) {
      if (WiFi.status() == WL_CONNECTED) downSince = 0;
      else if (!downSince) downSince = now;
      else if ((int32_t)(now - downSince) > 6000 && (int32_t)(now - tRe) > 12000) { tRe = now; WiFi.disconnect(); wifiJoin(); }
    } else downSince = 0;
  }
  if (wifiNewCreds && screen != SCR_UPDATE && syState == SY_IDLE) {      // WiFi name/password changed from the browser
    wifiNewCreds = false;
    if (webOn) webStopNormal();
    wifiOff();
    syncNextAt = millis() + 1500;
  }
  if (clkAuto == 2 && wifiWanted() && !webOn && screen != SCR_UPDATE && syState == SY_IDLE && WiFi.status() == WL_CONNECTED) webStartNormal();
  else if (webOn && (clkAuto != 2 || !wifiWanted() || WiFi.status() != WL_CONNECTED) && screen != SCR_UPDATE) webStopNormal();
  if (webOn && screen != SCR_UPDATE) webSrv.handleClient();
  {
    static bool wasConn = false;
    bool conn = (WiFi.status() == WL_CONNECTED);
    if (conn != wasConn) batLoadEvent();
    if (conn && !wasConn) {                                      // the link just came up: sync now instead of waiting
      if (!strcmp(syShort, "WIFI NOT JOINED")) syShort[0] = 0;
      if (!syGood || (int32_t)(now - syncNextAt) > -20000) syncNextAt = now;
      dirty |= D_CLOCK;
    }
    wasConn = conn;
  }
  if (wifiWanted() && syState == SY_IDLE && (screen == SCR_MAIN || saverActive) && (int32_t)(now - syncNextAt) > 0) clockSyncStart(false);
  else if (!wifiWanted() && syState == SY_IDLE && wifiUp && screen != SCR_UPDATE) wifiOff();
  if (!saverActive && saverIdx && syState == SY_IDLE && screen != SCR_SCOPE && screen != SCR_UPDATE && screen != SCR_KB &&
      (uint32_t)(millis() - lastActivity) > (uint32_t)SAVER_MINS[saverIdx] * 60000UL) saverStart();
  if (syState != SY_IDLE) clockSyncService(now);
  presetScanService(now);
  { static uint32_t tNight = 0;
    if (nightDim && (int32_t)(now - tNight) > 30000 && !dimmed && !saverActive && screen != SCR_UPDATE && screen != SCR_SCOPE) { tNight = now; blSet(effBright()); } }
  if (batWarnEvent) {                                          // low-battery message
    toast(batWarnEvent == 2 ? "BATTERY CRITICAL - CHARGE NOW" : "LOW BATTERY - CHARGE SOON", 5000, true);
    batWarnEvent = 0;
  }
  if (screen == SCR_MAIN && batP <= 15 && batV > 2.5f && (int32_t)(now - tBlink) > 500) { tBlink = now; batBlink = !batBlink; dirty |= D_STATUS; }
  // screen dimming
  if (!dimmed && dimIdx && screen != SCR_SCOPE && screen != SCR_UPDATE &&
      (uint32_t)(millis() - lastActivity) > (uint32_t)DIM_SECS[dimIdx] * 1000UL) { dimmed = true; blSet(1); }   // fresh millis(): 'now' can be older than lastActivity
  // sleep timer
  if (sleepAt && screen != SCR_UPDATE) {
    int32_t left = (int32_t)(sleepAt - now);
    if (left <= 0) goToSleep();
    else if (left <= 60000 && !sleepWarned) { sleepWarned = true; toast("SLEEPING IN 1 MINUTE", 5000); }
  }
  static bool crashCleared = false;
  if (!crashCleared && now > 25000) { crashCleared = true; if (prefs.getUChar("crashn", 0)) prefs.putUChar("crashn", 0); }   // it ran 25 s: not a crash loop
  static uint32_t tSaveClk = 0;
  if (timeSynced && (int32_t)(now - tSaveClk) > 600000UL) { tSaveClk = now; saveClock(); }
  if (saveAt && now > saveAt) saveSettings();
  if (namesDirty && (int32_t)(now - tNames) > 20000) { tNames = now; namesDirty = false; namesSave(); }
  if (screen != SCR_SCOPE) delay(2);
}

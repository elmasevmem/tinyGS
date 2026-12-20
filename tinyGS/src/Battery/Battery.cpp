/*
  Battery.cpp - Battery voltage and SoC temperature for battery powered boards
*/
#include "Battery.h"
#include "../ConfigManager/ConfigManager.h"
#include "../Logger/Logger.h"
#include <LittleFS.h>
#include "../Storage/Storage.h"
#include "../Options/Options.h"
#include "../Stats/Stats.h"
#include "../Logger/ConsoleLog.h"
#include <WiFi.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include "../Radio/Radio.h"
#include "../Display/Display.h"

namespace {
  // LightTracker Plus 1.0: battery divider on GPIO1 (lightaprs/LightTracker-Plus-1.0 All_Modules_Test.ino).
  // The example uses x5.65 with its own ADC curve; with analogReadMilliVolts() the factor was
  // calibrated against a multimeter: 3.624 V measured / 543 mV at the pin, 3.615 V / 529 mV -> x6.75,
  // then raised so a fully charged cell (4.18 V shown at x6.75) reads 4.20 V -> x6.78.
  const uint8_t  LT_PLUS_VBAT_PIN   = 1;
  const float    LT_PLUS_VBAT_SCALE = 6.78f;   // battery voltage / ADC pin voltage

  const uint32_t INTERVAL_MS = 30000;
  const uint8_t  SAMPLES     = 64;    // spread over ~32 ms to average out WiFi/radio current spikes

  float    vbat = 0;
  float    temp = 0;
  uint32_t lastRead = 0;
  bool     measured = false;

  // ---- low battery protection ----
  const float    LOW_WARN_V     = 3.40f;
  const float    LOW_CUTOFF_V   = 3.30f;
  const float    LOW_RESUME_V   = 3.60f;   // hysteresis: a resting cell rebounds above the cut-off, so only resume when charging
  const float    NO_BATTERY_V   = 2.50f;   // below this the reading is not a battery (nothing to protect)
  const uint32_t LOW_SLEEP_S    = 30 * 60;
  const gpio_num_t LT_PLUS_RADIO_VCC = GPIO_NUM_21;

  // Heltec Wireless Stick V3: VBAT - 390k - GPIO1 - 100k - GND (x4.9), switched on by GPIO37 (ADC_Ctrl).
  // Libraries drive GPIO37 LOW to switch it on; later boards of the V3 family are reported to need HIGH, so the
  // first reading tries both and keeps the level that gives the higher voltage. Factor to be calibrated.
  const uint8_t    WS_VBAT_PIN   = 1;
  const gpio_num_t WS_VBAT_CTRL  = GPIO_NUM_37;
  const gpio_num_t WS_VEXT       = GPIO_NUM_36;   // OLED power, LOW = on
  const float      WS_VBAT_SCALE = 4.9f;
  int8_t wsCtrlLevel = -1;
  bool   wsDetected = false;
  float  wsLo = 0, wsHi = 0;   // GPIO1 mV with GPIO37 LOW / HIGH at the first reading                        // GPIO37 level that switches the divider on, -1 = not known yet

  RTC_DATA_ATTR bool sleepIsStick = false;        // the board that went to protection sleep was the Wireless Stick

  RTC_DATA_ATTR bool protectSleep = false; // survives deep sleep: set while the board sleeps to protect the battery
  uint8_t  belowCutoff = 0;
  bool     warned = false;

  // ---- history ----
  const uint32_t HIST_INTERVAL_S = 1800;         // one point every 30 min (was 5 min: 12 KB of RAM)
  const size_t   HIST_LEN        = 336;          // 7 days (2 KB in RAM and in flash)
  const uint8_t  HIST_SAVE_EVERY = 1;            // write to flash at every point (every 30 min) ...
  const uint16_t HIST_SAVE_LOW_MV = 3400;        // ... or at every point when the battery is low
  const uint32_t HIST_MAGIC_OLD  = 0x42484931;   // "BHI1": whole history rewritten at every save
  const uint32_t HIST_MAGIC      = 0x42484932;   // "BHI2": records appended (Storage::RecordLog)
  const char*    HIST_FILE       = "/bathist.bin";

  struct __attribute__((packed)) HistPoint { uint32_t t; uint16_t mv; };
  HistPoint hist[HIST_LEN];
  size_t   histHead = 0;     // index of the oldest point
  size_t   histCount = 0;
  uint8_t  unsaved = 0;      // newest points not in the file yet
  bool     needRewrite = false;
  bool     fsReady = false;
  bool     histLoaded = false;
  Storage::RecordLog histLog(HIST_FILE, HIST_MAGIC, sizeof(HistPoint), HIST_LEN);

  const void* histAll(size_t i) { return &hist[(histHead + i) % HIST_LEN]; }
  const void* histNew(size_t i) { return &hist[(histHead + histCount - unsaved + i) % HIST_LEN]; }

  void histLoad()
  {
    histLoaded = true;
    fsReady = Storage::begin();
    if (!fsReady)
      return;
    bool otherFormat = false;
    histCount = histLog.load(hist, otherFormat);
    histHead = 0;
    if (otherFormat) {
      // convert the "BHI1" file (count + all points) once
      File f = LittleFS.open(HIST_FILE, "r");
      uint32_t magic = 0; uint16_t n = 0;
      if (f && f.read((uint8_t*)&magic, 4) == 4 && magic == HIST_MAGIC_OLD && f.read((uint8_t*)&n, 2) == 2 && n <= HIST_LEN &&
          f.read((uint8_t*)hist, n * sizeof(HistPoint)) == n * sizeof(HistPoint))
        histCount = n;
      if (f) f.close();
      histLog.rewrite(histCount, histAll);
    }
    // points closer than the interval (saved by an older version, every 5 min): keep one per interval
    size_t kept = 0;
    for (size_t i = 0; i < histCount; i++)
      if (kept == 0 || hist[i].t - hist[kept - 1].t >= HIST_INTERVAL_S - 60)
        hist[kept++] = hist[i];
    if (kept < histCount) {
      histCount = kept;
      histLog.rewrite(histCount, histAll);
    }
    Log::console(PSTR("Battery history: %u points loaded"), (unsigned)histCount);
  }

  void histSave()
  {
    if (!fsReady) { unsaved = 0; return; }
    if (needRewrite || unsaved > histCount)
      histLog.rewrite(histCount, histAll);
    else if (unsaved)
      histLog.append(unsaved, histNew, histCount, histAll);
    unsaved = 0;
    needRewrite = false;
  }

  void histRecord(float v)
  {
    time_t now = time(NULL);
    if (now < 1600000000) return;                // clock not synced yet
    if (histCount > 0) {
      uint32_t last = hist[(histHead + histCount - 1) % HIST_LEN].t;
      if ((uint32_t)now < last) {
        // clock behind the last point (after a restart it can be minutes behind until NTP corrects it):
        // wait; more than a day behind (a wrong time was saved): drop only the points "in the future"
        if (last - (uint32_t)now < 86400) return;
        while (histCount && hist[(histHead + histCount - 1) % HIST_LEN].t > (uint32_t)now) histCount--;
        unsaved = 0;
        needRewrite = true;
      } else if ((uint32_t)now - last < HIST_INTERVAL_S) {
        return;
      }
    }
    HistPoint p = { (uint32_t)now, (uint16_t)(v * 1000.0f + 0.5f) };
    if (histCount < HIST_LEN) {
      hist[(histHead + histCount) % HIST_LEN] = p;
      histCount++;
    } else {
      hist[histHead] = p;
      histHead = (histHead + 1) % HIST_LEN;
    }
    if (++unsaved >= HIST_SAVE_EVERY || p.mv < HIST_SAVE_LOW_MV)
      histSave();
  }

  // Typical 18650 Li-ion resting voltage -> charge %
  const float curveV[] = { 3.30f, 3.50f, 3.60f, 3.70f, 3.80f, 3.90f, 4.00f, 4.10f, 4.20f };
  const int   curveP[] = { 0,     6,     15,    30,    48,    63,    78,    90,    100   };

  float lastPinMv = 0;

  float pinMilliVolts(uint8_t pin)
  {
    uint32_t sum = 0;
    for (uint8_t i = 0; i < SAMPLES; i++)
    {
      sum += analogReadMilliVolts(pin);   // calibrated ADC reading in mV
      delayMicroseconds(500);
    }
    lastPinMv = sum / (float)SAMPLES;
    return lastPinMv;
  }

  float stickPinMv(int level)
  {
    pinMode(WS_VBAT_CTRL, OUTPUT);
    digitalWrite(WS_VBAT_CTRL, level);
    delay(5);
    float mv = pinMilliVolts(WS_VBAT_PIN);
    pinMode(WS_VBAT_CTRL, INPUT);       // divider off between readings (no current from the battery)
    return mv;
  }

  // battery voltage / ADC pin voltage: Station options value, or the board's default
  float scaleFor(bool stick)
  {
    float f = Options::get().batScale;
    return (f >= 1.0f && f <= 20.0f) ? f : (stick ? WS_VBAT_SCALE : LT_PLUS_VBAT_SCALE);
  }

  float readVbat(bool stick)
  {
    if (!stick)
      return pinMilliVolts(LT_PLUS_VBAT_PIN) * scaleFor(false) / 1000.0f;
    if (wsCtrlLevel < 0) {
      float lo = stickPinMv(LOW), hi = stickPinMv(HIGH);
      wsCtrlLevel = hi > lo + 100 ? HIGH : LOW;   // LOW (the known level for this board) unless HIGH is clearly the one
      wsLo = lo;
      wsHi = hi;
      lastPinMv = wsCtrlLevel == HIGH ? hi : lo;
      Serial.printf("Battery (Wireless Stick V3): GPIO1 %.0f mV with GPIO37 LOW, %.0f mV with HIGH; using %s, x%.2f = %.2f V\n",
                    lo, hi, wsCtrlLevel ? "HIGH" : "LOW", scaleFor(true), lastPinMv * scaleFor(true) / 1000.0f);
      wsDetected = true;   // logged by update(): the logger may not run yet during bootCheck()
      return lastPinMv * scaleFor(true) / 1000.0f;
    }
    return stickPinMv(wsCtrlLevel) * scaleFor(true) / 1000.0f;
  }

  bool isStick()
  {
#if CONFIG_IDF_TARGET_ESP32S3
    return ConfigManager::getInstance().getBoard() == HELTEC_WSTICK_V3;
#else
    return false;
#endif
  }
}

static void protectDeepSleep();

bool Battery::available()
{
#if CONFIG_IDF_TARGET_ESP32S3
  uint8_t b = ConfigManager::getInstance().getBoard();
  return b == LIGHTTRACKER_PLUS_V1 || b == HELTEC_WSTICK_V3;
#else
  return false;
#endif
}

void Battery::update()
{
  if (measured && millis() - lastRead < INTERVAL_MS)
    return;
  lastRead = millis();

  temp = temperatureRead();

  if (!available())
    return;

  float v = readVbat(isStick());
  if (wsDetected) {
    wsDetected = false;
    Log::console(PSTR("Battery (Wireless Stick V3): GPIO1 %.0f mV with GPIO37 LOW, %.0f mV with HIGH; using %s, x %.3f = %.2f V"),
                 wsLo, wsHi, wsCtrlLevel ? "HIGH" : "LOW", Battery::scale(), v);
  }
  // smooth small changes, follow big jumps (battery inserted / removed) immediately
  if (!measured || fabsf(v - vbat) > 0.15f * vbat)
    vbat = v;
  else
    vbat = 0.75f * vbat + 0.25f * v;
  measured = true;

  if (!histLoaded)
    histLoad();
  histRecord(vbat);

  // low battery protection
  if (vbat <= NO_BATTERY_V)
    return;
  if (vbat < LOW_WARN_V && !warned) {
    warned = true;
    Log::console(PSTR("Battery low: %.2f V. Below %.2f V the station will sleep to protect the battery."), vbat, LOW_CUTOFF_V);
  } else if (vbat >= LOW_WARN_V + 0.05f) {
    warned = false;
  }
  belowCutoff = (v > NO_BATTERY_V && v < LOW_CUTOFF_V) ? belowCutoff + 1 : 0;   // raw readings, so the smoothing cannot delay it
  if (belowCutoff >= 2 && Options::batteryProtect() && ConfigManager::getInstance().getBatteryProtect()) {
    Log::console(PSTR("Battery %.2f V: below %.2f V, turning off radio, display and WiFi and sleeping. Charge the battery; the station resumes from %.2f V."), v, LOW_CUTOFF_V, LOW_RESUME_V);
    histSave();
    Stats::flush();
    ConsoleLog::flush();
    delay(500);   // let the log reach the console
    if (Radio::getInstance().isReady())
      Radio::getInstance().moduleSleep();
    displayTurnOff();
    WiFi.disconnect(true);
    sleepIsStick = isStick();
    if (!sleepIsStick) {
      pinMode(LT_PLUS_RADIO_VCC, OUTPUT);
      digitalWrite(LT_PLUS_RADIO_VCC, LOW);
    }
    protectDeepSleep();
  }
}

void Battery::flush()
{
  if (histLoaded && (unsaved || needRewrite))
    histSave();
}

float Battery::voltage()
{
  return measured ? vbat : 0;
}

static void protectDeepSleep()
{
  protectSleep = true;
  esp_sleep_enable_timer_wakeup(1000000ULL * LOW_SLEEP_S);
  if (sleepIsStick) {
    // Wireless Stick: radio already in sleep mode; OLED power (Vext) off
    pinMode(WS_VEXT, OUTPUT);
    digitalWrite(WS_VEXT, HIGH);
    gpio_hold_en(WS_VEXT);
  } else
    gpio_hold_en(LT_PLUS_RADIO_VCC);   // keep the E22 module unpowered while sleeping
  gpio_deep_sleep_hold_en();
  Serial.flush();
  esp_deep_sleep_start();
}

void Battery::bootCheck()
{
#if CONFIG_IDF_TARGET_ESP32S3
  // release the radio VCC pin held low during a protection sleep, so Radio::init() can power the module again
  gpio_hold_dis(LT_PLUS_RADIO_VCC);
  gpio_hold_dis(WS_VEXT);
  gpio_deep_sleep_hold_dis();

  // Only after our own protection sleep: the configuration is not loaded yet (loading it counts the boot for
  // the fail-safe boot loop detection), and RTC memory says this is a LightTracker Plus that went to sleep.
  if (!protectSleep)
    return;
  float v = readVbat(sleepIsStick);
  if (v > NO_BATTERY_V && v < LOW_RESUME_V)
  {
    Serial.printf("Battery %.2f V: still below %.2f V, sleeping %u min to protect it\n", v, LOW_RESUME_V, (unsigned)(LOW_SLEEP_S / 60));
    if (!sleepIsStick) {
      pinMode(LT_PLUS_RADIO_VCC, OUTPUT);
      digitalWrite(LT_PLUS_RADIO_VCC, LOW);
    }
    protectDeepSleep();
  }
  protectSleep = false;
  Serial.printf("Battery %.2f V: resuming after low battery sleep\n", v);
#endif
}

bool Battery::low()
{
  return available() && measured && vbat < LOW_WARN_V;
}

int Battery::percentFor(uint16_t mv)
{
  float v = mv / 1000.0f;
  const int n = sizeof(curveV) / sizeof(curveV[0]);
  if (v <= curveV[0]) return 0;
  if (v >= curveV[n - 1]) return 100;
  for (int i = 1; i < n; i++)
    if (v < curveV[i])
      return curveP[i - 1] + (int)((v - curveV[i - 1]) / (curveV[i] - curveV[i - 1]) * (curveP[i] - curveP[i - 1]));
  return 100;
}

int Battery::percent()
{
  if (!available() || !measured)
    return -1;
  return percentFor((uint16_t)(vbat * 1000.0f + 0.5f));
}

size_t Battery::historyCount()
{
  return histCount;
}

bool Battery::historyPoint(size_t i, uint32_t& epoch, uint16_t& mv)
{
  if (i >= histCount) return false;
  const HistPoint& p = hist[(histHead + i) % HIST_LEN];
  epoch = p.t;
  mv = p.mv;
  return true;
}

uint32_t Battery::historyInterval()
{
  return HIST_INTERVAL_S;
}

float Battery::defaultScale()
{
  return isStick() ? WS_VBAT_SCALE : LT_PLUS_VBAT_SCALE;
}

float Battery::scale()
{
  return scaleFor(isStick());
}

float Battery::pinMilliVolts()
{
  return lastPinMv;
}

// A calibration divides the multimeter reading by the pin voltage. One reading (64 samples in 32 ms) varies by
// about 1 % with the WiFi and radio current, which became a 1 % error in the factor; 16 of them are averaged.
float Battery::pinMilliVoltsAvg()
{
  if (!available())
    return 0;
  bool stick = isStick();
  float sum = 0;
  for (int i = 0; i < 16; i++) {
    sum += stick ? stickPinMv(wsCtrlLevel < 0 ? LOW : wsCtrlLevel) : ::pinMilliVolts(LT_PLUS_VBAT_PIN);
    delay(20);
  }
  lastPinMv = sum / 16;
  return lastPinMv;
}

void Battery::remeasure()
{
  measured = false;   // update() measures at once and takes the value without smoothing
}

float Battery::socTemp()
{
  return temp;
}

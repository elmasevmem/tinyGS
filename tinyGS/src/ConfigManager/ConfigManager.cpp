/*
  ConfigManager.cpp - Config Manager class

  Copyright (C) 2020 -2021 @G4lile0, @gmag12 and @dev_4m1g0

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#include "./ConfigManager.h"
#include "../Mqtt/MQTT_Client.h"
#include "../Logger/Logger.h"
#include "../Radio/Radio.h"
#include "../Display/graphics.h"
#include "../Mqtt/MQTT_credentials.h"
#include "ArduinoJson.h"
#include "../Battery/Battery.h"
#include "../Options/Options.h"
#include "../Stats/Stats.h"
#include "../ResetReason.h"

static String htmlEscape(const String& in);
#include "../Stats/PacketLog.h"
#include "../Logger/ConsoleLog.h"
#include "../OTA/GithubUpdate.h"
#include <esp_timer.h>

// "3.95 V (72%)", or "-" when there is no battery reading (no commas: used in the refresh data)
static String batteryString()
{
  if (!Battery::available() || Battery::percent() < 0)
    return "-";
  return String(Battery::voltage(), 2) + " V (" + String(Battery::percent()) + "%)" + (Battery::low() ? " <span class='R'>LOW</span>" : "");
}

// "01.12 19:22 (up 1d 03:12)": local boot time and uptime (no commas: used in the refresh data).
// Uptime comes from the 64-bit esp_timer, because millis() wraps after 49.7 days.
// The boot time is fixed the first time the clock is synced, so later NTP corrections do not move it.
static String bootString()
{
  uint32_t up = (uint32_t)(esp_timer_get_time() / 1000000);
  char upBuf[24];
  if (up >= 86400)
    snprintf(upBuf, sizeof(upBuf), "%lud %02lu:%02lu", (unsigned long)(up / 86400), (unsigned long)(up % 86400 / 3600), (unsigned long)(up % 3600 / 60));
  else
    snprintf(upBuf, sizeof(upBuf), "%02lu:%02lu", (unsigned long)(up / 3600), (unsigned long)(up % 3600 / 60));

  static time_t bootEpoch = 0;
  time_t now = time(NULL);
  if (bootEpoch == 0 && now > 1600000000)   // clock synced
    bootEpoch = now - up;
  if (bootEpoch == 0)
    return "up " + String(upBuf);

  struct tm* t = localtime(&bootEpoch);
  char buf[48];
  snprintf(buf, sizeof(buf), "%02d.%02d %02d:%02d (up %s)", t->tm_mday, t->tm_mon + 1, t->tm_hour, t->tm_min, upBuf);
  return String(buf);
}

// "137 KB (largest block 55 KB; lowest 90 KB)": free heap now, the largest block that can be allocated (TLS and
// the GitHub download need a large one) and the lowest free heap since the start. No commas: refresh data.
static String heapString()
{
  uint32_t fr = ESP.getFreeHeap(), big = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), lo = ESP.getMinFreeHeap();
  char buf[72];
  snprintf(buf, sizeof(buf), "%s%u KB (largest block %u KB; lowest %u KB)%s", big < 30 * 1024 ? "<span class='R'>" : "",
           (unsigned)(fr / 1024), (unsigned)(big / 1024), (unsigned)(lo / 1024), big < 30 * 1024 ? "</span>" : "");
  return String(buf);
}

// "2 (last 21.12 00:19: connection lost (loop paused 100 s))": MQTT drops since the start. No commas: refresh data.
static String mqttDropString()
{
  MQTT_Client& m = MQTT_Client::getInstance();
  if (!m.dropCount())
    return "0";
  char when[24] = "";
  time_t t = m.lastDropTime();
  if (t)
  {
    struct tm lt;
    localtime_r(&t, &lt);
    strftime(when, sizeof(when), "%d.%m %H:%M: ", &lt);
  }
  char buf[96];
  snprintf(buf, sizeof(buf), "%u (last %s%s)", (unsigned)m.dropCount(), when, m.lastDropWhy());
  return String(buf);
}
#if ARDUINOJSON_USE_LONG_LONG == 0 && !PLATFORMIO
#error "Using Arduino IDE is not recommended, please follow this guide https://github.com/G4lile0/tinyGS/wiki/Arduino-IDE or edit /ArduinoJson/src/ArduinoJson/Configuration.hpp and amend to #define ARDUINOJSON_USE_LONG_LONG 1 around line 68"
#endif
/*

id_   Part   Freq. Range L.Bud(dB) RXCurrent(mA) FSK Max DR(kbps) LoRa DR (kbps) Max Sensitivity(dBm) TX Power(dBm)
1    SX1278    137–525     168       11              300          0.018–40           -148              +20
2    SX1276    137–1020    168       11              300         0.018–40            -148              +20

5    SX1268    410–810     170       4.6             300         0.018–62.5          -148              +22
6    SX1262    150–960     170       4.6             300         0.018–62.5          -148              +22

8    SX1280    2.4–2.5Ghz  130       5.5            2000         0.476-202           -132              +12.5

na   SX1272    862–1020    158       10              300           0.3–40            -138              +20
na   SX1273    862–1020    150       10              300           1.7–40            -130              +20
na   SX1277    137–1020    158       11              300           1.7–40            -138              +20
na   SX1279    137–960     168       11              300          0.018–40           -148              +20
na   SX1261    150–960     163       4.6             300         0.018–62.5          -148              +15
na   SX1281    2.4–2.5Ghz  130       5.5            2000         0.476-202           -132              +12.5
10   LR1121    150–960     163       4.6             300         0.018–62.5          -148              +15


*/

ConfigManager::ConfigManager()
    : IotWebConf2(thingName, &dnsServer, &server, initialApPassword, configVersion), server(80), gsConfigHtmlFormatProvider(*this), boards{
  //OLED_add, OLED_SDA,  OLED_SCL, OLED_RST, PROG_BUTTON, BOARD_LED,      L_SX127X?,   L_NSS, L_DI00, L_DI01, L_BUSSY, L_RST,  L_MISO, L_MOSI, L_SCK, L_TCXO_V, RX_EN, TX_EN,   BOARD
#if CONFIG_IDF_TARGET_ESP32S3
  {      0x3c,       17,        18,       21,           0,        35,      RADIO_SX1262,    8,   UNUSED,   14,      13,   12,      11,     10,     9,     1.6f,   UNUSED, UNUSED, "150–960Mhz - HELTEC LORA32 V3 SX1262"    },  // SX1262
  {      0x3c,       17,        18,     UNUSED,         0,        35,      RADIO_SX1278,    8,      6,     14,   UNUSED,  12,      11,     10,     9,     0.0f,   UNUSED, UNUSED, "Custom ESP32-S3 433MHz SX1278"     },  // SX1278 @g4lile0
  {      0x3c,       17,        18,     UNUSED,         0,         3,      RADIO_SX1262,   10,   UNUSED,    1,       4,    5,      13,     11,    12,     1.6f,   UNUSED, UNUSED, "433 Mhz TTGO T-Beam Sup SX1262 V1.0"    }, // SX1268 @ Stephen
  {      0x3c,       18,        17,       21,           0,        35,      RADIO_LR1121,    8,   UNUSED,   14,      13,   12,      11,     10,     9,     1.8f,   UNUSED, UNUSED, "EBYTE EoRa-HUB ESP32S3 + LR1121"    }, // LR1121 @ G4lile0
  {      0x3c,       17,        18,     UNUSED,         0,        37,      RADIO_SX1280,    7,   UNUSED,    9,   UNUSED,   8,       3,      6,     5,     0.0f,       21,     10, "2.4Ghz LILYGO SX1280"    }, // SX1280 @ K4KDR
  {      0x3c,        3,         4,     UNUSED,         0,        16,      RADIO_SX1268,   10,   UNUSED,    5,       6,    9,      13,     11,    12,     1.8f,       42,     14, "433MHz QRP Labs LightTracker Plus 1.0 SX1268"    }, // SX1268 (E22-400M30S) @ elmasevmem
  {      0x3c,       17,        18,       21,           0,        35,      RADIO_SX1262,    8,   UNUSED,   14,      13,   12,      11,     10,     9,     1.6f,   UNUSED, UNUSED, "433MHz HELTEC Wireless Stick V3 SX1262 (64x32 OLED)"    }, // SX1262, same pins as the LoRa32 V3 @ elmasevmem

  #elif CONFIG_IDF_TARGET_ESP32C3
  {      0x3c,        0,        1,       UNUSED,        20,       21,      RADIO_SX1262,    8,   UNUSED,    3,      4,     5,       6,      7,    10,     1.6f,    UNUSED, UNUSED, "433MHz HELTEC LORA32 HT-CT62 SX1262" },  // SX1262  @gargomoma
  {      0x3c,        0,        1,       UNUSED,        20,       21,      RADIO_SX1278,    8,     4,   UNUSED,  UNUSED,   5,       6,      7,    10,     0.0f,    UNUSED, UNUSED, "Custom ESP32-C3 433MHz SX1278"     },  // SX1278 @gargomoma
#else
  {      0x3c,        4,        15,       16,           0,        25,      RADIO_SX1278,    18,     26,     12,   UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "433MHz HELTEC WiFi LoRA 32 V1" },      // SX1278 @4m1g0
  {      0x3c,        4,        15,       16,           0,        25,      RADIO_SX1276,    18,     26,     12,   UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "863-928MHz HELTEC WiFi LoRA 32 V1" },  // SX1276
  {      0x3c,        4,        15,       16,           0,        25,      RADIO_SX1278,    18,     26,     35,   UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "433MHz HELTEC WiFi LoRA 32 V2" },      // SX1278 @4m1g0  
  {      0x3c,        4,        15,       16,           0,        25,      RADIO_SX1276,    18,     26,     35,   UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "863-928MHz HELTEC WiFi LoRA 32 V2" },  // SX1276
  {      0x3c,        4,        15,       16,           0,         2,      RADIO_SX1278,    18,     26,   UNUSED, UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "433Mhz  TTGO LoRa 32 v1"        },     // SX1278 @g4lile0 
  {      0x3c,        4,        15,       16,           0,         2,      RADIO_SX1276,    18,     26,   UNUSED, UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "868-915MHz TTGO LoRa 32 v1"        },  // SX1276
  {      0x3c,       21,        22,     UNUSED,         0,        22,      RADIO_SX1278,    18,     26,     33,   UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "433MHz TTGO LoRA 32 v2"        },      // SX1278  @TCRobotics
  {      0x3c,       21,        22,       16,           0,        22,      RADIO_SX1276,    18,     26,     33,   UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "868-915MHz TTGO LoRA 32 v2"        },  // SX1276
  {      0x3c,       21,        22,       16,          39,        22,      RADIO_SX1278,    18,     26,     33,     32,    14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "433MHz T-BEAM + OLED"        },        // SX1278
  {      0x3c,       21,        22,       16,          39,        22,      RADIO_SX1276,    18,     26,     33,     32,    14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "868-915MHz T-BEAM + OLED"        },    // SX1276
  {      0x3c,       21,        22,       16,           0,        25,      RADIO_SX1268,     5,   UNUSED,   27,     26,    14,      19,     23,    18,     0.0f,   UNUSED, UNUSED, "Custom ESP32 Wroom + SX126x (Crystal)"  }, // SX1268 @4m1g0, @lillefyr
  {      0x3c,       21,        22,     UNUSED,         0,        25,      RADIO_SX1268,    18,   UNUSED,   33,     32,    14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "TTGO LoRa 32 V2 Modified with module SX126x (crystal)"  }, // SX1268 @TCRobotics
  {      0x3c,       21,        22,       16,           0,        25,      RADIO_SX1268,     5,   UNUSED,    2,     13,    26,      19,     23,    18,     1.6f,   UNUSED, UNUSED, "Custom ESP32 Wroom + SX126x DRF1268T (TCX0) (5, 2, 26, 13)"  }, // SX1268 @sdey76
  {      0x3c,       21,        22,       16,           0,        25,      RADIO_SX1268,     5,   UNUSED,   26,     12,    14,      19,     23,    18,     1.6f,   UNUSED, UNUSED, "Custom ESP32 Wroom + SX126x DRF1268T (TCX0) (5, 26, 14, 12)"  }, // SX1268 @imants
  {      0x3c,       21,        22,     UNUSED,        38,        22,      RADIO_SX1278,    18,     26,     33,   UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "433MHz T-BEAM V1.0 + OLED"     },       // SX1278 @fafu
  {      0x3c,       21,        22,       16,           0,         2,      RADIO_SX1268,     5,   UNUSED,   34,     32,    14,      19,     27,    18,     1.6f,   UNUSED, UNUSED, "433MHz FOSSA 1W Ground Station"  },     // SX1268 @jgromes
  {      0x3c,       21,        22,       16,           0,         2,      RADIO_SX1276,     5,   UNUSED,   34,     32,    14,      19,     27,    18,     1.6f,   UNUSED, UNUSED, "868-915MHz FOSSA 1W Ground Station"  }, //SX1276 @jgromes
  {      0x3c,       21,        22,     UNUSED,         0,        22,      RADIO_SX1280,     5,     26,     34,     32,    14,      19,     27,    18,     0.0f,   UNUSED, UNUSED, "2.4GHz ESP32 + SX1280"  },              //SX1280 @g4lile0
  {      0x3c,       21,        22,     UNUSED,        38,        22,      RADIO_SX1276,    18,     26,     33,   UNUSED,  14,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "868-915MHz T-BEAM V1.0 + OLED"     },   // SX1276 @fafu
  {      0x3c,       21,        22,     UNUSED,         0,        25,      RADIO_SX1278,    18,     26,     33,   UNUSED,  23,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "433MHz LILYGO T3_V1.6.1"     },         // SX1278
  {      0x3c,       21,        22,     UNUSED,         0,        25,      RADIO_SX1276,    18,     26,     33,   UNUSED,  23,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "868-915MHz LILYGO T3_V1.6.1"     },     // SX1276
  {      0x3c,       21,        22,     UNUSED,         0,        25,      RADIO_SX1276,    18,     26,   UNUSED,   32,    23,      19,     27,     5,     0.0f,   UNUSED, UNUSED, "868-915MHz LILYGO T3_V1.6.1 TCXO"    }, // SX1276
  {      0x3c,       21,        22,     UNUSED,        38,         4,      RADIO_SX1268,    18,     26,     33,     32,    23,      19,     27,     5,     1.6f,   UNUSED, UNUSED, "433 Mhz T-Beam SX1268 V1.0"    }, // SX1268 @ Antonio 
  

 #endif
  }
{
  server.on(ROOT_URL, [this] { handleRoot(); });
 // server.on(FAVICON_URL, [this] { handleImage(FAVICON_PNG, sizeof(FAVICON_PNG)); });
  server.on(CONFIG_URL, [this] { handleConfig(); });
  server.on(DASHBOARD_URL, [this] { handleDashboard(); });
  server.on(APPJS_URL, [this] { handleAppJs(); });
  server.on(RESTART_URL, [this] { handleRestart(); });
  server.on(REFRESH_CONSOLE_URL, [this] { handleRefreshConsole(); });
  server.on(REFRESH_WORLDMAP_URL, [this] { handleRefreshWorldmap(); });
  server.on(BATTERY_URL, [this] { handleBatteryHistory(); });
  server.on(PERF_URL, [this] { handlePerf(); });
  server.on(SELECTION_URL, [this] { handleSelection(); });
  server.on(OPTIONS_URL, [this] { handleOptions(); });
  server.on(GITHUB_UPDATE_URL, [this] { handleGithubUpdate(); });
  // the download runs in loop(): it calls this so the update page can follow its progress
  GithubUpdate::setServiceHook([] { ConfigManager::getInstance().server.handleClient(); });
  server.on(PACKETS_CSV_URL, [this] { handlePacketsCsv(); });
  server.on(CONSOLE_TXT_URL, [this] { handleConsoleTxt(); });
  server.on(CONSOLE_CLEAR_URL, HTTP_POST, [this] { handleConsoleClear(); });
  server.on(PACKETS_CLEAR_URL, HTTP_POST, [this] { handlePacketsClear(); });
  setupUpdateServer(
      [this](const char *updatePath) {
        httpUpdater.setup(&server, updatePath);
#if defined(ESP32)
        httpUpdater.onBeforeRestart([this](size_t size) {
          Log::console(PSTR("Update by file upload (%u bytes) from %s installed, restarting"), (unsigned)size,
                       server.client().remoteIP().toString().c_str());
          setRestartCause("update by file upload");
          delay(50);   // the logger task writes the line
          Stats::flush();
          Battery::flush();
          ConsoleLog::flush();
        });
        // never two updates at once: a GitHub download writes the same flash partition
        httpUpdater.onCanStart([](String &why) {
          if (GithubUpdate::pending() || GithubUpdate::state() == 1) {
            why = F("an update from GitHub is in progress; wait until it ends");
            return false;
          }
          return true;
        });
        httpUpdater.onStart([] { Options::boost(); });   // restored by apply() if it fails; a success restarts
        httpUpdater.onFailed([this](size_t bytes, uint32_t ms, const String &why) {
          Options::apply();
          Log::console(PSTR("Update by file upload from %s not installed: %s (%u bytes in %u s; WiFi %d dBm, free memory %u bytes)"),
                       server.client().remoteIP().toString().c_str(), why.c_str(), (unsigned)bytes, (unsigned)(ms / 1000),
                       WiFi.isConnected() ? WiFi.RSSI() : 0, (unsigned)ESP.getFreeHeap());
        });
#endif
      },
      [this](const char *userName, char *password) { httpUpdater.updateCredentials(userName, password); });
  setHtmlFormatProvider(&gsConfigHtmlFormatProvider);
  formValidatorStd = std::bind(&ConfigManager::formValidator, this, std::placeholders::_1);
  setFormValidator(formValidatorStd);
  setConfigSavedCallback([this] { configSavedCallback(); });
  skipApStartup();

  // Customize own parameters
  getThingNameParameter()->label = "GroundStation Name (will be seen on the map)";
  getApPasswordParameter()->label = "Password for this dashboard (user is <b>admin</b>)";

  addSystemParameter(&latitudeParam);
  addSystemParameter(&longitudeParam);
  addSystemParameter(&tzParam);

  groupMqtt.addItem(&mqttServerParam);
  groupMqtt.addItem(&mqttPortParam);
  groupMqtt.addItem(&mqttUserParam);
  groupMqtt.addItem(&mqttPassParam);
  addParameterGroup(&groupMqtt);

  groupBoardConfig.addItem(&boardParam);
  groupBoardConfig.addItem(&oledBrightParam);
  groupBoardConfig.addItem(&AllowTxParam);
  groupBoardConfig.addItem(&remoteTuneParam);
  groupBoardConfig.addItem(&telemetry3rdParam);
  groupBoardConfig.addItem(&testParam);
  groupBoardConfig.addItem(&autoUpdateParam);
  addParameterGroup(&groupBoardConfig);

  groupAdvanced.addItem(&boardTemplateParam);
  groupAdvanced.addItem(&modemParam);
  groupAdvanced.addItem(&advancedConfigParam);
  addParameterGroup(&groupAdvanced);
}

void ConfigManager::handleRoot()
{
  // -- Let IotWebConf2 test and handle captive portal requests.
  if (handleCaptivePortal())
  {
    // -- Captive portal request were already served.
    return;
  }

  String s = String(FPSTR(IOTWEBCONF_HTML_HEAD));
//  s += "<link rel=\"icon\" href=\"" + String(FAVICON_URL) + "\"/>";
  s += "<style>" + String(FPSTR(IOTWEBCONF_HTML_STYLE_INNER)) + "</style>";
  s += FPSTR(IOTWEBCONF_HTML_HEAD_END);
  s += FPSTR(IOTWEBCONF_HTML_BODY_INNER);
  s += FPSTR(PAGE_TITLE_HTML);
  if ((getMqttServer()[0] == '\0') || (getMqttUser()[0] == '\0') || (getMqttPass()[0] == '\0')) {
    s += F("<div>Device is not connected to tinyGS:</div>"); 
    s += F("<table style=\"width:75%;\">");
    s += "<tr><td style=\"text-align:left;\">OTP code:</td><td style=\"text-align:left;\"><b>" + String(mqttCredentials.getOTPCode()) + "</b></td></tr>";
    s += "</table><br />";
}
  s += "<button onclick=\"window.location.href='" + String(DASHBOARD_URL) + "';\">Station dashboard</button><br /><br />";
  s += "<button onclick=\"window.location.href='" + String(CONFIG_URL) + "';\">Configure parameters</button><br /><br />";
  s += "<button onclick=\"window.location.href='" + String(OPTIONS_URL) + "';\">Station options</button><br /><br />";
  s += "<button onclick=\"window.location.href='" + String(GITHUB_UPDATE_URL) + "';\">Update from GitHub</button><br /><br />";
  s += "<button onclick=\"window.location.href='" + String(UPDATE_URL) + "';\">Upload new version</button><br /><br />";
  s += "<form method='post' action='" + String(RESTART_URL) + "' onsubmit=\"return confirm('Restart the station?');\"><button type='submit'>Restart Station</button></form><br />";
  
 if ((getThingName()[0] == 'M') && (getThingName()[2] == ' ')  && (getMqttPass()[0] == '\0')) {
    s += F("<table style=\"width:75%;\">");
    s += "<tr><td style=\"text-align:left;\">OTP code:</td><td style=\"text-align:left;\"><b><a href=\"https://tinygs.com/user/addstation\">" + String(mqttCredentials.getOTPCode()) + "</a></b></td></tr>"; 
    s += "</table><br />";
    s += F("<div>Default local dashboard credentials:</div>"); 
    s += F("<table style=\"width:75%;\">");
    s += F("<tr><td style=\"text-align:left;\">user:</td><td style=\"text-align:left;\"><b>admin</b></td></tr>");
    s += "<tr><td style=\"text-align:left;\">password:</td><td style=\"text-align:left;\"><b>" + String(getApPasswordParameter()->valueBuffer) + "</b></td></tr>";
    s += "</table>";
}

  
  s += FPSTR(IOTWEBCONF_HTML_END);

  s.replace("{v}", FPSTR(TITLE_TEXT));

  server.send(200, "text/html; charset=UTF-8", s);
}

void ConfigManager::handleImage(const char *data, size_t size)
{
  server.send_P(200, "image/png", data, size);
}

void ConfigManager::handleDashboard()
{
  if (getState() == IOTWEBCONF_STATE_ONLINE)
  {
    // -- Authenticate
    if (!server.authenticate(IOTWEBCONF_ADMIN_USER_NAME, getApPasswordParameter()->valueBuffer))
    {
      IOTWEBCONF_DEBUG_LINE(F("Requesting authentication."));
      server.requestAuthentication();
      return;
    }
  }

  // The page is sent in parts: built as one String it no longer fitted in memory on boards with the battery
  // chart, and String appends that fail are silently skipped (the last buttons went missing).
  server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html; charset=UTF-8", "");
  String s = String(FPSTR(IOTWEBCONF_HTML_HEAD));
  auto flush = [&]() {
    if (!s.length()) return;   // an empty chunk would end the reply
    s.replace("{v}", FPSTR(TITLE_TEXT));
    server.sendContent(s);
    s = "";
  };
  auto sendPgm = [&](const char* before, PGM_P text, const char* after) {
    flush();
    if (*before) server.sendContent(before);
    server.sendContent_P(text);
    if (*after) server.sendContent(after);
  };
  sendPgm("<style>", IOTWEBCONF_HTML_STYLE_INNER, "</style>");
  sendPgm("<style>", IOTWEBCONF_DASHBOARD_STYLE_INNER, "</style>");
  // The scripts (about 21 KB) are one file the browser keeps: its URL changes with the firmware version, so a
  // new version is fetched once and the dashboard sends only its own HTML afterwards.
  s += "<script src='" + String(APPJS_URL) + "?v=" + String(status.git_version) + "'></script>";
  s += FPSTR(IOTWEBCONF_HTML_HEAD_END);
  s += FPSTR(IOTWEBCONF_DASHBOARD_BODY_INNER);
  s += FPSTR(PAGE_TITLE_HTML);
    // build svg of world map with animated satellite position
  // the land is drawn by the browser (wmDraw() in app.js); only the satellite position comes from here
  s += "<div style='max-width:640px;margin:0 auto'><svg width='100%' height='auto' viewBox='0 0 262 134' xmlns='http://www.w3.org/2000/svg'>"
       "<rect x='1' y='1' width='262' height='134' stroke='gray' fill='none' stroke-width='2'/><g id='wmland'></g>";
  s += "<circle id='wmsatpos' cx='" + String(status.satPos[0] * 2 + 3) + "' cy='" + String(status.satPos[1] * 2 + 3) + "' stroke='red' fill='none' stroke-width='2'>"
       "<animate attributeName='r' values='2;4;6' dur='0.75s' repeatCount='indefinite'/></circle></svg></div>";
  flush();
  if ((getMqttServer()[0] == '\0') || (getMqttUser()[0] == '\0') || (getMqttPass()[0] == '\0')) {
    s += F("Device is not connected to tinyGS.<br /> OTP code:"); 
    s += "<div style=\"color:blue;\"><h3><a href=\"https://tinygs.com/user/addstation\">" + String(mqttCredentials.getOTPCode()) + "</a></h3></div>";
    }
  s += F("</div>");   // end of the centred block of the title and the map, as before
  // most looked at first: what is being listened to and the console, then the status cards and the statistics
  sendPgm("", SEL_BLOCK, "");
  sendPgm("", IOTWEBCONF_CONSOLE_BODY_INNER, "");
  s += "<div style='font-size:0.85em;color:#555;margin:4px 0 0 0;'>The console log is also kept in flash (" + String(ConsoleLog::bytes() / 1024) + " of " + String(ConsoleLog::capacity() / 1024) + " KB, written every 30 s). <a href='" + String(CONSOLE_TXT_URL) + "?h=24'>Download last 24 h</a> &middot; <a href='" + String(CONSOLE_TXT_URL) + "'>all</a> &middot; <form method='post' action='" + String(CONSOLE_CLEAR_URL) + "' style='display:inline' onsubmit=\"return confirm('Delete the saved console log?')\"><button type='submit' style='width:auto;line-height:1.4rem;font-size:0.8rem;padding:0 8px;background-color:#999;'>Clear</button></form></div>";




  s += F("<div class=\"card\"><h3>Groundstation Status</h3><table id=""gsstatus"">");
  s += "<tr><td>Name </td><td>" + String(getThingName()) + "</td></tr>";
  s += "<tr><td>Version </td><td>" + String(status.version) + "</td></tr>";
  s += "<tr><td>MQTT Server </td><td>" + String(status.mqtt_connected ? "<span class='G'>CONNECTED</span>" : "<span class='R'>NOT CONNECTED</span>") + "</td></tr>";
  s += "<tr><td>WiFi RSSI </td><td>" + String(WiFi.isConnected() ? "<span class='G'>CONNECTED</span>" : "<span class='R'>NOT CONNECTED</span>") + "</td></tr>";
  s += "<tr><td>Radio </td><td>" + String(Radio::getInstance().isReady() ? "<span class='G'>READY</span>" : "<span class='R'>NOT READY</span>") + "</td></tr>";
  s += "<tr><td>Noise floor </td><td>" + String(status.modeminfo.currentRssi) + "</td></tr>"; 
  s += F("</table></div>");


  s += F("<div class=\"card\"><h3>Modem Configuration</h3><table id=""modemconfig"">");
  s += "<tr><td>Modulation </td><td>" + String(status.modeminfo.modem_mode) + "</td></tr>";
  s += "<tr><td>Frequency </td><td>" + String(status.modeminfo.frequency) + "</td></tr>";
  s += "<tr><td>Freq. Offset </td><td>" + String(status.modeminfo.freqOffset) + "</td></tr>";

  if (strcmp(status.modeminfo.modem_mode, "LoRa") == 0)
  {
    s += "<tr><td>Spreading Factor </td><td>" + String(status.modeminfo.sf) + "</td></tr>";
    s += "<tr><td>Coding Rate </td><td>" + String(status.modeminfo.cr) + "</td></tr>";
    s += "<tr><td>Bandwidth </td><td>" + String(status.modeminfo.bw) + "</td></tr>";
  }
  else
  {
    s += "<tr><td>Bitrate </td><td>" + String(status.modeminfo.bitrate) + "</td></tr>";
    s += "<tr><td>Frequency dev </td><td>" + String(status.modeminfo.freqDev) + "</td></tr>";
    s += "<tr><td>Bandwidth </td><td>" + String(status.modeminfo.bw) + "</td></tr>";
  }

  char timeStr[10];  // "13:45:21 "
  time_t currentTime = time (NULL);
  if (currentTime > 0) {
      struct tm *timeinfo = gmtime (&currentTime);
      snprintf_P (timeStr, sizeof (timeStr), "%02d:%02d:%02d ", timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
  }
  else {
      timeStr[0] = '\0';
  }

  s += F("</table></div><div class=\"card\"><h3>Satellite Tracking Data</h3><table id=""satdata"">");
  s += "<tr><td>Listening to </td><td>" + String(status.modeminfo.satellite) + "</td></tr>";
  if (status.modeminfo.tle[0] != 0) {
    s += "<tr><td>Lat / Lon </td><td>" + String(status.tle.dSatLAT)+"º / "+  String(status.tle.dSatLON)+ "º </td></tr>";
    s += "<tr><td>Az / El / Range </td><td>" + String(status.tle.dSatAZ)+"º / "+  String(status.tle.dSatEL)+ "º / " + String(status.tle.dSatRange, 0) + " km</td></tr>";
      if (status.tle.freqComp) {
      s += "<tr><td>Doppler </td><td>" + String(status.tle.new_freqDoppler) + " Hz </td></tr>";
      } else {
        s += "<tr><td>Doppler </td><td> - </td></tr>";
      } 
    }
  else 
  {
    s += "<tr><td>Lat / Lon </td><td> - / - </td></tr>";
    s += "<tr><td>Az / El / Range </td><td> - / - / - </td></tr>";
    s += "<tr><td>Doppler </td><td>  -  </td></tr>";
  }
  
  

  s += "<tr><td>UTC Time </td><td>" + String(timeStr) + "</td></tr>";
  if (currentTime > 0) {
    struct tm *timeinfo = localtime (&currentTime);
    snprintf_P (timeStr, sizeof (timeStr), "%02d:%02d:%02d ", timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
  }
  else {
      timeStr[0] = '\0';
  }
  s += "<tr><td>Local Time </td><td>" + String(timeStr) + "</td></tr>";

  s += F("</table></div>");



  s += F("</table></div><div class=\"card\"><h3>Last Packet Received</h3><table id=""lastpacket"">");
  s += "<tr><td>Received at </td><td>" + String(status.lastPacketInfo.time) + "</td></tr>";
  s += "<tr><td>Signal RSSI </td><td>" + String(status.lastPacketInfo.rssi) + "</td></tr>";
  s += "<tr><td>Signal SNR </td><td>" + String(status.lastPacketInfo.snr) + "</td></tr>";
  s += "<tr><td>Frequency error </td><td>" + String(status.lastPacketInfo.frequencyerror) + "</td></tr>";
  s += "<tr><td colspan=\"2\" style=\"text-align:center;\">" + String(status.lastPacketInfo.crc_error ? "CRC ERROR!" : "") + "</td></tr>";
  s += F("</table></div>");
  // power card (refreshed by the page script through the pwbat / pwtemp / pwboot cell ids)
  s += F("<div class=\"card\"><h3>Power</h3><table id=\"power\">");
  if (Battery::available())
    s += "<tr><td>Battery </td><td id=\"pwbat\">" + batteryString() + "</td></tr>";
  s += "<tr><td>SoC temp. </td><td id=\"pwtemp\">" + String(Battery::socTemp(), 1) + " &deg;C</td></tr>";
  s += "<tr><td>Boot time </td><td id=\"pwboot\">" + bootString() + "</td></tr>";
  s += "<tr><td>Free memory </td><td id=\"pwheap\">" + heapString() + "</td></tr>";
  s += "<tr><td>MQTT drops </td><td id=\"pwmqtt\">" + mqttDropString() + "</td></tr>";
  s += "<tr><td>Last restart </td><td>" + String(resetWasCrash() ? "<span class='R'>" : "") + resetReasonText() + (resetWasCrash() ? "</span>" : "") + (restartCause()[0] ? ": " + htmlEscape(restartCause()) : String("")) + "</td></tr>";
  {
    uint32_t last;
    uint8_t n = brownoutsLastWeek(&last);
    String b = String(n);
    if (n)
    {
      time_t t = last;
      struct tm lt;
      localtime_r(&t, &lt);
      char when[24];
      strftime(when, sizeof(when), " (last %d.%m %H:%M)", &lt);
      b = "<span class='R'>" + b + when + "</span>";
    }
    s += "<tr><td>Brownouts, 7 days </td><td>" + b + "</td></tr>";
  }
  s += F("</table></div>");
  if (Battery::available())
    sendPgm("", BATTERY_HISTORY_BLOCK, "");
  sendPgm("", PERF_BLOCK, "");
  s += "<br /><button style='max-width: 1080px;' onclick=\"window.location.href='" + String(OPTIONS_URL) + "';\">Station options</button><br />";
  s += "<br /><button style='max-width: 1080px;' onclick=\"window.location.href='" + String(ROOT_URL) + "';\">Go Back</button><br /><br />";
  s += FPSTR(IOTWEBCONF_HTML_END);
  flush();
  server.sendContent("");   // end of the chunked reply
}

void ConfigManager::handleRefreshConsole()
{
  if (getState() == IOTWEBCONF_STATE_ONLINE)
  {
    // -- Authenticate
    if (!server.authenticate(IOTWEBCONF_ADMIN_USER_NAME, getApPasswordParameter()->valueBuffer))
    {
      IOTWEBCONF_DEBUG_LINE(F("Requesting authentication."));
      server.requestAuthentication();
      return;
    }
  }

  uint32_t counter = 0;

  String svalue = server.arg("c1");
  if (svalue.length())
  {
    Log::consoleAsync(PSTR("COMMAND: %s"), svalue.c_str());

    if (strcmp(svalue.c_str(), "!p") == 0)
    {
      if (!getAllowTx())
      {
        Log::consoleAsync(PSTR("Radio transmission is not allowed by config! Check your config on the web panel and make sure transmission is allowed by local regulations"));
      }
      else
      {
        static long lastTestPacketTime = 0;
        if (millis() - lastTestPacketTime < 20 * 1000)
        {
          Log::consoleAsync(PSTR("Please wait a few seconds to send another test packet."));
        }
        else
        {
          Radio &radio = Radio::getInstance();
          radio.sendTestPacket();
          lastTestPacketTime = millis();
          Log::consoleAsync(PSTR("Sending test packet to nearby stations!"));
        }
      }
    } else if (strcmp (svalue.c_str (), "!w") == 0) {
        Log::consoleAsync (PSTR ("Getting weblogin"));
        askForWeblogin = true;
    } else if (strcmp (svalue.c_str (), "!e") == 0) {
        resetAllConfig ();
        setRestartCause("!e on the web console (configuration erased)");
        ESP.restart ();
    } else if (strcmp (svalue.c_str (), "!o") == 0) {
        Log::consoleAsync ("OTP Code: %s", mqttCredentials.getOTPCode ());
    } else {
      Log::consoleAsync(PSTR("%s"), F("Command still not supported in web serial console!"));
    }
  }

  char stmp[8];
  String s = server.arg("c2");
  strlcpy(stmp, s.c_str(), sizeof(stmp));
  if (strlen(stmp))
  {
    counter = atoi(stmp);
  }

#if CONFIG_IDF_TARGET_ESP32S3  
  server.client().clear();
#else
  server.client().flush();
#endif

  server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server.sendHeader(F("Pragma"), F("no-cache"));
  server.sendHeader(F("Expires"), F("-1"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, F("text/plain"), "");
  // the index is read once: lines logged while this answer is sent (another task logs at the same time) come
  // with the next request; sending them now too showed them twice (the next request starts from this index)
  uint8_t endIdx = (uint8_t)Log::getLogIdx();
  server.sendContent(String(endIdx) + "\n");
  if (counter != endIdx)
  {
    if (!counter)
    {
      counter = endIdx;
    }
    // lines collected and sent in chunks of about 1.4 KB: one write per line (up to 256 after a page load) kept
    // the main loop busy long enough to lose the MQTT connection (15 s keep-alive)
    String out;
    out.reserve(1600);
    char line[400];   // longest line: time + 320
    do
    {
      size_t len = Log::copyLog(counter, line, sizeof(line));
      if (len)
      {
        out.concat(line, len);
        out += '\n';
        if (out.length() >= 1400)
        {
          server.sendContent(out);
          out = "";
        }
      }
      counter++;
      counter &= 0xFF;
      if (!counter)
      {
        counter++;
      } // Skip log index 0 as it is not allowed
    } while (counter != endIdx);
    if (out.length())
      server.sendContent(out);
  }

  server.sendContent("");
  server.client().stop();
}

void ConfigManager::handleRefreshWorldmap()
{
  if (getState() == IOTWEBCONF_STATE_ONLINE)
  {
    // -- Authenticate
    if (!server.authenticate(IOTWEBCONF_ADMIN_USER_NAME, getApPasswordParameter()->valueBuffer))
    {
      IOTWEBCONF_DEBUG_LINE(F("Requesting authentication."));
      server.requestAuthentication();
      return;
    }
  }

#if CONFIG_IDF_TARGET_ESP32S3  
  server.client().clear();
#else
  server.client().flush();
#endif
  server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server.sendHeader(F("Pragma"), F("no-cache"));
  server.sendHeader(F("Expires"), F("-1"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, F("text/plain"), "");

  // world map satellite position (for wmsatpos id attributes)
  String cx= String(status.satPos[0] * 2 + 3);
  String cy= String(status.satPos[1] * 2 + 3);
  String data_string = cx + "," + cy + ",";

  // modem configuration (for modemconfig id table data)
  data_string += String(status.modeminfo.modem_mode) + "," +
                 String(status.modeminfo.frequency) + "," + String(status.modeminfo.freqOffset) + ",";
  if (strcmp(status.modeminfo.modem_mode, "LoRa") == 0)
  {
    data_string += String(status.modeminfo.sf) + ",";
    data_string += String(status.modeminfo.cr) + ",";
  }
  else
  {
    data_string += String(status.modeminfo.bitrate) + ",";
    data_string += String(status.modeminfo.freqDev) + ",";
  }
  data_string += String(status.modeminfo.bw) + ",";



  // ground station status (for gsstatus id table data)
  data_string += String(getThingName()) + ",";
  data_string += String(status.version) + ",";
  data_string += String(status.mqtt_connected ? "<span class='G'>CONNECTED</span>" : "<span class='R'>NOT CONNECTED</span>") + ",";
  if (WiFi.isConnected())  
  {
    data_string += String(WiFi.RSSI()) + ",";
  }  
  else  
  {
    data_string += String("<span class='R'>NOT CONNECTED</span>") + ",";
  }
  data_string += String(Radio::getInstance().isReady() ? "<span class='G'>READY</span>" : "<span class='R'>NOT READY</span>") + ",";
  Radio& radio = Radio::getInstance ();
  if (status.radio_ready)
    radio.currentRssi ();
  data_string += String(status.modeminfo.currentRssi) + ",";

 
   // sat_info
   char timeStr[10];  // "13:45:21 "
   time_t currentTime = time (NULL);
   if (currentTime > 0) {
       struct tm *timeinfo = gmtime (&currentTime);
       snprintf_P (timeStr, sizeof (timeStr), "%02d:%02d:%02d ", timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
   }
   else {
       timeStr[0] = '\0';
   }

   data_string += String(status.modeminfo.satellite) + "," ;
   if (status.modeminfo.tle[0] != 0) {
   data_string += String(status.tle.dSatLAT)+"º / "+  String(status.tle.dSatLON)+ "º ," ;
   data_string += String(status.tle.dSatAZ)+"º / "+  String(status.tle.dSatEL)+ "º / " + String(status.tle.dSatRange, 0) + " km," ;


      if (status.tle.freqComp)  {
      	data_string += String( status.tle.new_freqDoppler) + " Hz," ; 
          } else {
    	  data_string += " - ," ;
      }  
   
  } else    {
   data_string += " - / - ," ;
   data_string += " - / - / - ," ;
   data_string += " - ," ;
   }
 
   if (currentTime > 0) {
    struct tm *timeinfo = gmtime (&currentTime);
    snprintf_P (timeStr, sizeof (timeStr), "%02d:%02d:%02d ", timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
}
else {
    timeStr[0] = '\0';
}
   data_string += String(timeStr) + "," ;
   
   if (currentTime > 0) {
    struct tm *timeinfo = localtime (&currentTime);
    snprintf_P (timeStr, sizeof (timeStr), "%02d:%02d:%02d ", timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
}
else {
    timeStr[0] = '\0';
}
   data_string += String(timeStr) + "," ;
 

  // last packet received data (for lastpacket id table data)
  data_string += String(status.lastPacketInfo.time) + ",";
  data_string += String(status.lastPacketInfo.rssi) + ",";
  data_string += String(status.lastPacketInfo.snr) + ",";
  data_string += String(status.lastPacketInfo.frequencyerror) + ",";
  data_string += String(status.lastPacketInfo.crc_error ? "CRC ERROR!" : "");

  // power data (for pwbat / pwtemp / pwboot cell ids)
  data_string += "," + batteryString() + ",";
  data_string += String(Battery::socTemp(), 1) + " &deg;C,";
  data_string += bootString();
  data_string += "," + heapString() + "," + mqttDropString();


  server.sendContent(data_string + "\n");

  server.sendContent("");
  server.client().stop();
}

// Battery history as JSON: {"now":epoch,"iv":seconds,"p":[[epoch,mV,percent],...]}, oldest first
void ConfigManager::handleBatteryHistory()
{
  if (getState() == IOTWEBCONF_STATE_ONLINE)
  {
    // -- Authenticate
    if (!server.authenticate(IOTWEBCONF_ADMIN_USER_NAME, getApPasswordParameter()->valueBuffer))
    {
      IOTWEBCONF_DEBUG_LINE(F("Requesting authentication."));
      server.requestAuthentication();
      return;
    }
  }

  server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, F("application/json"), "");

  String chunk = "{\"now\":" + String((uint32_t)time(NULL)) + ",\"iv\":" + String(Battery::historyInterval()) + ",\"p\":[";
  size_t n = Battery::historyCount();
  for (size_t i = 0; i < n; i++)
  {
    uint32_t t; uint16_t mv;
    if (!Battery::historyPoint(i, t, mv)) break;
    if (i) chunk += ",";
    chunk += "[" + String(t) + "," + String(mv) + "," + String(Battery::percentFor(mv)) + "]";
    if (chunk.length() > 1000) { server.sendContent(chunk); chunk = ""; }
  }
  chunk += "]}";
  server.sendContent(chunk);
  server.sendContent("");
}

bool ConfigManager::checkAuth()
{
  if (getState() == IOTWEBCONF_STATE_ONLINE &&
      !server.authenticate(IOTWEBCONF_ADMIN_USER_NAME, getApPasswordParameter()->valueBuffer))
  {
    IOTWEBCONF_DEBUG_LINE(F("Requesting authentication."));
    server.requestAuthentication();
    return false;
  }
  return true;
}

static WebServer* perfServer = nullptr;
static void sendPerfChunk(const String& c)
{
  perfServer->sendContent(c);
}

// The packet log (up to 1 MB) and the console log take minutes over a slow WiFi link, and the web server holds
// the main loop meanwhile. Between chunks the radio keeps receiving and, only while it is connected, the MQTT
// connection is kept alive: no new connection is made here (a TLS connect waits up to 15 s and would break the
// download), and the console log is not written to flash while it is being read.
static void sendDownloadChunk(const String& c)
{
  perfServer->sendContent(c);
  static uint32_t lastService = 0;
  if (millis() - lastService < 200)
    return;
  lastService = millis();
  Radio& radio = Radio::getInstance();
  if (radio.isReady())
    radio.listen();
  MQTT_Client& mqtt = MQTT_Client::getInstance();
  if (mqtt.connected()) {
    mqtt.PubSubClient::loop();
    mqtt.processRxQueue();
  }
}

// The dashboard scripts as one file. The dashboard asks for it with ?v=<firmware version>, so the browser keeps it
// until the firmware changes (about 21 KB not sent again at every page load).
void ConfigManager::handleAppJs()
{
  if (!checkAuth())
    return;
  server.sendHeader(F("Cache-Control"), F("private, max-age=31536000, immutable"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, F("application/javascript"), "");
  server.sendContent_P(IOTWEBCONF_CONSOLE_SCRIPT);
  server.sendContent("\n");
  server.sendContent_P(IOTWEBCONF_WORLDMAP_SCRIPT);
  server.sendContent("\n");
  server.sendContent_P(WORLDMAP_DRAW_SCRIPT);
  server.sendContent("\n");
  if (Battery::available()) {
    server.sendContent_P(BATTERY_HISTORY_SCRIPT);
    server.sendContent("\n");
  }
  server.sendContent_P(PERF_SCRIPT);
  server.sendContent("\n");
  server.sendContent_P(SEL_SCRIPT);
  server.sendContent("\n");
  server.sendContent("");
}

// Station performance as JSON, see Stats::writeJson()
void ConfigManager::handlePerf()
{
  if (!checkAuth())
    return;
  server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, F("application/json"), "");
  perfServer = &server;
  // ?r=hours: the dashboard asks for 24 (5 min points) or 168 (30 min points)
  long hours = server.hasArg("r") ? server.arg("r").toInt() : 24;
  Stats::writeJson(sendPerfChunk, hours < 1 ? 24 : (hours > 168 ? 168 : hours));
  server.sendContent("");
}

// Satellite selection card: the satellite listened to and the turned-down assignments in memory, see
// MQTT_Client::selectionJson()
void ConfigManager::handleSelection()
{
  if (!checkAuth())
    return;
  // "Listen" / "Auto" buttons on the card (carried out by the MQTT loop within a moment)
  if (server.hasArg(F("take")))
    MQTT_Client::getInstance().requestTake(server.arg(F("take")).toInt(), server.arg(F("sat")).c_str());
  if (server.hasArg(F("auto")))
    MQTT_Client::getInstance().requestAuto();
  String json;
  MQTT_Client::getInstance().selectionJson(json);
  server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server.send(200, F("application/json"), json);
}

// "Station options" page: checkboxes kept by Options (NVS), applied right away
void ConfigManager::handleOptions()
{
  if (!checkAuth())
    return;

  // export: the options as a JSON file; import: the same file sent back (fields missing from it keep their value)
  if (server.hasArg("export"))
  {
    const Options::Values& o = Options::get();
    String j = "{\"tinygs_station_options\":1,\"bp\":" + String(o.batteryProtect) + ",\"cpu\":" + String(o.cpuMhz) +
               ",\"wifi\":" + String(o.wifiMaxSave) + ",\"wlowtx\":" + String(o.wifiLowTx) + ",\"fskcrc\":" + String(o.longFskNoCrc) +
               ",\"finedop\":" + String(o.fineFskDoppler) + ",\"crcfix1\":" + String(o.crcFix1Bit) + ",\"ledb\":" + String(o.ledBlink) +
               ",\"mask\":" + String(o.horizonMask) + ",\"noreset\":" + String(o.ignoreServerReset) + ",\"dw\":[";
    for (int i = 0; i < 8; i++)
      j += String(i ? "," : "") + o.dirWeight[i];
    j += "],\"fullel\":" + String(o.fullEl) + ",\"minel\":" + String(o.minEl) + ",\"fskminel\":" + String(o.fskMinEl) + ",\"tqw\":" + String(o.tianqiWeight) +
         ",\"foffon\":" + String(o.localFoff) + ",\"foffhz\":" + String(o.foffHz) + ",\"batscale\":" + String(o.batScale, 4) +
         ",\"udplog\":\"" + Options::udpText() + "\",\"skip\":\"" + String(o.skipSats) + "\",\"fskbw\":" + String(o.fskBw10) + ",\"wide\":\"" + String(o.wideSats) + "\",\"fskshift\":" + String(o.fskShiftHz) + "}\n";
    char name[80];
    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    snprintf(name, sizeof(name), "attachment; filename=\"tinygs-options-%04d%02d%02d.json\"", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
    server.sendHeader(F("Content-Disposition"), name);
    server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
    server.send(200, F("application/json"), j);
    return;
  }

  bool saved = false;
  String importMsg;
  if (server.method() == HTTP_POST && server.hasArg("import"))
  {
    const String& body = server.arg("import");
    StaticJsonDocument<768> doc;
    if (body.length() > 1024)
      importMsg = F("<div class='R'>Not imported: the file is too large for station options.</div>");
    else if (deserializeJson(doc, body) != DeserializationError::Ok || !doc.containsKey("tinygs_station_options"))
      importMsg = F("<div class='R'>Not imported: this is not a station options file.</div>");
    else
    {
      Options::Values v = Options::get();
      auto b = [&](const char* k, bool& f) { if (doc.containsKey(k)) f = doc[k].as<int>() != 0; };
      b("bp", v.batteryProtect); if (doc.containsKey("cpu")) v.cpuMhz = Options::validCpuMhz(doc["cpu"].as<int>()); b("wifi", v.wifiMaxSave); b("wlowtx", v.wifiLowTx);
      b("fskcrc", v.longFskNoCrc); b("finedop", v.fineFskDoppler); b("crcfix1", v.crcFix1Bit); b("ledb", v.ledBlink);
      b("mask", v.horizonMask); b("noreset", v.ignoreServerReset); b("foffon", v.localFoff);
      JsonArray dw = doc["dw"];
      if (!dw.isNull() && dw.size() == 8)
        for (int i = 0; i < 8; i++) v.dirWeight[i] = constrain(dw[i].as<int>(), 0, 100);
      if (doc.containsKey("fullel")) v.fullEl = constrain(doc["fullel"].as<int>(), 15, 90);
      if (doc.containsKey("minel")) v.minEl = constrain(doc["minel"].as<int>(), 0, 30);
      if (doc.containsKey("fskminel")) v.fskMinEl = constrain(doc["fskminel"].as<int>(), 0, 45);
      if (doc.containsKey("tqw")) v.tianqiWeight = constrain(doc["tqw"].as<int>(), 0, 200);
      if (doc.containsKey("foffhz")) v.foffHz = constrain(doc["foffhz"].as<int>(), -20000, 20000);
      if (doc.containsKey("skip")) Options::cleanSkip(String((const char*)(doc["skip"] | "")), v.skipSats, sizeof(v.skipSats));
      if (doc.containsKey("fskbw")) v.fskBw10 = Options::validFskBw(doc["fskbw"].as<int>());
      if (doc.containsKey("fskshift")) v.fskShiftHz = constrain(doc["fskshift"].as<int>(), -5000, 5000);
      if (doc.containsKey("wide")) Options::cleanSkip(String((const char*)(doc["wide"] | "")), v.wideSats, sizeof(v.wideSats));
      if (doc.containsKey("udplog")) Options::parseUdp(String((const char*)(doc["udplog"] | "")), v.udpIp, v.udpPort);
      if (doc.containsKey("batscale"))
      {
        float f = doc["batscale"].as<float>();
        v.batScale = (f >= 1.0f && f <= 20.0f) ? f : 0;   // 0: the board's default factor
      }
      Log::console(PSTR("Station options imported from a file"));
      Options::save(v);
      Battery::remeasure();
      Radio::applyFreqOffset();
      if (WiFi.isConnected())
        Options::apply();
      importMsg = F("<div style='color:green;'>Imported, saved and applied.</div>");
    }
  }
  if (server.method() == HTTP_POST && server.hasArg("save"))
  {
    Options::Values v = Options::get();
    v.batteryProtect = server.hasArg("bp");
    v.cpuMhz = Options::validCpuMhz(server.arg("cpu").toInt());
    v.wifiMaxSave = server.hasArg("wifi");
    v.wifiLowTx = server.hasArg("wlowtx");
    v.longFskNoCrc = server.hasArg("fskcrc");
    v.fineFskDoppler = server.hasArg("finedop");
    v.crcFix1Bit = server.hasArg("crcfix1");
    v.ledBlink = server.hasArg("ledb");
    v.horizonMask = server.hasArg("mask");
    v.ignoreServerReset = server.hasArg("noreset");
    for (int i = 0; i < 8; i++)
    {
      String k = String("dw") + i;
      if (server.hasArg(k)) v.dirWeight[i] = constrain(server.arg(k).toInt(), 0, 100);
    }
    if (server.hasArg("fullel")) v.fullEl = constrain(server.arg("fullel").toInt(), 15, 90);
    if (server.hasArg("minel")) v.minEl = constrain(server.arg("minel").toInt(), 0, 30);
    if (server.hasArg("fskminel")) v.fskMinEl = constrain(server.arg("fskminel").toInt(), 0, 45);
    if (server.hasArg("tqw")) { String w = server.arg("tqw"); w.replace(',', '.'); v.tianqiWeight = constrain(lroundf(w.toFloat() * 100), 0, 200); }
    if (server.hasArg("skip")) Options::cleanSkip(server.arg("skip"), v.skipSats, sizeof(v.skipSats));
    if (server.hasArg("fskbw")) v.fskBw10 = Options::validFskBw(server.arg("fskbw").toInt());
    if (server.hasArg("fskshift")) v.fskShiftHz = constrain(server.arg("fskshift").toInt(), -5000, 5000);
    if (server.hasArg("wide")) Options::cleanSkip(server.arg("wide"), v.wideSats, sizeof(v.wideSats));
    v.localFoff = server.hasArg("foffon");
    if (server.hasArg("foffhz")) v.foffHz = constrain(server.arg("foffhz").toInt(), -20000, 20000);
    if (server.hasArg("udplog") && !Options::parseUdp(server.arg("udplog"), v.udpIp, v.udpPort))
      Log::console(PSTR("Logger (UDP): \"%s\" is not an IP address or IP:port, kept as it was"), server.arg("udplog").c_str());
    if (Battery::available()) {
      String mv = server.arg("batv"), fs = server.arg("batf");
      mv.replace(',', '.');
      fs.replace(',', '.');
      bool calib = mv.length() && mv.toFloat() > 2.5f && mv.toFloat() < 5.0f;
      float pin = calib ? Battery::pinMilliVoltsAvg() : Battery::pinMilliVolts();
      if (calib && pin > 100) {
        v.batScale = mv.toFloat() / (pin / 1000.0f);   // multimeter reading / ADC pin voltage
        Log::console(PSTR("Battery calibration: %.3f V measured, %.0f mV at the ADC pin -> factor %.3f (default %.3f)"),
                     mv.toFloat(), pin, v.batScale, Battery::defaultScale());
      } else if (fs.length() && fs.toFloat() >= 1.0f && fs.toFloat() <= 20.0f) {
        if (fabsf(fs.toFloat() - Battery::scale()) > 0.0005f) {
          v.batScale = fs.toFloat();
          Log::console(PSTR("Battery calibration: factor %.3f (default %.3f)"), v.batScale, Battery::defaultScale());
        }
      } else if (v.batScale != 0) {
        v.batScale = 0;
        Log::console(PSTR("Battery calibration: default factor %.3f"), Battery::defaultScale());
      }
    }
    Options::save(v);
    Battery::remeasure();
    Radio::applyFreqOffset();   // used from the next radio configuration (next assignment, or FSK Doppler retune)
    if (WiFi.isConnected())
      Options::apply();
    saved = true;
  }

  String s = String(FPSTR(IOTWEBCONF_HTML_HEAD));
  s += "<style>" + String(FPSTR(IOTWEBCONF_HTML_STYLE_INNER)) + "</style>";
  s += F("<style>.opt{max-width:520px;margin:0 auto;text-align:left;font-family:Arial;} .opt label{display:block;margin:14px 0 2px;font-weight:bold;} .opt .h{font-size:0.85em;color:#555;margin:0 0 6px 34px;}</style>");
  s += FPSTR(IOTWEBCONF_HTML_HEAD_END);
  s += FPSTR(IOTWEBCONF_HTML_BODY_INNER);
  s += F("<h3>Station options</h3>");
  if (saved)
    s += F("<div style='color:green;'>Saved and applied.</div>");
  s += importMsg;
  s += "<form method='post' action='" + String(OPTIONS_URL) + "'><div class='opt'>";
  if (Battery::available())
  {
    s += String(F("<label><input type='checkbox' name='bp' value='1'")) + (Options::batteryProtect() ? " checked" : "") + F("> Low battery protection</label>");
    s += F("<div class='h'>Below 3.30 V the station turns off the radio, display and WiFi and sleeps, waking every 30 min. It resumes from 3.60 V (when charging). Recommended.</div>");
  }
  else
  {
    s += String(F("<input type='hidden' name='bp' value='1'>"));
  }
  if (Battery::available())
  {
    char now[160];
    snprintf(now, sizeof(now), "Now %.2f V (%.0f mV at the ADC pin &times; %.3f; default factor %.3f).",
             Battery::voltage(), Battery::pinMilliVolts(), Battery::scale(), Battery::defaultScale());
    s += F("<label>Battery calibration</label><div class='h'>");
    s += now;
    s += F(" Measure the battery with a multimeter and enter the reading here: <input class='mi' style='width:5em !important' type='text' inputmode='decimal' name='batv' placeholder='4.05'> V. The factor is computed from it. Or set the factor directly: <input class='mi' style='width:5em !important' type='text' inputmode='decimal' name='batf' value='");
    s += String(Battery::scale(), 3);
    s += F("'> (clear it for the default). Measure while the voltage is steady (not right after plugging USB in or out).</div>");
  }
  s += F("<label>CPU speed <select name='cpu'>");
  for (uint16_t m : {80, 160, 240})
    if (Options::validCpuMhz(m) == m)
      s += String(F("<option value='")) + String(m) + "'" + (Options::cpuMhz() == m ? " selected" : "") + ">" + String(m) + F(" MHz</option>");
  s += F("</select></label>");
  s += F("<div class='h'>Receiving and satellite tracking work the same at every speed. Lower speeds use less power and run cooler; the web pages and the MQTT connection setup are slower (80 MHz most). 160 MHz is a good middle. Downloads and updates run at 160 MHz at least.");
  if (getLowPower())
    s += F(" <b>Also enabled by \"lowPower\" in the advanced parameters.</b>");
  s += F("</div>");
  s += String(F("<label><input type='checkbox' name='wifi' value='1'")) + (Options::wifiMaxSave() ? " checked" : "") + F("> Maximum WiFi power saving</label>");
  s += F("<div class='h'>WiFi stays connected but wakes up less often between router beacons. Commands and the web pages respond more slowly; with some routers the connection can become less stable. Default WiFi power saving is always on.</div>");
  s += String(F("<label><input type='checkbox' name='wlowtx' value='1'")) + (Options::wifiLowTx() ? " checked" : "") + F("> Low WiFi transmit power (11 dBm)</label>");
  s += String(F("<div class='h'>Sends at 11 dBm instead of 19.5 dBm. The board then draws smaller current peaks, which helps against restarts (brownout) on a weak USB supply or a low battery. With the router far away the connection can drop: the console log shows the router signal when this changes (now ")) + String(WiFi.RSSI()) + F(" dBm; about -70 dBm or better is fine). Updates from GitHub and file uploads always use 19.5 dBm.</div>");
  s += String(F("<label><input type='checkbox' name='fskcrc' value='1'")) + (Options::longFskNoCrc() ? " checked" : "") + F("> Long FSK packets without CRC error mark</label>");
  s += F("<div class='h'>For FSK packets of 65 bytes or more (for example GeoScan image packets), a failed software CRC check is not reported: the packet is sent to TinyGS with its bytes, as SX127x boards do (they do not check these packets). The station still checks it: the packet log and statistics show the real result. Off: such packets are sent as \"Error_CRC\", the TinyGS default for SX126x boards.</div>");
  s += String(F("<label><input type='checkbox' name='finedop' value='1'")) + (Options::fineFskDoppler() ? " checked" : "") + F("> Fine Doppler tracking for FSK satellites</label>");
  s += F("<div class='h'>Retunes the radio when the Doppler shift has moved 300 Hz instead of 1200 Hz, and recomputes it every second instead of every 4 s. FSK at 9.6 kbps is sensitive to a few hundred Hz of offset; LoRa satellites are not affected. The radio is retuned more often during a pass (a few ms each).</div>");
  s += String(F("<label><input type='checkbox' name='crcfix1' value='1'")) + (Options::crcFix1Bit() ? " checked" : "") + F("> Correct a single wrong bit (software CRC)</label>");
  s += F("<div class='h'>When the software CRC check fails on a packet of up to 128 bytes, every bit is flipped in turn; if exactly one flip makes the CRC match, the packet is corrected and sent as good. A 16 bit CRC finds a single wrong bit reliably; a packet with more wrong bits is wrongly \"corrected\" about 1 time in 100. Corrected packets are logged and marked in the packet log (crc_fixed_1bit).</div>");
  s += String(F("<label><input type='checkbox' name='ledb' value='1'")) + (Options::ledBlink() ? " checked" : "") + F("> Flash the board LED when a packet is received</label>");
  s += F("<div class='h'>The LED (if the board has one) lights for 0.15 s for each packet sent to TinyGS. Packets with a CRC error and filtered packets do not flash it.</div>");
  s += String(F("<label><input type='checkbox' name='noreset' value='1'")) + (Options::ignoreServerReset() ? " checked" : "") + F("> Ignore reset commands from the TinyGS server</label>");
  s += F("<div class='h'>The TinyGS server can restart the station with an MQTT reset command, for example when the station stays on a satellite other than the one it assigned. Off (default): a reset command is followed, except within 3 min after the smart satellite selection kept the current pass instead of switching (that reset would only throw away the pass). On: no reset command is followed. Each one is written to the console log either way. The station still restarts itself after a crash or a freeze (watchdog) and after a long loss of the MQTT connection, but a station that is stuck while its connection works is no longer restarted from the server: use Restart on the main page.</div>");
  {
    const Options::Values& o = Options::get();
    s += String(F("<label><input type='checkbox' name='mask' value='1'")) + (o.horizonMask ? " checked" : "") + F("> Smart satellite selection</label>");
    s += F("<div class='h'>Every minute of a pass scores by elevation (a satellite overhead is 3-4 times closer than one on the horizon: 1.3 at 10&deg;, 2 at 30&deg;, 3 at 60&deg; and above) times how open your sky is in that direction (below). While the satellite being listened to still has a good part of its pass ahead, assignments to other satellites are ignored unless the part of their pass that would be lost by waiting until the current pass ends scores 1.5 times as much (1.2 times when the current one has 2 minutes or less left). A satellite that is just rising is still up when the current pass ends, so it does not take the place of one high in the sky. Turned-down assignments are taken up again when the current pass is over. Off: every assignment from the server is taken at once.</div>");
    s += F("<div class='h'><style>.mi{width:3.6em !important;padding:3px;} .dw{display:inline-block;margin:2px 8px 2px 0;}</style>How open the sky is toward (0 = blocked, 100 = open; in between is interpolated):<br>");
    for (int i = 0; i < 8; i++)
      s += String(F("<span class='dw'>")) + Options::DIR_NAMES[i] + F(" <input class='mi' type='number' name='dw") + i +
           F("' min='0' max='100' value='") + o.dirWeight[i] + F("'>%</span>");
    s += F("<br>All directions count as open from <input class='mi' type='number' name='fullel' min='15' max='90' value='");
    s += String(o.fullEl) + F("'>&deg; elevation (rising over the 15&deg; below it), nothing counts below <input class='mi' type='number' name='minel' min='0' max='30' value='");
    s += String(o.minEl) + F("'>&deg;; for FSK satellites nothing below <input class='mi' type='number' name='fskminel' min='0' max='45' value='");
    s += String(o.fskMinEl) + F("'>&deg; (FSK packets low in the sky seldom come in whole; LoRa decodes below the noise).</div>");
    s += F("<div class='h'>Tianqi satellites: score &times; <input class='mi' type='text' inputmode='decimal' name='tqw' value='");
    s += String(o.tianqiWeight / 100.0f, 2) + F("'> (0 to 2; 1 = as any satellite). The Tianqi constellation is nearly always in view and scores high, so other satellites (FSK ones too) are seldom listened to. Below 1 other passes win more often; Tianqi is still taken when nothing else is in view. Fewer packets may come in, as Tianqi sends often.</div>");
    s += F("<div class='h'>Never switch to: <input class='mi' style='width:14em !important' type='text' name='skip' maxlength='63' placeholder='names, comma separated' value='");
    s += String(o.skipSats) + F("'> (e.g. a transmitter that has gone silent). Part of the smart selection; Listen on the selection card still works.</div>");
    s += F("<div class='h'>FSK satellites <input class='mi' style='width:14em !important' type='text' name='wide' maxlength='63' placeholder='names, comma separated' value='");
    s += String(o.wideSats) + F("'>: receiver bandwidth at least <select name='fskbw' style='width:auto'>");
    {
      static const uint16_t bws[] = {0, 293, 390, 469};
      for (uint16_t b : bws)
        s += String(F("<option value='")) + b + "'" + (o.fskBw10 == b ? " selected" : "") + ">" +
             (b ? String(b / 10.0f, 1) + " kHz" : String(F("off"))) + F("</option>");
    }
    s += F("</select>, frequency moved by <input class='mi' type='number' name='fskshift' min='-5000' max='5000' step='100' value='");
    s += String(o.fskShiftHz) + F("'> Hz (wrong bits at good SNR, mostly 0 read as 1: the transmitter is off frequency; a wider filter lets in a little more noise).</div>");
    s += String(F("<label><input type='checkbox' name='foffon' value='1'")) + (o.localFoff ? " checked" : "") + F("> Local frequency offset</label>");
    s += F("<div class='h'>Corrects this board's crystal error: the radio listens at the satellite frequency plus this offset (plus Doppler). The TinyGS server sends a value for the station when it connects (now in use: ");
    {
      float srv = 0;
      bool known = Radio::serverFreqOffsetKnown(&srv);
      s += String(status.modeminfo.freqOffset, 0) + F(" Hz; sent by the server since the start: ") + (known ? String(srv, 0) + " Hz" : String("none"));
    }
    s += F("); when this is on, <input class='mi' style='width:5em !important' type='number' name='foffhz' min='-20000' max='20000' value='");
    s += String(o.foffHz) + F("'> Hz is used instead. Find it by comparing LoRa packets with other stations: (frequency error + Doppler) should match theirs. Applied from the next satellite assignment.");
    {
      int estHz = 0, estSats = 0;
      if (Stats::freqOffsetHint(estHz, estSats)) {
        s += String(F("<br>Estimated from non-Tianqi LoRa packets since boot (one vote per satellite): ~<b>")) +
             (estHz > 0 ? "+" : "") + String(estHz) + F(" Hz</b> (") + String(estSats) +
             (estSats == 1 ? F(" satellite") : F(" satellites")) + (estSats < 3 ? F("; wait for 3+") : F("")) + F(").");
      } else {
        s += F("<br>Estimated from non-Tianqi LoRa packets since boot: waiting for data.");
      }
    }
    s += F("</div>");
  }
  s += F("<b>Logger (UDP)</b>: <input class='mi' style='width:11em !important' type='text' name='udplog' placeholder='IP:port' value='");
  s += Options::udpText() + F("'><div class='h'>Sends every packet and console line, as it comes, to a logger on the local network (tools/pve-logger in the repository); empty = off. The logger fills in anything lost from the station's own logs.</div>");
  s += F("<input type='hidden' name='save' value='1'><br><button type='submit'>Save</button></div></form>");
  s += "<div class='opt' style='margin-top:14px;'><b>Back up the options</b><div class='h' style='margin-left:0'>Save them to a file, and load that file after a reset of the board or on another station. Only the options on this page; the WiFi and TinyGS settings are not included.</div>"
       "<a href='" + String(OPTIONS_URL) + "?export=1'><button type='button' style='width:auto;line-height:1.8rem;font-size:0.9rem;padding:0 12px;margin:4px;'>Export to file</button></a>"
       "<form method='post' action='" + String(OPTIONS_URL) + "' id='impf' style='display:inline'><input type='hidden' name='import' id='impv'>"
       "<label style='display:inline;font-weight:normal;margin:4px;'><input type='file' accept='.json,application/json' style='width:auto;' onchange=\"var f=this.files[0];if(!f)return;if(f.size>1024){alert('Not a station options file (too large).');return;}var r=new FileReader();r.onload=function(){if(confirm('Replace the station options with the ones in '+f.name+'?')){document.getElementById('impv').value=r.result;document.getElementById('impf').submit();}};r.readAsText(f);\"> Import from file</label></form></div>";
  s += F("<div class='opt' style='font-size:0.85em;color:#555;margin-top:10px;'>Compare the battery history chart on the dashboard before and after a change to see how long the battery lasts.</div>");
  s += "<br /><button style='max-width: 1080px;' onclick=\"window.location.href='" + String(DASHBOARD_URL) + "';\">Station dashboard</button><br /><br />";
  s += "<button style='max-width: 1080px;' onclick=\"window.location.href='" + String(ROOT_URL) + "';\">Go Back</button><br /><br />";
  s += FPSTR(IOTWEBCONF_HTML_END);
  s.replace("{v}", FPSTR(TITLE_TEXT));
  server.send(200, "text/html; charset=UTF-8", s);
}

static String htmlEscape(const String& in)
{
  String o;
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;"; else if (c == '\'') o += "&#39;"; else o += c;
  }
  return o;
}

// "Update from GitHub" page: lists the builds in manifest.json on the builds branch and installs the chosen one
// One-time code in the Install forms: a browser that sends a form again (restoring a tab, reloading the page
// after an install) must not start another install. Only the forms of the last page shown carry the valid code.
static uint32_t githubInstallToken = 0;

void ConfigManager::handleGithubUpdate()
{
  if (!checkAuth())
    return;

  if (server.hasArg("log"))
  {
    // progress for the page: first line the state (0 none, 1 downloading, 2 installed, 3 failed) and the
    // running version, then the update's lines
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/plain; charset=UTF-8",
                String(GithubUpdate::state()) + " " + status.git_version + "\n" + GithubUpdate::log());
    return;
  }

  String msg;
  bool installing = false;
  if (server.method() == HTTP_POST && server.hasArg("install"))
  {
    size_t i = server.arg("install").toInt();
    bool tokenOk = githubInstallToken != 0 && server.arg("t") == String(githubInstallToken);
    githubInstallToken = 0;
    if (!tokenOk)
    {
      Log::console(PSTR("Update from GitHub: an install form was sent again (old page or reload), nothing installed"));
      msg = F("<div class='R'>This install request came from an old page (or the page was reloaded); nothing was installed. Press Install again if you want it.</div>");
    }
    else if (GithubUpdate::schedule(i, server.arg("commit")))
    {
      installing = true;
      Log::console(PSTR("Update from GitHub: install of %s requested on the web page by %s"), server.arg("commit").c_str(),
                   server.client().remoteIP().toString().c_str());
    }
    else
      msg = F("<div class='R'>The list changed, check for updates again.</div>");
  }
  else if (server.hasArg("check"))
  {
    String err;
    if (!GithubUpdate::check(err))
      msg = "<div class='R'>Could not read the list of builds: " + htmlEscape(err) + "</div>";
  }

  String s = String(FPSTR(IOTWEBCONF_HTML_HEAD));
  s += "<style>" + String(FPSTR(IOTWEBCONF_HTML_STYLE_INNER)) + "</style>";
  s += F("<style>.R{color:#c00;} .bl{max-width:560px;margin:0 auto;text-align:left;font-family:Arial;} .b{border:2px groove;border-radius:0.3rem;padding:8px 10px;margin:10px 0;} .b .n{font-size:0.85em;color:#555;margin:4px 0;} .cur{color:green;font-weight:bold;}</style>");
  s += F("<style>#ul{white-space:pre-wrap;word-break:break-word;font-family:monospace;font-size:12px;background:#f4f4f4;border:1px solid #ccc;padding:6px;text-align:left;max-height:50vh;overflow:auto;} #ust{font-weight:bold;margin:6px 0;} .G{color:green;}</style>");
  s += FPSTR(IOTWEBCONF_HTML_HEAD_END);
  s += FPSTR(IOTWEBCONF_HTML_BODY_INNER);
  s += F("<h3>Update from GitHub</h3><div class='bl'>");
  s += "<div>Running: <b>" + String(status.version) + " - " + htmlEscape(status.git_version) + "</b></div>";

  if (installing)
  {
    const GithubUpdate::Build& b = GithubUpdate::build(server.arg("install").toInt());
    s += "<div class='b'>Installing <b>" + htmlEscape(b.title) + "</b> (" + htmlEscape(b.commit) + ").<br>The station downloads it, restarts and keeps its settings.</div>";
  }
  bool showLog = installing || GithubUpdate::state() != 0;
  if (showLog)
  {
    s += F("<div id='ust'></div><div id='ul'></div>");
    // polls ?log=1 every second; while the station restarts the requests fail, then it answers with the new
    // version (state 0)
    s += F("<script>(function(){var U='");
    s += GITHUB_UPDATE_URL;
    s += F("?log=1',st=document.getElementById('ust'),ul=document.getElementById('ul'),last='',lastT=Date.now(),seen=-1,down=0,from='");
    s += htmlEscape(status.git_version);
    s += F("';"
           "function show(t,c){st.textContent=t;st.className=c||'';}"
           "function poll(){var x=new XMLHttpRequest();x.timeout=4000;x.open('GET',U+'&_='+Date.now());"
           "x.onload=function(){if(x.status!=200){fail();return;}var t=x.responseText,i=t.indexOf('\\n'),h=t.substring(0,i).split(' '),s=+h[0],v=h[1],b=t.substring(i+1);"
           "if(seen>0&&s==0){show('Restarted, now running '+v+(v==from?' (same version: the update was not installed)':''),v==from?'R':'G');return;}"
           "seen=s;down=0;if(b!=last){last=b;lastT=Date.now();ul.textContent=b;ul.scrollTop=ul.scrollHeight;}"
           "var q=Math.round((Date.now()-lastT)/1000);"
           "if(s==1)show('Downloading'+(q>=5?' - no new line for '+q+' s':''),q>=20?'R':'');"
           "else if(s==2)show('Installed, the station is restarting...','G');"
           "else if(s==3){show('The update failed (see the lines below). Nothing was changed.','R');return;}"
           "setTimeout(poll,1000);};"
           "x.onerror=x.ontimeout=fail;x.send();}"
           "function fail(){down++;if(seen==2)show('The station is restarting...','G');"
           "else if(seen==1&&down>1)show('The station does not answer ('+down+' tries): the download is probably waiting for data from GitHub','R');"
           "setTimeout(poll,1000);}"
           "poll();})();</script>");
  }
  else
  {
    s += msg;
    if (GithubUpdate::lastError().length())
      s += "<div class='R'>Last update failed: " + htmlEscape(GithubUpdate::lastError()) + "</div>";
    if (GithubUpdate::checked())
    {
      githubInstallToken = esp_random() | 1;
      if (GithubUpdate::count() == 0)
        s += F("<div>No builds found.</div>");
      for (size_t i = 0; i < GithubUpdate::count(); i++)
      {
        const GithubUpdate::Build& b = GithubUpdate::build(i);
        s += "<div class='b'><div><b>" + htmlEscape(b.title) + "</b> (" + htmlEscape(b.name) + ")</div>";
        s += "<div class='n'>" + htmlEscape(b.commit) + ", " + htmlEscape(b.date) + ", " + String(b.size / 1024) + " KB</div>";
        if (b.notes.length())
          s += "<div class='n'>" + htmlEscape(b.notes) + "</div>";
        if (GithubUpdate::isInstalled(b))
          s += F("<div class='cur'>Installed</div>");
        String q = b.title + " (" + b.commit + ")";   // for the confirm() text: no quotes or backslashes
        q.replace("'", ""); q.replace("\"", ""); q.replace("\\", "");
        s += "<form method='post' action='" + String(GITHUB_UPDATE_URL) + "' onsubmit=\"return confirm('Install " + htmlEscape(q) + " and restart the station?');\">";
        s += "<input type='hidden' name='install' value='" + String(i) + "'><input type='hidden' name='commit' value='" + htmlEscape(b.commit) + "'><input type='hidden' name='t' value='" + String(githubInstallToken) + "'>";
        s += String(F("<button type='submit' style='line-height:2rem;font-size:1rem;'>")) + (GithubUpdate::isInstalled(b) ? F("Install again") : F("Install")) + F("</button></form></div>");
      }
    }
    s += "<br><button onclick=\"window.location.href='" + String(GITHUB_UPDATE_URL) + "?check=1';\">Check for updates</button>";
    s += F("<div class='n' style='font-size:0.85em;color:#555;margin-top:8px;'>Builds come from the <i>builds</i> branch of github.com/elmasevmem/tinyGS over HTTPS. Nothing is downloaded until you press Install. To install a .bin file from your computer instead, use <b>Upload new version</b>.</div>");
  }
  s += "</div><br /><button style='max-width: 1080px;' onclick=\"window.location.href='" + String(UPDATE_URL) + "';\">Upload new version (file)</button><br /><br />";
  s += "<button style='max-width: 1080px;' onclick=\"window.location.href='" + String(ROOT_URL) + "';\">Go Back</button><br /><br />";
  s += FPSTR(IOTWEBCONF_HTML_END);
  s.replace("{v}", FPSTR(TITLE_TEXT));
  server.send(200, "text/html; charset=UTF-8", s);
}

// All archived packets as CSV (PacketLog), oldest first
void ConfigManager::handlePacketsCsv()
{
  if (!checkAuth())
    return;
  char name[80];   // 'attachment; filename="tinygs-packets-YYYYMMDD-HHMM.csv"' is 55 characters
  time_t now = time(NULL);
  struct tm lt;
  localtime_r(&now, &lt);
  // ?h=24: only the last 24 h (any number of hours up to 30 days)
  uint32_t hours = server.hasArg("h") ? constrain(server.arg("h").toInt(), 0, 720) : 0;
  uint32_t since = hours && now > 1600000000 ? (uint32_t)now - hours * 3600 : 0;
  snprintf(name, sizeof(name), "attachment; filename=\"tinygs-packets-%04d%02d%02d-%02d%02d%s.csv\"",
           lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, since ? "-last" : "");
  server.sendHeader(F("Content-Disposition"), name);
  server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, F("text/csv"), "");
  perfServer = &server;
  Options::boost();   // CPU, WiFi power saving off, full transmit power: the download is faster
  PacketLog::writeCsv(sendDownloadChunk, since);
  server.sendContent("");
  Options::apply();
}

// Console log kept in flash (ConsoleLog), oldest first
void ConfigManager::handleConsoleTxt()
{
  if (!checkAuth())
    return;
  char name[80];
  time_t now = time(NULL);
  struct tm lt;
  localtime_r(&now, &lt);
  uint32_t hours = server.hasArg("h") ? constrain(server.arg("h").toInt(), 0, 720) : 0;
  char since[24] = "";
  if (hours && now > 1600000000)
  {
    time_t from = now - (time_t)hours * 3600;
    struct tm fl;
    localtime_r(&from, &fl);
    strftime(since, sizeof(since), "%Y-%m-%d %H:%M:%S", &fl);   // the lines are stamped in local time
  }
  snprintf(name, sizeof(name), "attachment; filename=\"tinygs-console-%04d%02d%02d-%02d%02d%s.txt\"",
           lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, since[0] ? "-last" : "");
  server.sendHeader(F("Content-Disposition"), name);
  server.sendHeader(F("Cache-Control"), F("no-cache, no-store, must-revalidate"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, F("text/plain; charset=UTF-8"), "");
  perfServer = &server;
  Options::boost();
  ConsoleLog::writeText(sendDownloadChunk, since[0] ? since : nullptr);
  server.sendContent("");
  Options::apply();
}

void ConfigManager::handleConsoleClear()
{
  if (!checkAuth())
    return;
  ConsoleLog::clear();
  server.sendHeader(F("Location"), DASHBOARD_URL);
  server.send(303, F("text/plain"), "");
}

void ConfigManager::handlePacketsClear()
{
  if (!checkAuth())
    return;
  PacketLog::clear();
  server.sendHeader(F("Location"), DASHBOARD_URL);
  server.send(303, F("text/plain"), "");
}

void ConfigManager::handleRestart()
{
  if (getState() == IOTWEBCONF_STATE_ONLINE)
  {
    // -- Authenticate
    if (!server.authenticate(IOTWEBCONF_ADMIN_USER_NAME, getApPasswordParameter()->valueBuffer))
    {
      IOTWEBCONF_DEBUG_LINE(F("Requesting authentication."));
      server.requestAuthentication();
      return;
    }
  }

  // only a POST from the button restarts: a GET (a reloaded tab, the browser's history) just offers the button
  if (server.method() != HTTP_POST)
  {
    String g = String(FPSTR(IOTWEBCONF_HTML_HEAD));
    g += "<style>" + String(FPSTR(IOTWEBCONF_HTML_STYLE_INNER)) + "</style>";
    g += FPSTR(IOTWEBCONF_HTML_HEAD_END);
    g += FPSTR(IOTWEBCONF_HTML_BODY_INNER);
    g += FPSTR(PAGE_TITLE_HTML);
    g += "<form method='post' action='" + String(RESTART_URL) + "'><button type='submit'>Restart the station</button></form><br />";
    g += "<button onclick=\"window.location.href='/';\">Go Back</button>";
    g += FPSTR(IOTWEBCONF_HTML_END);
    g.replace("{v}", FPSTR(TITLE_TEXT));
    server.send(200, "text/html; charset=UTF-8", g);
    return;
  }
  Log::console(PSTR("Restart requested on the web page by %s"), server.client().remoteIP().toString().c_str());
  {
    String c = "Restart button on the web page (" + server.client().remoteIP().toString() + ")";
    setRestartCause(c.c_str());
  }
  String s = String(FPSTR(IOTWEBCONF_HTML_HEAD));
  s += "<style>" + String(FPSTR(IOTWEBCONF_HTML_STYLE_INNER)) + "</style>";
  s += "<meta http-equiv=\"refresh\" content=\"8; url=/\">";
  s += FPSTR(IOTWEBCONF_HTML_HEAD_END);
  s += FPSTR(IOTWEBCONF_HTML_BODY_INNER);
  s += FPSTR(PAGE_TITLE_HTML);
  s += "Ground Station is restarting...<br /><br/>";
  s += FPSTR(IOTWEBCONF_HTML_END);

  s.replace("{v}", FPSTR(TITLE_TEXT));

  server.send(200, "text/html; charset=UTF-8", s);
  Stats::flush();
  Battery::flush();
  ConsoleLog::flush();
  delay(100);
  ESP.restart();
}

bool ConfigManager::formValidator(iotwebconf2::WebRequestWrapper *webRequestWrapper)
{
  String name = webRequestWrapper->arg(this->getThingNameParameter()->getId());

  if (name.length() < 3)
  {
    this->getThingNameParameter()->errorMessage = "Your ground station name must have more then 3 characters and less then 25 and should be unique.";
    return false;
  }

  if (!strcmp(name.c_str(), thingName))
  {
    this->getThingNameParameter()->errorMessage = "Please, change your station name to something unique. Be creative!";
    return false;
  }

  for (const char *c = name.c_str(); *c != '\0'; c++)
  {
    if (!((*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'Z') || *c == '_' || (*c >= 'a' && *c <= 'z')))
    {
      this->getThingNameParameter()->errorMessage = "Allowed characters are: [0-9 A-Z a-z _]";
      return false;
    }
  }

  return true;
}

void ConfigManager::resetAPConfig()
{
  getWifiSsidParameter()->valueBuffer[0] = '\0';
  getWifiPasswordParameter()->valueBuffer[0] = '\0';
  strncpy(getApPasswordParameter()->valueBuffer, initialApPassword, IOTWEBCONF_WORD_LEN);
  strncpy(getThingNameParameter()->valueBuffer, thingName, IOTWEBCONF_WORD_LEN);
  strncpy(getThingName(), thingName, IOTWEBCONF_WORD_LEN);

  saveConfig();
}

void ConfigManager::resetAllConfig()
{
  getWifiSsidParameter()->valueBuffer[0] = '\0';
  getWifiPasswordParameter()->valueBuffer[0] = '\0';
  strncpy(getApPasswordParameter()->valueBuffer, initialApPassword, IOTWEBCONF_WORD_LEN);
  strncpy(getThingNameParameter()->valueBuffer, thingName, IOTWEBCONF_WORD_LEN);
  strncpy(getThingName(), thingName, IOTWEBCONF_WORD_LEN);
  strncpy(mqttPortParam.valueBuffer, MQTT_DEFAULT_PORT, MQTT_PORT_LENGTH);
  strncpy(mqttServerParam.valueBuffer, MQTT_DEFAULT_SERVER, MQTT_SERVER_LENGTH);
  mqttUserParam.valueBuffer[0] = '\0';
  mqttPassParam.valueBuffer[0] = '\0';
  latitude[0] = '\0';
  longitude[0] = '\0';
  //oledBright[0] = '\0'; // Disabled to avoid turining display off
  allowTx[0] = '\0';
  remoteTune[0] = '\0';
  telemetry3rd[0] = '\0';
  testMode[0] = '\0';
  autoUpdate[0] = '\0';
  boardTemplate[0] = '\0';
  modemStartup[0] = '\0';
  advancedConfig[0] = '\0';

  saveConfig();
}

boolean ConfigManager::init()
{
  boolean validConfig = IotWebConf2::init();

  // when wifi credentials are set but we are not able to connect (maybe wrong credentials)
  // we fall back to AP mode during 2 minutes after which we try to connect again and repeat.
  setApTimeoutMs(atoi(AP_TIMEOUT_MS));

  // no board selected
  if (!strcmp(board, ""))
  {
    boardDetection();
  }

  if (strlen(advancedConfig))
    parseAdvancedConf();

  parseModemStartup();

  strcpy(savedThingName, this->getThingName());
  return validConfig;
}

void ConfigManager::boardDetection()
{
  // List all compatible boards configuration
  /*Serial.println(F("\nSupported boards:"));
  for (uint8_t ite=0; ite<((sizeof(boards)/sizeof(boards[0])));ite++)
  {
    Serial.println("");
    Serial.println(boards[ite].BOARD);
    Serial.print(F(" OLED: Adrs 0x"));    Serial.print(boards[ite].OLED__address,HEX);
    Serial.print(F(" SDA:"));      Serial.print(boards[ite].OLED__SDA);
    Serial.print(F(" SCL:"));      Serial.print(boards[ite].OLED__SCL);
    Serial.print(F(" RST:"));      Serial.print(boards[ite].OLED__RST);
    Serial.print(F(" BUTTON:"));   Serial.println(boards[ite].PROG__BUTTON);
    Serial.print(F(" Lora Module "));
    if (boards[ite].L_radio) {Serial.print(F("SX1278 ")); } else {Serial.print(F("SX1268:"));} ;
    Serial.print(F(" NSS:"));      Serial.print(boards[ite].L_NSS);
    Serial.print(F(" MOSI:"));     Serial.print(boards[ite].L_MOSI);
    Serial.print(F(" MISO:"));     Serial.print(boards[ite].L_MISO);
    Serial.print(F(" SCK:"));      Serial.print(boards[ite].L_SCK);

    if (boards[ite].L_DI00) {Serial.print(F(" DI00:")); Serial.print(boards[ite].L_DI00);}
    if (boards[ite].L_DI01) {Serial.print(F(" DI01:")); Serial.print(boards[ite].L_DI01);}
    if (boards[ite].L_BUSSY) {Serial.print(F(" BUSSY:")); Serial.print(boards[ite].L_BUSSY);}
    Serial.println("");
  }*/

  // test OLED configuration
  Log::error(PSTR("Automatic board detection running... "));
 
 
  // If the cpu is a ESP32-PICO-D4 (Lilygo T3_v1.6.1) we have to avoid using pin GPIO16 as this is used for the FLASH_CS 
  // https://github.com/mpmarks/tinyGS-newboards/commit/e520086f1b43c7cea4cb85d996f0fc379f2d2786

#if CONFIG_IDF_TARGET_ESP32S3
// nothing yet
#elif CONFIG_IDF_TARGET_ESP32C3
// nothing yet
#else
  if (strcmp(ESP.getChipModel(), "ESP32-PICO-D4") != 0) {
        for (uint8_t ite = 0; ite < ((sizeof(boards) / sizeof(boards[0]))); ite++)
      {
        Log::error(PSTR("%s \n"), boards[ite].BOARD);
      if (boards[ite].OLED__RST != UNUSED) {
        pinMode(boards[ite].OLED__RST, OUTPUT);
        digitalWrite(boards[ite].OLED__RST, LOW);
        delay(25);
        digitalWrite(boards[ite].OLED__RST, HIGH);
      }
        Wire.begin(boards[ite].OLED__SDA, boards[ite].OLED__SCL);
        Wire.beginTransmission(boards[ite].OLED__address);
        if (!Wire.endTransmission())
        {
          Log::error(PSTR("Compatible OLED FOUND"));
          itoa(ite, board, 10);
          return;
        }
        else
        {
          Log::error(PSTR("Not Compatible board found, please select it manually on the web config panel"));
        }
      }
    };
#endif
}

void ConfigManager::printConfig()
{
  Log::debug(PSTR("MQTT Port: %u\nMQTT Server: %s\nMQTT Pass: %s\nLatitude: %f\nLongitude: %f"), getMqttPort(), getMqttServer(), getMqttPass(), getLatitude(), getLongitude());
  Log::debug(PSTR("tz: %s\nOLED Bright: %u\nTX %s"), getTZ(),  getOledBright(), getAllowTx() ? "Enable" : "Disable");
  if (getBoardTemplate()[0] != '\0') 
    Log::debug(PSTR("board_template: %s"),getBoardTemplate());
  else 
    Log::debug(PSTR("board: %u --> %s\n:"),getBoard(), boards[getBoard()].BOARD.c_str());
}

// void ConfigManager::setMqttServer(const char *server)
// {
//   // check if server is valid
//   if (strlen(server) < MQTT_SERVER_LENGTH)
//   {
//     strncpy(mqttServer, server, MQTT_SERVER_LENGTH);
//     this->saveConfig();
//   }
// }

// void ConfigManager::setMqttPort (uint16_t port)
// {
//   if (port > 0 && port < 65535)
//   {
//     itoa(port, mqttPort, 10);
//     this->saveConfig();
//   }
// }

// void ConfigManager::setMqttUser(const char *user)
// {
//   if (strlen(user) < MQTT_USER_LENGTH)
//   {
//     strncpy(mqttUser, user, MQTT_USER_LENGTH);
//     this->saveConfig();
//   }
// }

// void ConfigManager::setMqttPass(const char *pass)
// {
//   if (strlen(pass) < MQTT_PASS_LENGTH)
//   {
//       strncpy (mqttPass, pass, MQTT_PASS_LENGTH);
//       this->saveConfig ();
//   }
// }

// void ConfigManager::setLatitude (const char* lat) {
//     if (strlen (lat) < MIN_COORDINATE_LENGTH) {
//         if (!isnan (atof (lat))) {
//             strncpy (latitude, lat, COORDINATE_LENGTH);
//             this->saveConfig ();
//         }
//     }
// }

// void ConfigManager::setLongitude (const char* lon) {
//     if (strlen (lon) < MIN_COORDINATE_LENGTH) {
//         if (!isnan (atof (lon))) {
//             strncpy (longitude, lon, COORDINATE_LENGTH);
//             this->saveConfig ();
//         }
//     }
// }

// void ConfigManager::setTZ (const char* tz) {
//     if (strlen (tz) < TZ_LENGTH) {
//         strncpy (this->tz, tz, TZ_LENGTH);
//         this->saveConfig ();
//     }
// }

void ConfigManager::configSavedCallback()
{
  // If the station name changes we have to restart as it is considered a different station
  if (strcmp(getThingName(), savedThingName))
  {
    setRestartCause("station name changed");
    ESP.restart();
  }

  if (!remoteSave) // remote save is set to true when saving programatically, it's false if the callback comes from web
  {
    forceApMode(false);
    parseModemStartup();
    MQTT_Client::getInstance().scheduleRestart();
 
    // Prog button already pressed so something is wrong.. trying to amend it..
    if (!digitalRead(boards[getBoard()].PROG__BUTTON)) {
        Log::error(PSTR("Wrong selection Prog button pressed, trying to solve it"));
        switch (getBoard()) {
          case 8:
               Log::error(PSTR("8->14"));
               strcpy(board, "14");
               this->saveConfig();
               break;
          case 9:
               Log::error(PSTR("9->18"));
               strcpy(board, "18");
               this->saveConfig();
               break;
          case 14:
               Log::error(PSTR("14->8"));
               strcpy(board, "8");
               this->saveConfig();
               break;
          case 18:
               Log::error(PSTR("18->9"));
               strcpy(board, "9");
               this->saveConfig();
               break;
        } 
      // seems that prog butto is still pressed wrong so chosing a safe config.
        if (!digitalRead(boards[getBoard()].PROG__BUTTON)) {
               Log::error(PSTR("Wrong board moving to a safe config"));
               strcpy(board, "0");
               this->saveConfig();
                    }
    }
  }

  parseAdvancedConf();
  remoteSave = false; // reset to false so web callbacks are received as false
  
}

void ConfigManager::parseAdvancedConf()
{
  if (!strlen(advancedConfig))
    return;

  StaticJsonDocument<512> doc;
  deserializeJson(doc, (const char *)advancedConfig);

  if (doc.containsKey(F("dmode")))
  {
    Log::setLogLevel(doc["dmode"]);
  }

  if (doc.containsKey(F("flipOled")))
  {
    advancedConf.flipOled = doc["flipOled"];
  }

  if (doc.containsKey(F("dnOled")))
  {
    advancedConf.dnOled = doc["dnOled"];
  }

  if (doc.containsKey(F("lowPower")))
  {
    advancedConf.lowPower = doc["lowPower"];
  }

  if (doc.containsKey(F("batteryProtect")))
  {
    advancedConf.batteryProtect = doc["batteryProtect"];
  }
}

void ConfigManager::parseModemStartup()
{
  if (modemStartup[0] == '\0')
    return; // no modem configured yet
  
  StaticJsonDocument<768> doc;
  DeserializationError error = deserializeJson(doc, (const char *)modemStartup);

  if (error.code() != DeserializationError::Ok || !doc.containsKey("mode"))
  {
    Log::console(PSTR("ERROR: Your modem config is invalid. Resetting to default"));
    modemStartup[0] = '\0';
    saveConfig();
    return;
  }

  // a saved startup config outside this board's range would leave the radio unconfigured after every boot
  if (!Radio::frequencyAllowed(doc["freq"].as<float>()))
  {
    Log::console(PSTR("Saved modem config %s @ %.4f MHz is outside the range of this board, not used"), doc["sat"] | "", doc["freq"].as<float>());
    return;
  }

  ModemInfo &m = status.modeminfo;
  const char* mode = doc["mode"].as<const char*>();
  strncpy(m.modem_mode, mode ? mode : "", sizeof(m.modem_mode) - 1);
  m.modem_mode[sizeof(m.modem_mode) - 1] = '\0';
  strcpy(m.satellite, doc["sat"].as<char *>());
  m.NORAD = doc["NORAD"];

  if (strcmp(m.modem_mode, "LoRa") == 0)
  {
    m.frequency = doc["freq"];
    m.bw = doc["bw"];
    m.sf = doc["sf"];
    m.cr = doc["cr"];
    m.sw = doc["sw"];
    m.power = doc["pwr"];
    m.preambleLength = doc["pl"];
    m.gain = doc["gain"];
    m.crc = doc["crc"];
    m.fldro = doc["fldro"];
    m.iIQ = doc["iIQ"] ? doc["iIQ"].as<bool>() : false; // default to false if not set
    m.len = doc["len"] ? doc["len"].as<int>() : 0;      // default to 0 if not set
  }
  else
  {
    m.frequency = doc["freq"];
    m.bw = doc["bw"];
    m.bitrate = doc["br"];
    m.freqDev = doc["fd"];
    m.power = doc["pwr"];
    m.preambleLength = doc["pl"];
    m.OOK = doc["ook"];
    m.len = doc["len"];
    m.swSize = doc["fsw"].size();
    for (int i = 0; i < 8; i++)
    {
      if (i < m.swSize)
        m.fsw[i] = doc["fsw"][i];
      else
        m.fsw[i] = 0;
    }
    m.enc= doc["enc"];
    /////////////////////////////////////
    m.whitening_seed= doc["ws"];
    m.framing= doc["fr"];
    m.crc_by_sw= doc["cSw"];
    m.crc_nbytes= doc["cB"];
    m.crc_init= doc["cI"];
    m.crc_poly= doc["cP"];
    m.crc_finalxor= doc["cF"];
    m.crc_refIn= doc["cRI"];
    m.crc_refOut= doc["cRO"];
  }

  // packets Filter
  uint8_t filterSize = doc["filter"].size();
  for (int i = 0; i < 8; i++)
  {
    if (i < filterSize)
      status.modeminfo.filter[i] = doc["filter"][i];
    else
      status.modeminfo.filter[i] = 0;
  }

  if (Radio::getInstance().isReady())
    Radio::getInstance().begin();
}

bool ConfigManager::parseBoardTemplate(board_t &board)
{
  StaticJsonDocument<512> doc;
  DeserializationError error = deserializeJson(doc, ConfigManager::getInstance().getBoardTemplate());

  if (error.code() != DeserializationError::Ok || !doc.containsKey("radio"))
  {
    Log::console(PSTR("Error: Your Board template is not valid. Unable to finish setup."));
    return false;
  }

  board.OLED__address = doc["aADDR"];
  board.OLED__SDA = doc["oSDA"];
  board.OLED__SCL = doc["oSCL"];
  if (doc.containsKey("oRST"))
    board.OLED__RST = doc["oRST"];
  else
    board.OLED__RST = UNUSED;
  board.PROG__BUTTON = doc["pBut"];
  board.BOARD_LED = doc["led"];
  board.L_radio = doc["radio"];
  board.L_NSS = doc["lNSS"];
  board.L_DI00 = doc["lDIO0"];
  board.L_DI01 = doc["lDIO1"];
  board.L_BUSSY = doc["lBUSSY"];
  board.L_RST = doc["lRST"];
  board.L_MISO = doc["lMISO"];
  board.L_MOSI = doc["lMOSI"];
  board.L_SCK = doc["lSCK"];
  board.L_TCXO_V = doc["lTCXOV"];
  if (doc.containsKey("RXEN"))
    board.RX_EN = doc["RXEN"];
  else
    board.RX_EN = UNUSED;
  if (doc.containsKey("TXEN"))
    board.TX_EN = doc["TXEN"];
  else
    board.TX_EN = UNUSED;

  return true;
}

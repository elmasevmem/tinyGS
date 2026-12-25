/*
  MQTTClient.cpp - MQTT connection class
  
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

#include "MQTT_Client.h"
#include "ArduinoJson.h"
#if ARDUINOJSON_USE_LONG_LONG == 0 && !PLATFORMIO
#error "Using Arduino IDE is not recommended, please follow this guide https://github.com/G4lile0/tinyGS/wiki/Arduino-IDE or edit /ArduinoJson/src/ArduinoJson/Configuration.hpp and amend to #define ARDUINOJSON_USE_LONG_LONG 1 around line 68"
#endif
#include "mbedtls/base64.h"
#include "../Radio/Radio.h"
#include "../OTA/OTA.h"
#include "../Logger/Logger.h"
#include "../Stats/Stats.h"
#include "../Options/Options.h"
#include "../Battery/Battery.h"
#include "../Logger/ConsoleLog.h"
#include "../ResetReason.h"
#include <WiFi.h>
#include <esp_ota_ops.h>

static volatile bool wifiDroppedSinceConnect = false;
static volatile uint8_t lastWifiDiscReason = 0;

static void formatDuration(unsigned long sec, char* out, size_t outSize)
{
  if (sec < 60)
    snprintf(out, outSize, "%lus", sec);
  else if (sec < 3600)
    snprintf(out, outSize, "%lum%02lus", sec / 60, sec % 60);
  else
    snprintf(out, outSize, "%luh%02lum", sec / 3600, (sec % 3600) / 60);
}

MQTT_Client::MQTT_Client()
    : PubSubClient(espClient)
{
#ifdef SECURE_MQTT
//  espClient.setCACert(usingNewCert ? newRoot_CA : DSTroot_CA);
espClient.setCACert(newRoot_CA);
#endif
  randomTime = random(randomTimeMax - randomTimeMin) + randomTimeMin;
  radioConfigMutex = xSemaphoreCreateMutex();
  
  // Crear cola de paquetes RX para envío asíncrono (burst de imágenes FSK)
  rxQueue = xQueueCreate(RX_QUEUE_SIZE, sizeof(RxPacketMessage));
  if (rxQueue == NULL) {
    Log::console(PSTR("ERROR: Failed to create RX packet queue"));
  }
}

// The router sometimes keeps the station on a link that hardly carries data (seen at 802.11b, 1 Mbit/s): the WiFi
// reads as connected, but DNS lookups and connections fail until the station restarts. After 3 failed MQTT
// connections in a row with the WiFi up, the WiFi is renewed: disconnect without forgetting the settings, the WiFi
// manager connects again (and the transmit power is set again, see wifiReconnected()). At most once in 15 min, so a
// TinyGS server or internet outage does not keep dropping the WiFi.
static void renewWifiIfStuck(bool mqttConnected, int rc)
{
  static uint8_t failures = 0;
  static uint32_t lastRenew = 0;
  static bool renewed = false;
  if (mqttConnected || !WiFi.isConnected() || rc > 0)   // rc > 0: the server answered (refused the login)
  {
    failures = 0;
    return;
  }
  if (++failures < 3 || (renewed && millis() - lastRenew < 15 * 60 * 1000UL))
    return;
  failures = 0;
  renewed = true;
  lastRenew = millis();
  Log::console(PSTR("WiFi connected (%d dBm) but the MQTT server was not reached 3 times in a row: renewing the WiFi connection"),
               (int)WiFi.RSSI());
  WiFi.disconnect(false);
}

void MQTT_Client::loop()
{
  unsigned long loopNow = millis();
  if (wasConnected && lastLoopMs != 0)
  {
    unsigned long gap = loopNow - lastLoopMs;
    if (gap >= 3000)
    {
      recentLongLoopMs = gap;
      recentLongLoopAt = loopNow;
    }
  }
  lastLoopMs = loopNow;

  if (!connected())
  {
    if (wasConnected)
    {
      wasConnected = false;
      dropState = state();
      dropUpSec = (loopNow - connectedSinceMs) / 1000;
      dropLoopGapMs = (recentLongLoopAt && (loopNow - recentLongLoopAt) < 30000) ? recentLongLoopMs : 0;
      dropWifiLost = !WiFi.isConnected() || wifiDroppedSinceConnect;
      dropWifiReason = wifiDroppedSinceConnect ? lastWifiDiscReason : 0;
      if (!closeReason)
      {
        drops++;
        time_t t = time(NULL);
        lastDropAt = t > 1600000000 ? (uint32_t)t : 0;
        if (dropWifiLost)
          snprintf(lastDropReason, sizeof(lastDropReason), "WiFi lost");
        else if (dropState == MQTT_CONNECTION_TIMEOUT || dropState == MQTT_CONNECTION_LOST)
          snprintf(lastDropReason, sizeof(lastDropReason), dropLoopGapMs >= 3000 ? "%s (loop paused %lu s)" : "%s",
                   dropState == MQTT_CONNECTION_TIMEOUT ? "keep-alive timeout" : "connection lost", dropLoopGapMs / 1000);
        else
          snprintf(lastDropReason, sizeof(lastDropReason), "rc=%d", dropState);
      }
    }
    status.mqtt_connected = false;
    if (millis() - lastConnectionAtempt > reconnectionInterval * connectionAtempts + randomTime)
    {
      Log::debug(PSTR("Random reconnection delay: %lu ms"), randomTime);
      lastConnectionAtempt = millis();
      connectionAtempts++;

      lastPing = millis();
      int rssi = WiFi.RSSI();
      if (connectionAtempts > 1)
      {
        Log::console(PSTR("Attempting MQTT connection... (retry %u, prev rc=%d, WiFi %d dBm)"),
                     (unsigned)(connectionAtempts - 1), lastConnectRc, rssi);
      }
      else if (!everConnected)
      {
        Log::console(PSTR("Attempting MQTT connection... (initial, WiFi %d dBm)"), rssi);
      }
      else if (closeReason)
      {
        Log::console(PSTR("Attempting MQTT connection... (closed for %s, WiFi %d dBm)"), closeReason, rssi);
        closeReason = nullptr;
      }
      else
      {
        char up[24];
        formatDuration(dropUpSec, up, sizeof(up));
        if (dropWifiLost)
        {
          char sig[20] = "WiFi not connected";   // no signal reading while the WiFi is down
          if (WiFi.isConnected()) snprintf(sig, sizeof(sig), "WiFi %d dBm", rssi);
          if (dropWifiReason)
            Log::console(PSTR("Attempting MQTT connection... (WiFi lost: %s (%u) after %s, %s)"),
                         WiFi.disconnectReasonName((wifi_err_reason_t)dropWifiReason), (unsigned)dropWifiReason, up, sig);
          else
            Log::console(PSTR("Attempting MQTT connection... (WiFi disconnected after %s, %s)"), up, sig);
        }
        else if (dropState == MQTT_CONNECTION_TIMEOUT)
        {
          if (dropLoopGapMs >= 3000)
            Log::console(PSTR("Attempting MQTT connection... (keep-alive timeout, loop paused %lus, after %s, WiFi %d dBm)"),
                         dropLoopGapMs / 1000, up, rssi);
          else
            Log::console(PSTR("Attempting MQTT connection... (keep-alive timeout after %s, WiFi %d dBm)"), up, rssi);
        }
        else if (dropState == MQTT_CONNECTION_LOST)
        {
          if (dropLoopGapMs >= 3000)
            Log::console(PSTR("Attempting MQTT connection... (connection lost, loop paused %lus, after %s, WiFi %d dBm)"),
                         dropLoopGapMs / 1000, up, rssi);
          else
            Log::console(PSTR("Attempting MQTT connection... (connection lost after %s, WiFi %d dBm)"), up, rssi);
        }
        else
        {
          Log::console(PSTR("Attempting MQTT connection... (disconnected rc=%d after %s, WiFi %d dBm)"), dropState, up, rssi);
        }
      }
      reconnect();
      renewWifiIfStuck(connected(), lastConnectRc);
      lastLoopMs = millis();
    }
  }
  else
  {
    connectionAtempts = 0;
    status.mqtt_connected = true;
    if (!wasConnected)
    {
      wasConnected = true;
      everConnected = true;
      connectedSinceMs = loopNow;
      wifiDroppedSinceConnect = false;
      recentLongLoopAt = 0;
      closeReason = nullptr;
    }
  }

  if (connectionAtempts > connectionTimeout)
  {
    Log::console(PSTR("Unable to connect to MQTT Server after many atempts. Restarting..."));
    // if board is on LOW POWER mode instead of directly reboot it, force a 4hours deep sleep. 
    ConfigManager &configManager = ConfigManager::getInstance();
    if (configManager.getLowPower()) 
    {
      Radio &radio = Radio::getInstance();
      uint32_t sleep_seconds = 4*3600; // 4 hours deep sleep. 
      Log::debug(PSTR("deep_sleep_enter"));
      esp_sleep_enable_timer_wakeup( 1000000ULL * sleep_seconds); // using ULL  Unsigned Long long
      delay(100);
      Serial.flush();
      WiFi.disconnect(true);
      delay(100);
      //  TODO: apagar OLED
      radio.moduleSleep();
      esp_deep_sleep_start();
      delay(1000);   // shouldn't arrive here
    }
    else 
    {
      setRestartCause("no MQTT connection after many attempts");
      ConsoleLog::flush();
      ESP.restart();
    }
  }

  restoreAssignment();
  PubSubClient::loop();
  manualSelection();
  retakeRejected();

  // Procesar cola de paquetes RX pendientes (para burst de imágenes FSK)
  processRxQueue();

  unsigned long now = millis();
  if (now - lastPing > pingInterval && connected())
  {
    lastPing = now;
    if (scheduledRestart)
      sendWelcome();
    else
    {
      StaticJsonDocument<192> doc;
      doc["Vbat"] = voltage();
      doc["Mem"] = ESP.getFreeHeap();
      doc["MinMem"] = ESP.getMinFreeHeap();    // Mínimo histórico
      doc["MaxBlk"] = ESP.getMaxAllocHeap();   // Bloque más grande disponible
      doc["RSSI"] = WiFi.RSSI();
      doc["radio"] = status.radio_error;
      doc["InstRSSI"] = status.modeminfo.currentRssi;

      char buffer[256];
      serializeJson(doc, buffer);
      Log::debug(PSTR("%s"), buffer);
      publish(buildTopic(teleTopic, topicPing).c_str(), buffer, false);
    }
  }
}

void MQTT_Client::disconnectFor(const char* reason)
{
  closeReason = reason;
  PubSubClient::disconnect();
}

void MQTT_Client::reconnect()
{
  ConfigManager &configManager = ConfigManager::getInstance();
  uint64_t chipId = ESP.getEfuseMac();
  char clientId[13];
  sprintf(clientId, "%04X%08X", (uint16_t)(chipId >> 32), (uint32_t)chipId);

  // Resolve the server name first: when the lookup fails inside connect(), the TLS client keeps the error
  // code of the previous attempt and an old TLS error would be logged instead of the DNS failure.
  // The address is cached, so connect() does not ask the router again.
  if (WiFi.isConnected())
  {
    IPAddress ip;
    if (WiFi.hostByName(configManager.getMqttServer(), ip) != 1)
    {
      status.mqtt_connected = false;
      lastConnectRc = MQTT_CONNECT_FAILED;
      Log::console(PSTR("MQTT connect failed: DNS lookup failed (WiFi %d dBm)"), WiFi.RSSI());
      return;
    }
  }

  if (connect(clientId, configManager.getMqttUser(), configManager.getMqttPass(), buildTopic(teleTopic, topicStatus).c_str(), 2, false, "0"))
  {
    yield();
    Log::console(PSTR("Connected to MQTT!"));
    status.mqtt_connected = true;
    everConnected = true;
    wasConnected = true;
    connectedSinceMs = millis();
    wifiDroppedSinceConnect = false;
    recentLongLoopAt = 0;
    closeReason = nullptr;
    subscribeToAll();
    sendWelcome();
  }
  else
  {
    status.mqtt_connected = false;
    int rc = state();
    int rssi = WiFi.RSSI();
    lastConnectRc = rc;

    switch (rc)
    {
      case MQTT_CONNECTION_TIMEOUT:
        Log::console(PSTR("MQTT connect failed: server timeout (rc=%d, WiFi %d dBm)"), rc, rssi);
        break;
      case MQTT_CONNECT_FAILED:
      {
        if (connectionAtempts > 3)
        {
#ifdef SECURE_MQTT
//          if (usingNewCert)
//            espClient.setCACert(DSTroot_CA);
//          else
            espClient.setCACert(newRoot_CA);
//          usingNewCert = !usingNewCert;
#endif
        }
#ifdef SECURE_MQTT
        if (!WiFi.isConnected())
        {
          Log::console(PSTR("MQTT connect failed: WiFi not connected (rc=%d)"), rc);
        }
        else
        {
          char errBuf[64] = "";
          int tlsErr = espClient.lastError(errBuf, sizeof(errBuf));
          unsigned freeKb = (unsigned)(ESP.getFreeHeap() / 1024);
          unsigned maxBlkKb = (unsigned)(ESP.getMaxAllocHeap() / 1024);
          if (tlsErr >= 0)
            Log::console(PSTR("MQTT connect failed: DNS lookup failed (rc=%d, WiFi %d dBm)"), rc, rssi);
          else if (tlsErr == -1)
            Log::console(PSTR("MQTT connect failed: TCP/TLS connect timeout or refused (rc=%d, WiFi %d dBm, heap %u/%u KB)"),
                         rc, rssi, freeKb, maxBlkKb);
          else
            Log::console(PSTR("MQTT connect failed: TLS err -0x%X (%s) (WiFi %d dBm, heap %u/%u KB)"),
                         (unsigned)(-tlsErr), errBuf, rssi, freeKb, maxBlkKb);
        }
#else
        Log::console(PSTR("MQTT connect failed: TCP connect failed (rc=%d, WiFi %d dBm)"), rc, rssi);
#endif
        break;
      }
      case MQTT_CONNECT_BAD_PROTOCOL:
        Log::console(PSTR("MQTT connect failed: bad protocol (rc=%d)"), rc);
        break;
      case MQTT_CONNECT_BAD_CLIENT_ID:
        Log::console(PSTR("MQTT connect failed: bad client ID (rc=%d)"), rc);
        break;
      case MQTT_CONNECT_UNAVAILABLE:
        Log::console(PSTR("MQTT connect failed: server unavailable (rc=%d)"), rc);
        break;
      case MQTT_CONNECT_BAD_CREDENTIALS:
      case MQTT_CONNECT_UNAUTHORIZED:
      {
        char ipBuffer[16];
        WiFi.localIP().toString().toCharArray(ipBuffer, sizeof(ipBuffer));
        Log::console(PSTR("MQTT authentication failure (rc=%d). You can check the MQTT credentials connecting to the config panel on the ip: %s."), rc, ipBuffer);
        break;
      }
      default:
        Log::console(PSTR("MQTT connect failed (rc=%d, WiFi %d dBm)"), rc, rssi);
    }
  }
}

String MQTT_Client::buildTopic(const char *baseTopic, const char *cmnd)
{
  ConfigManager &configManager = ConfigManager::getInstance();
  
  // Usar buffer estático para evitar fragmentación del heap
  static char topicBuffer[128];
  
  const char* user = configManager.getMqttUser();
  const char* station = configManager.getThingName();
  
  // Construir el topic directamente sin usar String::replace()
  char* p = topicBuffer;
  const char* src = baseTopic;
  
  while (*src) {
    if (strncmp(src, "%user%", 6) == 0) {
      strcpy(p, user);
      p += strlen(user);
      src += 6;
    } else if (strncmp(src, "%station%", 9) == 0) {
      strcpy(p, station);
      p += strlen(station);
      src += 9;
    } else if (strncmp(src, "%cmnd%", 6) == 0) {
      strcpy(p, cmnd);
      p += strlen(cmnd);
      src += 6;
    } else {
      *p++ = *src++;
    }
  }
  *p = '\0';
  
  return String(topicBuffer);
}

void MQTT_Client::subscribeToAll()
{
  subscribe(buildTopic(globalTopic, "#").c_str());
  subscribe(buildTopic(cmndTopic, "#").c_str());
}

void MQTT_Client::sendWelcome()
{
  scheduledRestart = false;
  ConfigManager &configManager = ConfigManager::getInstance();
  time_t now;
  time(&now);

  uint64_t chipId = ESP.getEfuseMac();
  char clientId[13];
  sprintf(clientId, "%04X%08X", (uint16_t)(chipId >> 32), (uint32_t)chipId);

  const size_t capacity = JSON_ARRAY_SIZE(2) + JSON_OBJECT_SIZE(18) + 22 + 20 + 20 + 20 + 40 + 20 + 40;
  DynamicJsonDocument doc(capacity);
  JsonArray station_location = doc.createNestedArray("station_location");
  station_location.add(configManager.getLatitude());
  station_location.add(configManager.getLongitude());
  doc["tx"] = configManager.getAllowTx();
  doc["time"] = now;
  doc["version"] = status.version;
  doc["git_version"] = status.git_version;
  doc["sat"] = status.modeminfo.satellite;
  doc["ip"] = WiFi.localIP().toString();
  if (configManager.getLowPower())
    doc["lp"].set(configManager.getLowPower());
  doc["modem_conf"].set(configManager.getModemStartup());
  doc["boardTemplate"].set(configManager.getBoardTemplate());
  doc["Mem"] = ESP.getFreeHeap();
  doc["Size"] = ESP.getSketchSize();
  doc["MD5"] = ESP.getSketchMD5();
  doc["board"] = configManager.getBoard();
  doc["mac"] = clientId;
  doc["seconds"] = millis()/1000;
  doc["Vbat"] = voltage();
  doc["chip"] = ESP.getChipModel();
  doc["slot"] = esp_ota_get_running_partition ()->label;
  doc["pSize"] = esp_ota_get_running_partition ()->size;
  doc["idfv"] = esp_get_idf_version();
  board_t board;
  if (configManager.getBoardConfig(board))
    doc["radioChip"] = board.L_radio;

  Log::debug(PSTR("Running on %s"),  esp_ota_get_running_partition ()->label);
  Log::debug(PSTR("Partition size: %d bytes"),esp_ota_get_running_partition ()->size);
  Log::debug(PSTR("ESP-IDF version: %s"), esp_get_idf_version());


  char buffer[1048];
  serializeJson(doc, buffer);
  publish(buildTopic(teleTopic, topicWelcome).c_str(), buffer, false);
}

void MQTT_Client::sendRx(String packet, bool noisy, String raw_packet)
{
  ConfigManager &configManager = ConfigManager::getInstance();

  // Capacidad dinámica: base + tamaño de los strings de datos
  const size_t capacity = JSON_ARRAY_SIZE(2) + JSON_OBJECT_SIZE(24) + 256 + packet.length() + raw_packet.length();
  DynamicJsonDocument doc(capacity);
  JsonArray station_location = doc.createNestedArray("station_location");
  station_location.add(configManager.getLatitude());
  station_location.add(configManager.getLongitude());
  doc["mode"] = status.modeminfolastpckt.modem_mode;
  doc["frequency"] = status.modeminfolastpckt.frequency;
  doc["frequency_offset"] = status.modeminfolastpckt.freqOffset;
  if (status.lastPacketInfo.freqDoppler!=0)  doc["f_doppler"]= status.lastPacketInfo.freqDoppler;
 
  doc["satellite"] = status.modeminfolastpckt.satellite;
  
  if (strcmp(status.modeminfolastpckt.modem_mode, "LoRa") == 0)
  {
    doc["sf"] = status.modeminfolastpckt.sf;
    doc["cr"] = status.modeminfolastpckt.cr;
    doc["bw"] = status.modeminfolastpckt.bw;
    doc["iIQ"] = status.modeminfolastpckt.iIQ;
  }
  else
  {
    doc["bitrate"] = status.modeminfolastpckt.bitrate;
    doc["freqdev"] = status.modeminfolastpckt.freqDev;
    doc["rxBw"] = status.modeminfolastpckt.bw;
    doc["data_raw"] = raw_packet;
  }

  doc["rssi"] = status.lastPacketInfo.rssi;
  doc["snr"] = status.lastPacketInfo.snr;
  doc["frequency_error"] = status.lastPacketInfo.frequencyerror;
  doc["unix_GS_time"] = status.lastPacketInfo.unix_time;
  doc["usec_time"] = status.lastPacketInfo.usec_time;
  doc["crc_error"] = status.lastPacketInfo.crc_error;
  doc["data"] = packet;
  doc["NORAD"] = status.modeminfolastpckt.NORAD;
  doc["noisy"] = noisy;

  // Buffer dinámico basado en tamaño real del JSON
  size_t bufferSize = measureJson(doc) + 1;
  char* buffer = (char*)malloc(bufferSize);
  if (buffer == nullptr) {
    Log::error(PSTR("sendRx: Failed to allocate buffer (%u bytes)"), bufferSize);
    return;
  }
  
  serializeJson(doc, buffer, bufferSize);
  Log::debugAsync(PSTR("%s"), buffer);
  if (!publish(buildTopic(teleTopic, topicRx).c_str(), buffer, false) && connected())
    Log::consoleAsync(PSTR("Packet not sent to TinyGS: the MQTT message is %u bytes, over the %u byte buffer"),
                      (unsigned)(bufferSize - 1), (unsigned)getBufferSize());
  
  free(buffer);
}

// Versión de sendRx que usa la info guardada en la cola
// Esto evita problemas si la configuración cambió entre encolar y enviar
void MQTT_Client::sendRxFromQueue(const RxPacketMessage& msg)
{
  ConfigManager &configManager = ConfigManager::getInstance();

  size_t packetLen = strlen(msg.packet);
  size_t rawLen = strlen(msg.raw_packet);
  
  const size_t capacity = JSON_ARRAY_SIZE(2) + JSON_OBJECT_SIZE(24) + 256 + packetLen + rawLen;
  DynamicJsonDocument doc(capacity);
  JsonArray station_location = doc.createNestedArray("station_location");
  station_location.add(configManager.getLatitude());
  station_location.add(configManager.getLongitude());
  doc["mode"] = msg.modem_mode;
  doc["frequency"] = msg.frequency;
  doc["frequency_offset"] = msg.freqOffset;
  if (msg.freqDoppler != 0) doc["f_doppler"] = msg.freqDoppler;
 
  doc["satellite"] = msg.satellite;
  
  if (strcmp(msg.modem_mode, "LoRa") == 0)
  {
    doc["sf"] = msg.sf;
    doc["cr"] = msg.cr;
    doc["bw"] = msg.bw;
    doc["iIQ"] = msg.iIQ;
  }
  else
  {
    doc["bitrate"] = msg.bitrate;
    doc["freqdev"] = msg.freqDev;
    doc["rxBw"] = msg.bw;
    doc["data_raw"] = msg.raw_packet;
  }

  doc["rssi"] = msg.rssi;
  doc["snr"] = msg.snr;
  doc["frequency_error"] = msg.frequencyerror;
  doc["unix_GS_time"] = msg.unix_time;
  doc["usec_time"] = msg.usec_time;
  doc["crc_error"] = msg.crc_error;
  doc["data"] = msg.packet;
  doc["NORAD"] = msg.NORAD;
  doc["noisy"] = msg.noisy;

  size_t bufferSize = measureJson(doc) + 1;
  char* buffer = (char*)malloc(bufferSize);
  if (buffer == nullptr) {
    Log::error(PSTR("sendRxFromQueue: Failed to allocate buffer (%u bytes)"), bufferSize);
    return;
  }
  
  serializeJson(doc, buffer, bufferSize);
  Log::debugAsync(PSTR("%s"), buffer);
  if (!publish(buildTopic(teleTopic, topicRx).c_str(), buffer, false) && connected())
    Log::consoleAsync(PSTR("Packet not sent to TinyGS: the MQTT message is %u bytes, over the %u byte buffer"),
                      (unsigned)(bufferSize - 1), (unsigned)getBufferSize());
  
  free(buffer);
}

// Encolar paquete para envío asíncrono (no bloquea la recepción de radio)
// Guarda copia de la info del modem AL MOMENTO DE RECIBIR para evitar
// problemas si la configuración cambia antes de enviar por MQTT
void MQTT_Client::queueRx(const String& packet, bool noisy, const String& raw_packet)
{
  if (rxQueue == NULL) {
    // Fallback: enviar directamente si no hay cola
    sendRx(packet, noisy, raw_packet);
    return;
  }
  
  RxPacketMessage msg;
  msg.noisy = noisy;
  
  // Copiar info del modem AL MOMENTO DE RECIBIR  (solo campos necesarios)
  strncpy(msg.modem_mode, status.modeminfolastpckt.modem_mode, sizeof(msg.modem_mode) - 1);
  msg.modem_mode[sizeof(msg.modem_mode) - 1] = '\0';
  strncpy(msg.satellite, status.modeminfolastpckt.satellite, sizeof(msg.satellite) - 1);
  msg.satellite[sizeof(msg.satellite) - 1] = '\0';
  msg.frequency = status.modeminfolastpckt.frequency;
  msg.freqOffset = status.modeminfolastpckt.freqOffset;
  msg.NORAD = status.modeminfolastpckt.NORAD;
  msg.sf = status.modeminfolastpckt.sf;
  msg.cr = status.modeminfolastpckt.cr;
  msg.bw = status.modeminfolastpckt.bw;
  msg.iIQ = status.modeminfolastpckt.iIQ;
  msg.bitrate = status.modeminfolastpckt.bitrate;
  msg.freqDev = status.modeminfolastpckt.freqDev;
  
  // Info del paquete
  msg.rssi = status.lastPacketInfo.rssi;
  msg.snr = status.lastPacketInfo.snr;
  msg.frequencyerror = status.lastPacketInfo.frequencyerror;
  msg.freqDoppler = status.lastPacketInfo.freqDoppler;
  msg.crc_error = status.lastPacketInfo.crc_error;
  msg.unix_time = status.lastPacketInfo.unix_time;
  msg.usec_time = status.lastPacketInfo.usec_time;
  
  // Copiar strings de datos (truncar si es necesario)
  size_t packetLen = packet.length();
  size_t rawLen = raw_packet.length();
  
  if (packetLen >= sizeof(msg.packet)) {
    Log::debugAsync(PSTR("Warning: packet truncated from %u to %u"), packetLen, sizeof(msg.packet) - 1);
    packetLen = sizeof(msg.packet) - 1;
  }
  if (rawLen >= sizeof(msg.raw_packet)) {
    Log::debugAsync(PSTR("Warning: raw_packet truncated from %u to %u"), rawLen, sizeof(msg.raw_packet) - 1);
    rawLen = sizeof(msg.raw_packet) - 1;
  }
  
  memcpy(msg.packet, packet.c_str(), packetLen);
  msg.packet[packetLen] = '\0';
  
  memcpy(msg.raw_packet, raw_packet.c_str(), rawLen);
  msg.raw_packet[rawLen] = '\0';
  
  // Intentar encolar sin bloquear (timeout = 0)
  if (xQueueSend(rxQueue, &msg, 0) != pdTRUE) {
    // Cola llena - descartar paquete más antiguo e intentar de nuevo
    RxPacketMessage discarded;
    xQueueReceive(rxQueue, &discarded, 0);
    if (xQueueSend(rxQueue, &msg, 0) == pdTRUE) {
      Log::debugAsync(PSTR("RX queue full, oldest packet discarded"));
    } else {
      Log::debugAsync(PSTR("RX queue error, packet lost"));
    }
  }
}

// Procesar cola de paquetes pendientes (llamada desde loop)
void MQTT_Client::processRxQueue()
{
  if (rxQueue == NULL || !connected())
    return;
  
  RxPacketMessage msg;
  
  // Procesar hasta 2 paquetes por ciclo para no bloquear demasiado tiempo
  int processed = 0;
  while (processed < 2 && xQueueReceive(rxQueue, &msg, 0) == pdTRUE) {
    sendRxFromQueue(msg);
    processed++;
  }
  
  // Debug: mostrar estado de la cola si hay paquetes pendientes
  UBaseType_t pending = uxQueueMessagesWaiting(rxQueue);
  if (pending > 0) {
    Log::debugAsync(PSTR("RX queue: %u packets pending"), pending);
  }
}

void MQTT_Client::sendStatus()
{
  ConfigManager &configManager = ConfigManager::getInstance();
  time_t now;
  time(&now);
  struct timeval tv;
  gettimeofday(&tv, NULL);
  StaticJsonDocument<512> doc;
  JsonArray station_location = doc.createNestedArray("station_location");
  station_location.add(configManager.getLatitude());
  station_location.add(configManager.getLongitude());

  doc["version"] = status.version;
  doc["board"] = configManager.getBoard();
  doc["tx"] = configManager.getAllowTx();

  doc["mode"] = status.modeminfo.modem_mode;
  doc["frequency"] = status.modeminfo.frequency;
  doc["frequency_offset"] = status.modeminfo.freqOffset;
  doc["satellite"] = status.modeminfo.satellite;
  doc["NORAD"] = status.modeminfo.NORAD;

  if (strcmp(status.modeminfo.modem_mode, "LoRa") == 0)
  {
    doc["sf"] = status.modeminfo.sf;
    doc["cr"] = status.modeminfo.cr;
    doc["bw"] = status.modeminfo.bw;
  }
  else
  {
    doc["bitrate"] = status.modeminfo.bitrate;
    doc["freqdev"] = status.modeminfo.freqDev;
    doc["rxBw"] = status.modeminfo.bw;
  }

  doc["pl"] = status.modeminfo.preambleLength;
  doc["CRC"] = status.modeminfo.crc;
  doc["FLDRO"] = status.modeminfo.fldro;
  doc["OOK"] = status.modeminfo.OOK;

  doc["rssi"] = status.lastPacketInfo.rssi;
  doc["snr"] = status.lastPacketInfo.snr;
  doc["frequency_error"] = status.lastPacketInfo.frequencyerror;
  doc["crc_error"] = status.lastPacketInfo.crc_error;
  doc["unix_GS_time"] = now;
  doc["usec_time"] = (int64_t)tv.tv_usec + tv.tv_sec * 1000000ll;
//  doc["time_offset"] = status.time_offset;

  char buffer[1024];
  serializeJson(doc, buffer);
  publish(buildTopic(statTopic, topicStatus).c_str(), buffer, false);
}

void MQTT_Client::sendAdvParameters()
{
  ConfigManager &configManager = ConfigManager::getInstance();
  StaticJsonDocument<512> doc;
  doc["adv_prm"].set(configManager.getAvancedConfig());
  char buffer[512];
  serializeJson(doc, buffer);
  Log::debug(PSTR("%s"), buffer);
  publish(buildTopic(teleTopic, topicGet_adv_prm).c_str(), buffer, false);
}

void MQTT_Client::sendWeblogin () {
    Log::debug (PSTR ("Asking for weblogin link"));
    if (publish (buildTopic (teleTopic, "get_weblogin").c_str (), "1", false)) {
        Log::debug (PSTR ("Weblogin link requested by mqtt"));
    } else {
        Log::error (PSTR ("Weblogin link request by mqtt failed"));
    }
}

// last time the smart selection kept the current satellite against an assignment (see the reset command)
static uint32_t lastKeepMs = 0;
static char lastKeptSat[25] = "";
static char lastNotTakenSat[40] = "";

// Some constellations use one name for many satellites (e.g. Tianqi): an assignment with the current name but
// orbit data that puts the satellite somewhere else now (more than 5 deg apart) is another satellite.
static bool otherOrbitSameName(const uint8_t* newTle)
{
  double az1, el1, az2, el2;
  if (!Radio::positionNow(status.modeminfo.tle, az1, el1) || !Radio::positionNow(newTle, az2, el2))
    return false;
  double r = M_PI / 180.0;
  double c = sin(el1 * r) * sin(el2 * r) + cos(el1 * r) * cos(el2 * r) * cos((az1 - az2) * r);
  return acos(c > 1 ? 1 : (c < -1 ? -1 : c)) / r > 5.0;
}

// The last assignment the radio took, kept in RTC memory: it survives a crash, a watchdog or software restart and
// deep sleep (not a power loss), costs no flash writes, and lets the station go on with the satellite it was
// following instead of taking whatever the server sends first after a restart.
struct SavedAssignment
{
  uint32_t magic;
  uint16_t len;
  uint32_t sum;
  uint8_t payload[1024];
};
RTC_NOINIT_ATTR static SavedAssignment savedAssignment;
static const uint32_t SAVED_MAGIC = 0x7A5A1B01;
static bool restoreChecked = false;

static uint32_t savedSum(const uint8_t* p, uint16_t len)
{
  uint32_t h = 2166136261u;
  for (uint16_t i = 0; i < len; i++) h = (h ^ p[i]) * 16777619u;
  return h ^ len;
}

static void saveAssignment(const uint8_t* p, unsigned int len)
{
  if (len > sizeof(savedAssignment.payload))
    return;
  memcpy(savedAssignment.payload, p, len);
  savedAssignment.len = len;
  savedAssignment.sum = savedSum(p, len);
  savedAssignment.magic = SAVED_MAGIC;
}

static uint32_t lastBegineHash = 0;   // FNV-1a hash of the last applied "begine" payload

// Smart satellite selection: is the new pass better than what is left of the current one? Scores come from
// Radio::minutesInView (open sky minutes weighted by elevation and sky direction). A clearly better pass (1.5
// times the score) always wins; one at least 1.2 times better only when the current one is nearly over (2 open sky
// minutes or less). A current satellite that scores 0 (set, or only behind obstacles) gives way to any pass.
//
// The new pass is judged by what switching NOW gains (newGain, see switchGain()): the part of it that would be
// missed by staying until the current pass ends. A satellite that is just rising is still up then, so leaving a
// satellite high in the sky for it threw away the best minutes of the current pass for a few low ones
// (seen: UEL-Y-SYS at 30 deg left for a Tianqi at 3 deg). It is taken up when the current pass ends instead.
static bool betterPass(int curLeft, float curScore, int newLeft, float newScore, float newGain)
{
  if (curScore <= 0.05f)
    return true;
  if (newScore <= 0)
    return false;
  if (newGain >= 1.5f * curScore)
    return true;
  return curLeft <= 2 && newGain >= 1.2f * curScore;   // near the end: at least 20% better, no hopping between satellites flying together
}

// Score of the new pass that switching now gains over taking it when the current pass ends (curEnd minutes from
// now): the whole score minus what is still left of it from then on. weight: the new satellite's score factor.
static float switchGain(const uint8_t* newTle, float newScore, int curEnd, float weight, bool fsk)
{
  if (curEnd <= 0)
    return newScore;
  float later = 0;
  Radio::minutesInView(newTle, 15, &later, nullptr, nullptr, curEnd, nullptr, fsk);
  float g = newScore - later * weight;
  return g < 0 ? 0 : g;
}

// Assignments the horizon mask turned down. The server does not always offer a satellite again, so when
// the current pass has no open sky left, loop() takes up the best of these that is in the open sky.
struct RejectedAssignment
{
  char sat[25];
  uint32_t at;      // millis() when it was turned down, 0 = empty
  uint16_t len;
  bool fsk;         // an FSK assignment (minimum elevation for FSK)
  uint8_t payload[1024];
};
static RejectedAssignment rejected[8];
static bool replaying = false;
// one buffer for the replayed assignments (restore, retake, Listen): they never run inside each other, and the
// HTTPS update check needs every KB of a large free block while MQTT holds its TLS connection
static uint8_t replayBuf[1024];
// one scratch buffer for short-lived copies that are parsed in place (zero-copy) or serialized: rejectedTle(),
// selectionJson() and the assignment hash. None of them runs inside another while the buffer is in use; it
// cannot be replayBuf (a replayed assignment is parsed while the hash is computed) or the begine "original".
static uint8_t scratchBuf[1024];

// Pick by hand (dashboard "Listen" button): the station takes a satellite from the turned-down list whatever
// its score, and keeps it until its pass is over (or "Auto" is pressed). Assignments for other satellites that
// come meanwhile are turned down and kept in the list, as the smart selection does. The request comes from the
// web server and is carried out in loop(), like the other replayed assignments.
static bool forceTake = false;          // the assignment being applied now was picked by hand: no smart check
static bool manualHold = false;
static char manualSat[25] = "";
static uint32_t manualAt = 0;
static int pendingTake = -1;
static char pendingTakeSat[25] = "";
static bool pendingAuto = false;
static const uint32_t REJECTED_MAX_AGE_MS = 20 * 60 * 1000;

static bool isFsk(const char* mode) { return mode && strcmp(mode, "FSK") == 0; }
static bool curFsk() { return isFsk(status.modeminfo.modem_mode); }

// "mode":"FSK" in an assignment payload, without parsing it
static bool payloadFsk(const uint8_t* p, unsigned int len)
{
  static const char key[] = "\"mode\"";
  for (unsigned int i = 0; i + sizeof(key) - 1 < len; i++) {
    if (memcmp(p + i, key, sizeof(key) - 1) != 0) continue;
    unsigned int j = i + sizeof(key) - 1;
    while (j < len && (p[j] == ' ' || p[j] == ':' || p[j] == '"')) j++;
    return j + 3 <= len && memcmp(p + j, "FSK", 3) == 0;
  }
  return false;
}

static void rememberRejected(const char* sat, const uint8_t* payload, unsigned int length)
{
  if (length > sizeof(rejected[0].payload))
    return;
  RejectedAssignment* slot = nullptr;
  for (auto& r : rejected)
    if (r.at != 0 && strncmp(r.sat, sat, sizeof(r.sat) - 1) == 0) { slot = &r; break; }
  if (!slot)
    for (auto& r : rejected)
      if (!slot || r.at == 0 || (slot->at != 0 && r.at < slot->at)) slot = &r;   // empty or oldest
  strncpy(slot->sat, sat, sizeof(slot->sat) - 1);
  slot->sat[sizeof(slot->sat) - 1] = 0;
  memcpy(slot->payload, payload, length);
  slot->len = length;
  slot->fsk = payloadFsk(payload, length);
  slot->at = millis() | 1;
}

static void forgetRejected(const char* sat)
{
  for (auto& r : rejected)
    if (r.at != 0 && strncmp(r.sat, sat, sizeof(r.sat) - 1) == 0) r.at = 0;
}

// Satellite tle from an assignment payload (tle or tlx); false if it has none
static bool rejectedTle(const RejectedAssignment& r, uint8_t* tle)
{
  StaticJsonDocument<768> doc;
  uint8_t* copy = scratchBuf;   // parsing changes its input (zero-copy); keep the stored payload intact
  memcpy(copy, r.payload, r.len);
  if (deserializeJson(doc, copy, r.len) != DeserializationError::Ok)
    return false;
  const char* b64 = doc.containsKey("tle") ? doc["tle"].as<const char*>() : (doc.containsKey("tlx") ? doc["tlx"].as<const char*>() : nullptr);
  size_t outLen = 0;
  return b64 && strlen(b64) <= 84 && mbedtls_base64_decode(tle, 64, &outLen, (const unsigned char*)b64, strlen(b64)) == 0;
}

// One satellite for the "Satellite selection" card: position now, rest of the pass (path, minutes, score)
static void selectionEntry(String& out, const char* sat, const char* mode, float freq, const uint8_t* tle, int ageS,
                           int* leftOut = nullptr, float* scoreOut = nullptr)
{
  int16_t path[16][2];
  int n = 0;
  float score = 0;
  int left = Radio::minutesInView(tle, 15, &score, path, &n, 0, nullptr, isFsk(mode));
  score *= Options::satWeight(sat);
  double az = 0, el = 0;
  bool pos = Radio::positionNow(tle, az, el);
  if (leftOut) *leftOut = left;
  if (scoreOut) *scoreOut = score;
  String name = sat;
  name.replace("\\", "\\\\");
  name.replace("\"", "\\\"");
  char buf[160];
  snprintf(buf, sizeof(buf), "{\"sat\":\"%s\",\"mode\":\"%s\",\"freq\":%.4f,\"age\":%d,\"pos\":%d,\"az\":%.0f,\"el\":%.1f,\"w\":%.0f,\"left\":%d,\"score\":%.2f,\"path\":[",
           name.c_str(), mode, freq, ageS, pos ? 1 : 0, az, el, pos ? Options::skyWeight(az, el) * 100 : 0, left, score);
  out += buf;
  for (int i = 0; i < n; i++) {
    snprintf(buf, sizeof(buf), "%s[%d,%d]", i ? "," : "", path[i][0], path[i][1]);
    out += buf;
  }
  out += "]";
}

// JSON for the dashboard card: the satellite listened to and the turned-down assignments kept in memory
void MQTT_Client::selectionJson(String& out)
{
  out = "{\"on\":";
  out += Options::get().horizonMask ? "1" : "0";
  out += ",\"cur\":";
  int curLeft = 0;
  float curScore = 0;
  bool curKnown = status.modeminfo.tle[0] != 0;
  int curEnd = 0;   // when the current pass ends (minutes), for the switch gain of each turned-down pass
  if (curKnown)
    Radio::minutesInView(status.modeminfo.tle, 15, nullptr, nullptr, nullptr, 0, &curEnd, curFsk());
  if (status.modeminfo.satellite[0] && strcmp(status.modeminfo.satellite, "Waiting") != 0) {
    selectionEntry(out, status.modeminfo.satellite, status.modeminfo.modem_mode, status.modeminfo.frequency,
                   status.modeminfo.tle, -1, &curLeft, &curScore);
    out += manualHold ? ",\"man\":1}" : ",\"man\":0}";
  } else
    out += "null";
  out += ",\"list\":[";
  bool first = true;
  int bestI = -1, takeI = -1;
  float bestScore = 0, takeGain = 0;
  String items[8];
  bool take[8] = {false};
  for (int i = 0; i < 8; i++) {
    RejectedAssignment& r = rejected[i];
    if (r.at == 0 || millis() - r.at > REJECTED_MAX_AGE_MS)
      continue;
    uint8_t tle[64] = {0};
    rejectedTle(r, tle);   // first: it uses the scratch buffer that doc below points into
    StaticJsonDocument<768> doc;
    uint8_t* copy = scratchBuf;   // parsing changes its input (zero-copy)
    memcpy(copy, r.payload, r.len);
    if (deserializeJson(doc, copy, r.len) != DeserializationError::Ok)
      continue;
    int left = 0;
    float score = 0;
    selectionEntry(items[i], r.sat, doc["mode"] | "", doc["freq"] | 0.0f, tle, (millis() - r.at) / 1000, &left, &score);
    float gain = switchGain(tle, score, curEnd, Options::satWeight(r.sat), r.fsk);
    take[i] = !manualHold && left > 0 && !Options::skipped(r.sat) && (!curKnown || betterPass(curLeft, curScore, left, score, gain));
    // the same choice as retakeRejected(): among those worth switching to, the most lost by waiting
    if (take[i] && (takeI < 0 || gain > takeGain)) { takeGain = gain; takeI = i; }
    if (left > 0 && score > bestScore) { bestScore = score; bestI = i; }
  }
  if (takeI >= 0) bestI = takeI;
  for (int i = 0; i < 8; i++) {
    if (!items[i].length())
      continue;
    out += first ? "" : ",";
    first = false;
    out += items[i];
    out += ",\"id\":";
    out += String(i);
    out += ",\"next\":";
    out += (i == bestI) ? (take[i] ? "2" : "1") : "0";   // 1: first to be taken up again, 2: will be taken up now
    out += "}";
  }
  out += "],\"dw\":[";
  for (int i = 0; i < 8; i++) {
    out += i ? "," : "";
    out += String(Options::get().dirWeight[i]);
  }
  out += "],\"minel\":";
  out += String(Options::get().minEl);
  out += ",\"fullel\":";
  out += String(Options::get().fullEl);
  out += "}";
}

// After a restart: go on with the satellite of the saved assignment while it still has some of its pass left.
// Runs once the clock is set (the pass is computed from it), before the first assignment from the server is
// applied, so that one is compared with the restored satellite by the smart selection.
void MQTT_Client::restoreAssignment()
{
  // the clock must be set from the internet: after a brownout the board's own clock was 9-13 min off, and the
  // saved pass was then judged over ("not taken up after the restart") while it was still going on
  if (restoreChecked || !status.radio_ready || time(NULL) < 1600000000 || !ConsoleLog::clockSet())
    return;
  restoreChecked = true;
  if (!Options::get().horizonMask)
    return;   // smart selection off: the station waits for the server's assignment, as the stock firmware does
  SavedAssignment& a = savedAssignment;
  if (a.magic != SAVED_MAGIC || a.len == 0 || a.len > sizeof(a.payload) || a.sum != savedSum(a.payload, a.len))
    return;
  uint8_t* buf = replayBuf;
  memcpy(buf, a.payload, a.len);
  StaticJsonDocument<768> doc;
  if (deserializeJson(doc, buf, a.len) != DeserializationError::Ok)
    return;
  const char* sat = doc["sat"] | "";
  const char* b64 = doc.containsKey("tle") ? doc["tle"].as<const char*>() : (doc.containsKey("tlx") ? doc["tlx"].as<const char*>() : nullptr);
  uint8_t tle[64] = {0};
  size_t outLen = 0;
  if (!b64 || strlen(b64) > 84 || mbedtls_base64_decode(tle, sizeof(tle), &outLen, (const unsigned char*)b64, strlen(b64)) != 0)
    return;
  float score = 0;
  int left = Radio::minutesInView(tle, 15, &score, nullptr, nullptr, 0, nullptr, isFsk(doc["mode"] | ""));
  score *= Options::satWeight(sat);   // as in the Keeping / Switching lines
  double az = 0, el = -90;
  Radio::positionNow(tle, az, el);
  if (el < 0 && left <= 0)
  {
    Log::console(PSTR("Saved assignment %s not taken up after the restart: its pass is over"), sat);
    return;
  }
  if (Options::skipped(sat))
  {
    Log::console(PSTR("Saved assignment %s not taken up after the restart: in \"Never switch to\" (Station options)"), sat);
    return;
  }
  Log::console(PSTR("Going on with %s after the restart (az %.0f, el %.0f, %d min / score %.1f left this pass)"),
               sat, az, el, left, score);
  memcpy(buf, a.payload, a.len);   // parsing changed it
  uint16_t len = a.len;
  char topic[] = "tinygs/local/restore/cmnd/begine";
  replaying = true;   // no ack: the server did not send this command now
  manageMQTTData(topic, buf, len);
  replaying = false;
}

bool MQTT_Client::requestTake(int id, const char* sat)
{
  if (id < 0 || id >= 8 || rejected[id].at == 0 || strncmp(rejected[id].sat, sat, sizeof(rejected[id].sat) - 1) != 0)
    return false;
  strncpy(pendingTakeSat, sat, sizeof(pendingTakeSat) - 1);
  pendingTakeSat[sizeof(pendingTakeSat) - 1] = 0;
  pendingTake = id;
  return true;
}

void MQTT_Client::requestAuto()
{
  pendingAuto = true;
}

static void endManual(const char* why)
{
  manualHold = false;
  Log::console(PSTR("Hand-picked %s released (%s): the smart satellite selection decides again"), manualSat, why);
}

// Carries out a "Listen" / "Auto" request from the dashboard and ends a hand pick when its pass is over
void MQTT_Client::manualSelection()
{
  if (pendingAuto)
  {
    pendingAuto = false;
    if (manualHold)
      endManual("Auto pressed");
  }
  if (pendingTake >= 0)
  {
    RejectedAssignment& r = rejected[pendingTake];
    pendingTake = -1;
    if (r.at == 0 || strncmp(r.sat, pendingTakeSat, sizeof(r.sat) - 1) != 0)
    {
      Log::console(PSTR("Listen %s: no longer in the list"), pendingTakeSat);
      return;
    }
    char sat[25];
    strncpy(sat, r.sat, sizeof(sat) - 1);
    sat[sizeof(sat) - 1] = 0;
    uint16_t len = r.len;
    memcpy(replayBuf, r.payload, len);
    uint8_t* buf = replayBuf;
    r.at = 0;
    // the satellite listened to now goes into the list, so that it can be picked back (its assignment is the
    // saved one, in RTC memory); taken out again if the radio does not take the new one
    char prev[25] = "";
    strncpy(prev, status.modeminfo.satellite, sizeof(prev) - 1);
    SavedAssignment& a = savedAssignment;
    bool prevKept = a.magic == SAVED_MAGIC && a.len > 0 && a.len <= sizeof(a.payload) && a.sum == savedSum(a.payload, a.len) &&
                    prev[0] && strcmp(prev, "Waiting") != 0 && strcmp(prev, sat) != 0;
    if (prevKept)
      rememberRejected(prev, a.payload, a.len);
    char topic[] = "tinygs/local/manual/cmnd/begine";
    replaying = true;   // no ack: the server did not send this command now
    forceTake = true;
    manageMQTTData(topic, buf, len);
    forceTake = false;
    replaying = false;
    if (!status.radio_ready || strcmp(status.modeminfo.satellite, sat) != 0)
    {
      if (prevKept)
        forgetRejected(prev);
      Log::console(PSTR("Listen %s: the radio did not take the assignment"), sat);
      return;
    }
    manualHold = true;
    strncpy(manualSat, sat, sizeof(manualSat) - 1);
    manualAt = millis();
    Log::console(PSTR("Listening to %s, picked by hand on the dashboard, until its pass is over (was %s)"), sat, prev);
    return;
  }
  static uint32_t lastCheck = 0;
  if (!manualHold || millis() - lastCheck < 15000)
    return;
  lastCheck = millis();
  if (strcmp(status.modeminfo.satellite, manualSat) != 0)
    endManual("another satellite was set");
  else if (millis() - manualAt > 30 * 60 * 1000)
    endManual("30 min");
  else if (status.modeminfo.tle[0] != 0 && time(NULL) > 1600000000)
  {
    int16_t path[16][2];
    int n = 0;
    Radio::minutesInView(status.modeminfo.tle, 15, nullptr, path, &n);
    if (n == 0)
      endManual("its pass is over");
  }
}

void MQTT_Client::retakeRejected()
{
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck < 15000)
    return;
  lastCheck = millis();
  if (manualHold || !Options::get().horizonMask || !status.radio_ready)
    return;
  bool any = false;
  for (auto& r : rejected)
  {
    if (r.at != 0 && millis() - r.at > REJECTED_MAX_AGE_MS) r.at = 0;
    any |= r.at != 0;
  }
  if (!any)
    return;
  float curScore = 0;
  int curEnd = 0;
  int curLeft = status.modeminfo.tle[0] != 0 ? Radio::minutesInView(status.modeminfo.tle, 15, &curScore, nullptr, nullptr, 0, &curEnd, curFsk()) : 0;
  curScore *= Options::satWeight(status.modeminfo.satellite);
  // Among the turned-down passes that are worth switching to now, the one waiting would lose most of (a just
  // rising pass with the highest score is not worth it and must not keep a better candidate waiting)
  bool curKnown = status.modeminfo.tle[0] != 0;
  RejectedAssignment* best = nullptr;
  int bestLeft = 0;
  float bestScore = 0, bestGain = -1;
  for (auto& r : rejected)
  {
    uint8_t tle[64] = {0};
    if (r.at == 0 || !rejectedTle(r, tle))
      continue;
    float score = 0;
    int left = Radio::minutesInView(tle, 15, &score, nullptr, nullptr, 0, nullptr, r.fsk);
    score *= Options::satWeight(r.sat);
    if (left <= 0 || Options::skipped(r.sat))
      continue;
    float gain = switchGain(tle, score, curEnd, Options::satWeight(r.sat), r.fsk);
    if (curKnown && !betterPass(curLeft, curScore, left, score, gain))
      continue;
    if (gain > bestGain || (gain == bestGain && score > bestScore)) { best = &r; bestLeft = left; bestScore = score; bestGain = gain; }
  }
  if (!best)
    return;
  Log::console(PSTR("Taking up %s again (turned down %lu min ago, %d min / score %.1f in the open sky this pass)"),
               best->sat, (unsigned long)((millis() - best->at) / 60000), bestLeft, bestScore);
  uint8_t* buf = replayBuf;
  uint16_t len = best->len;
  memcpy(buf, best->payload, len);
  best->at = 0;
  char topic[] = "tinygs/local/retake/cmnd/begine";
  replaying = true;   // no ack: the server did not send this command now
  manageMQTTData(topic, buf, len);
  replaying = false;
}

void MQTT_Client::manageMQTTData(char *topic, uint8_t *payload, unsigned int length)
{
  Radio &radio = Radio::getInstance();

  bool global = true;
  char *command;
  strtok(topic, "/");                      // tinygs
  if (strcmp(strtok(NULL, "/"), "global")) // user
  {
    global = false;
    strtok(NULL, "/"); // station
  }
  strtok(NULL, "/"); // cmnd
  command = strtok(NULL, "/");
  uint16_t result = 0xFF;

  if (!strcmp(command, commandSatPos))
  {
    manageSatPosOled((char *)payload, length);
    return; // no ack
  }

  if (!strcmp(command, commandReset))
  {
    // The server sends this to a station that stays on a satellite other than the one it assigned, shortly
    // after the smart selection kept the current pass: such a reset only throws away the pass being received
    // (seen twice, 20 and 40 s after "Keeping ..."). Within 3 min of that it is logged and not followed;
    // any other reset command is followed. With "Ignore reset commands" (Station options) none is followed.
    // Each line says what the station was doing, so the log shows what the server may have reacted to.
    char ctx[140];
    if (lastKeepMs)
      snprintf(ctx, sizeof(ctx), "on %s; last kept a pass %lu s ago (%s instead of %s)", status.modeminfo.satellite,
               (unsigned long)((millis() - lastKeepMs) / 1000), lastKeptSat, lastNotTakenSat);
    else
      snprintf(ctx, sizeof(ctx), "on %s; no pass kept against an assignment since the start", status.modeminfo.satellite);
    if (Options::ignoreServerReset())
    {
      // the server repeats it every few minutes: the first one in full, then one line per 30 min with the count
      static uint32_t lastResetLog = 0;
      static uint16_t resetsNotLogged = 0;
      if (lastResetLog == 0 || millis() - lastResetLog >= 30 * 60 * 1000UL)
      {
        char more[48] = "";
        if (resetsNotLogged)
          snprintf(more, sizeof(more), "; %u more since the last such line", (unsigned)resetsNotLogged);
        Log::console(PSTR("Restart requested by the TinyGS server (MQTT reset command%s) not followed: \"Ignore reset commands\" is on in Station options (%s%s)"),
                     global ? ", sent to all stations" : "", ctx, more);
        lastResetLog = millis();
        resetsNotLogged = 0;
      }
      else
        resetsNotLogged++;
      return;
    }
    if (!global && lastKeepMs && millis() - lastKeepMs < 3 * 60 * 1000)
    {
      Log::console(PSTR("Restart requested by the TinyGS server not followed: it came %lu s after the station kept %s instead of switching to %s"),
                   (unsigned long)((millis() - lastKeepMs) / 1000), lastKeptSat, lastNotTakenSat);
      return;
    }
    Log::console(PSTR("Restart requested by the TinyGS server (MQTT reset command%s; %s)"), global ? ", sent to all stations" : "", ctx);
    delay(50);   // the logger task writes the line before the flush
    setRestartCause(global ? "TinyGS server reset command (all stations)" : "TinyGS server reset command");
    Stats::flush();
    Battery::flush();
    ConsoleLog::flush();
    ESP.restart();
  }

  if (!strcmp(command, commandUpdate))
  {
    OTA::update();
    return; // no ack
  }

  if (!strcmp(command, commandWeblogin))
  {
    Log::consoleAsync(PSTR("Weblogin: %.*s"), length, payload);
    return; // no ack
  }

  if (!strcmp(command, commandFrame))
  {
    uint8_t frameNumber = atoi(strtok(NULL, "/"));
    StaticJsonDocument<512> doc;
    deserializeJson(doc, payload, length);
    status.remoteTextFrameLength[frameNumber] = doc.size();
    Log::debug(PSTR("Received frame: %u"), status.remoteTextFrameLength[frameNumber]);

    for (uint8_t n = 0; n < status.remoteTextFrameLength[frameNumber]; n++)
    {
      status.remoteTextFrame[frameNumber][n].text_font = doc[n][0];
      status.remoteTextFrame[frameNumber][n].text_alignment = doc[n][1];
      status.remoteTextFrame[frameNumber][n].text_pos_x = doc[n][2];
      status.remoteTextFrame[frameNumber][n].text_pos_y = doc[n][3];
      const char* text = doc[n][4].as<const char*>();
      strncpy(status.remoteTextFrame[frameNumber][n].text, text ? text : "", 
              sizeof(status.remoteTextFrame[frameNumber][n].text) - 1);
      status.remoteTextFrame[frameNumber][n].text[sizeof(status.remoteTextFrame[frameNumber][n].text) - 1] = '\0';

      Log::debug(PSTR("Text: %u Font: %u Alig: %u Pos x: %u Pos y: %u -> %s"), n,
                 status.remoteTextFrame[frameNumber][n].text_font,
                 status.remoteTextFrame[frameNumber][n].text_alignment,
                 status.remoteTextFrame[frameNumber][n].text_pos_x,
                 status.remoteTextFrame[frameNumber][n].text_pos_y,
                 status.remoteTextFrame[frameNumber][n].text);
    }

    result = 0;
  }

  if (!strcmp(command, commandStatus))
  {
    uint8_t mode = payload[0] - '0';
    Log::debug(PSTR("Remote status requested: %u"), mode); // right now just one mode
    sendStatus();
    return;
  }

  if (!strcmp(command, commandLog))
  {
    char logStr[length + 1];
    memcpy(logStr, payload, length);
    logStr[length] = '\0';
    Log::consoleAsync(PSTR("%s"), logStr);
    return; // do not send ack for this one
  }

  if (!strcmp(command, commandTx))
  {
    // Acquire mutex with longer timeout for TX operations
    if (xSemaphoreTake(radioConfigMutex, pdMS_TO_TICKS(5000)) != pdTRUE)
    {
      Log::consoleAsync(PSTR("ERROR: Could not acquire radio config mutex for TX"));
      return;
    }
    
    result = radio.sendTx(payload, length);
    Log::consoleAsync(PSTR("Sending TX packet!"));
    
    // Release mutex after transmission
    xSemaphoreGive(radioConfigMutex);
  }

  // ######################################################
  // ############## Remote tune commands ##################
  // ######################################################
  if (global)
    return;

  if (!strcmp(command, commandBeginp))
  {
    char buff[length + 1];
    memcpy(buff, payload, length);
    buff[length] = '\0';
    Log::debug(PSTR("%s"), buff);

    StaticJsonDocument<768> doc;
    DeserializationError error = deserializeJson(doc, payload, length);

    if (error.code() != DeserializationError::Ok || !doc.containsKey("mode"))
    {
      Log::consoleAsync(PSTR("ERROR: Your modem config is invalid. Resetting to default"));
      return;
    }

    // check frequecy is valid prior to load 
    board_t board;
    if (!ConfigManager::getInstance().getBoardConfig(board))
      return; 
    
    if (!Radio::checkFrequency(doc["freq"].as<float>(), doc["sat"] | ""))   // chip range, narrowed for band limited boards
      return;
    ModemInfo &m = status.modeminfo;
    m.tle[0]= 0;
    status.tle.freqDoppler = 0;
    status.tle.new_freqDoppler = 0;
    ConfigManager::getInstance().setModemStartup(buff);
  }

  if (!strcmp(command, commandBegine))
  {
    if (!replaying)
    {
      restoreAssignment();     // a server assignment right after a restart is compared with the restored satellite
      restoreChecked = true;   // (clock not set yet: too late to restore once the server's assignment is taken)
    }
    // deserializeJson() parses a writable buffer in place (zero-copy) and changes it, so keep the payload as
    // received for rememberRejected()
    static uint8_t original[sizeof(rejected[0].payload)];
    bool originalKept = length <= sizeof(original);
    if (originalKept)
      memcpy(original, payload, length);
    StaticJsonDocument<768> doc;
    DeserializationError error = deserializeJson(doc, payload, length);

    if (error.code() != DeserializationError::Ok || !doc.containsKey("mode"))
    {
      Log::consoleAsync(PSTR("ERROR: The received modem configuration is invalid. Ignoring."));
      return;
    }

    // check frequecy is valid prior to load  
    board_t board;
    if (!ConfigManager::getInstance().getBoardConfig(board))
      return; 
    
    if (!Radio::checkFrequency(doc["freq"].as<float>(), doc["sat"] | ""))   // chip range, narrowed for band limited boards
      return;

    // Horizon mask (Station options): finish the open sky part of the current satellite's pass instead of
    // switching. It counts the minutes the satellite spends in the open sky for the rest of this pass, also
    // when it is in a blocked direction now and climbs into the open sky later. Switch only when the new
    // satellite gives more open sky minutes and the current one is nearly done or not in the open sky right
    // now. A rejected assignment is kept and taken up again when the current pass is over (see loop()).
    const char* newSat = doc["sat"] | "";
    bool sameName = strcmp(newSat, status.modeminfo.satellite) == 0;
    bool otherSameName = false;
    if (sameName && status.modeminfo.tle[0] != 0) {
      const char* b = doc.containsKey("tle") ? doc["tle"].as<const char*>() : (doc.containsKey("tlx") ? doc["tlx"].as<const char*>() : nullptr);
      uint8_t t[64] = {0};
      size_t ol = 0;
      if (b && strlen(b) <= 84 && mbedtls_base64_decode(t, sizeof(t), &ol, (const unsigned char*)b, strlen(b)) == 0)
        otherSameName = otherOrbitSameName(t);
    }
    // "Never switch to" (Station options): turned down and not kept for later. Without a radio set up yet
    // (start-up with no saved assignment) it is taken: listening to it beats listening to nothing, and its
    // score is 0, so the next assignment the server sends replaces it.
    if (!forceTake && status.radio_ready && !sameName && Options::skipped(newSat))
    {
      lastKeepMs = millis();   // a reset command from the server soon after this is not followed (see the reset command)
      static char lastSkip[25] = "";
      static uint32_t lastSkipLog = 0;
      if (strncmp(lastSkip, newSat, sizeof(lastSkip) - 1) != 0 || millis() - lastSkipLog > 10 * 60 * 1000)
      {
        strncpy(lastSkip, newSat, sizeof(lastSkip) - 1);
        lastSkipLog = millis();
        Log::consoleAsync(PSTR("Staying on %s; not switching to %s (in \"Never switch to\", Station options)"), status.modeminfo.satellite, newSat);
      }
      return;
    }
    if (manualHold && !forceTake && status.radio_ready && (!sameName || otherSameName))
    {
      if (originalKept)
        rememberRejected(newSat, original, length);
      lastKeepMs = millis();   // a reset command from the server soon after this is not followed (see the reset command)
      strncpy(lastKeptSat, status.modeminfo.satellite, sizeof(lastKeptSat) - 1);
      snprintf(lastNotTakenSat, sizeof(lastNotTakenSat), "%s%s", otherSameName ? "another " : "", newSat);
      static char lastHeld[25] = "";
      static uint32_t lastHeldLog = 0;
      if (strncmp(lastHeld, newSat, sizeof(lastHeld) - 1) != 0 || millis() - lastHeldLog > 5 * 60 * 1000)
      {
        strncpy(lastHeld, newSat, sizeof(lastHeld) - 1);
        lastHeldLog = millis();
        Log::consoleAsync(PSTR("Keeping %s (picked by hand); not switching to %s"), status.modeminfo.satellite, lastNotTakenSat);
      }
      return;
    }
    if (!forceTake && Options::get().horizonMask && status.radio_ready && (!sameName || otherSameName) &&
        status.modeminfo.tle[0] != 0)
    {
      float curScore = 0, newScore = 0;
      int curEnd = 0;
      int curLeft = Radio::minutesInView(status.modeminfo.tle, 15, &curScore, nullptr, nullptr, 0, &curEnd, curFsk());
      curScore *= Options::satWeight(status.modeminfo.satellite);
      uint8_t newTle[64] = {0};
      double naz = 0, nel = -90;
      bool newKnown = false;
      const char* b64 = doc.containsKey("tle") ? doc["tle"].as<const char*>() : (doc.containsKey("tlx") ? doc["tlx"].as<const char*>() : nullptr);
      size_t outLen = 0;
      if (b64 && strlen(b64) <= 84 &&
          mbedtls_base64_decode(newTle, sizeof(newTle), &outLen, (const unsigned char*)b64, strlen(b64)) == 0)
        newKnown = Radio::positionNow(newTle, naz, nel);
      bool newFsk = isFsk(doc["mode"] | "");
      int newLeft = newKnown ? Radio::minutesInView(newTle, 15, &newScore, nullptr, nullptr, 0, nullptr, newFsk) : 0;
      newScore *= Options::satWeight(newSat);
      char newLabel[40];
      snprintf(newLabel, sizeof(newLabel), "%s%s", otherSameName ? "another " : "", newSat);
      // without orbit data the new pass cannot be judged: take it only when the current one is over
      float newGain = newKnown ? switchGain(newTle, newScore, curEnd, Options::satWeight(newSat), newFsk) : 0;
      bool take = newKnown ? betterPass(curLeft, curScore, newLeft, newScore, newGain) : curScore <= 0.05f;
      if (take)
      {
        if (curScore <= 0.05f)
          Log::consoleAsync(PSTR("Leaving %s (az %.0f, el %.0f: nothing left of this pass) for %s"),
                            status.modeminfo.satellite, status.tle.dSatAZ, status.tle.dSatEL, newLabel);
        else
          Log::consoleAsync(PSTR("Switching from %s (az %.0f, el %.0f, %d min / score %.1f left this pass) to %s (az %.0f, el %.0f, %d min / score %.1f, %.1f of it lost by waiting)"),
                            status.modeminfo.satellite, status.tle.dSatAZ, status.tle.dSatEL, curLeft, curScore, newLabel, naz, nel, newLeft, newScore, newGain);
      }
      else
      {
        if (originalKept)
          rememberRejected(newSat, original, length);
        lastKeepMs = millis();   // a reset command from the server soon after this is not followed (see the reset command)
        strncpy(lastKeptSat, status.modeminfo.satellite, sizeof(lastKeptSat) - 1);
        strncpy(lastNotTakenSat, newLabel, sizeof(lastNotTakenSat) - 1);
        // The server offers another satellite about once a minute: one line when a pass is first kept, then at
        // most one every 10 min with the number of offers turned down in between (they were 13 % of the log).
        static char keptPass[25] = "";
        static uint32_t lastSkipLog = 0;
        static uint16_t notLogged = 0;
        // an offered satellite with nothing left in the sky this pass (already set, or below the horizon) is
        // only counted: "not switching to X (0 min / score 0.0)" said nothing
        bool nothingLeft = newKnown && newScore <= 0;
        if (!nothingLeft && (strncmp(keptPass, status.modeminfo.satellite, sizeof(keptPass) - 1) != 0 || millis() - lastSkipLog > 10 * 60 * 1000))
        {
          strncpy(keptPass, status.modeminfo.satellite, sizeof(keptPass) - 1);
          lastSkipLog = millis();
          char more[40] = "";
          if (notLogged)
            snprintf(more, sizeof(more), "; %u more turned down before", (unsigned)notLogged);
          notLogged = 0;
          if (newKnown)
            Log::consoleAsync(PSTR("Keeping %s (az %.0f, el %.0f, %d min / score %.1f left this pass); not switching to %s (az %.0f, el %.0f, %d min / score %.1f, %.1f of it lost by waiting)%s"),
                              status.modeminfo.satellite, status.tle.dSatAZ, status.tle.dSatEL, curLeft, curScore, newLabel, naz, nel, newLeft, newScore, newGain, more);
          else
            Log::consoleAsync(PSTR("Keeping %s (az %.0f, el %.0f, %d min / score %.1f left this pass); not switching to %s (no orbit data)%s"),
                              status.modeminfo.satellite, status.tle.dSatAZ, status.tle.dSatEL, curLeft, curScore, newLabel, more);
        }
        else
          notLogged++;
        return;
      }
    }
    if (!sameName || otherSameName)
      forgetRejected(newSat);   // this satellite is being taken now (a repeat of the current one keeps a turned-down namesake)

    // The server repeats the assignment every minute, usually unchanged. Reconfiguring the radio each time
    // stops reception for a moment and resets the Doppler tracking, so skip an identical config while the
    // radio is listening. A changed satellite, modem setting or orbit data changes the payload.
    // The orbit data (tle/tlx) is left out of the hash: the server sends a fresh copy of it with some
    // assignments every minute (e.g. Surv-ET-001), and that alone is no reason to restart the receiver.
    const char* orbitB64 = doc.containsKey("tle") ? doc["tle"].as<const char*>() : (doc.containsKey("tlx") ? doc["tlx"].as<const char*>() : nullptr);
    bool orbitComp = doc.containsKey("tle");
    uint32_t hash = 2166136261u;   // FNV-1a over the assignment without the orbit data
    {
      StaticJsonDocument<768> rest;
      rest.set(doc);
      rest.remove("tle");
      rest.remove("tlx");
      char* restBuf = (char*)scratchBuf;
      size_t n = serializeJson(rest, restBuf, sizeof(scratchBuf));
      for (size_t i = 0; i < n; i++)
        hash = (hash ^ (uint8_t)restBuf[i]) * 16777619u;
      hash = (hash ^ (orbitB64 ? (orbitComp ? 2u : 1u) : 0u)) * 16777619u;   // with / without Doppler compensation
    }
    // Same satellite name and place but other modem settings (Tianqi: another channel of the constellation):
    // keep the current channel while it is giving good packets (a CRC-ok packet in the last 60 s). Moving then
    // threw away a working pass at least once (Tianqi-40 SF9 500 kHz, moved to SF10 125 kHz on its own band and
    // got only CRC errors for 3 min). The server repeats the assignment every minute, so it is taken as soon as
    // the current channel goes quiet.
    if (sameName && !otherSameName && !forceTake && Options::get().horizonMask && status.radio_ready &&
        lastBegineHash != 0 && hash != lastBegineHash && Radio::lastGoodPacketMs != 0 &&
        millis() - Radio::lastGoodPacketMs < 60000)
    {
      lastKeepMs = millis();   // a reset command from the server soon after this is not followed (see the reset command)
      strncpy(lastKeptSat, status.modeminfo.satellite, sizeof(lastKeptSat) - 1);
      snprintf(lastNotTakenSat, sizeof(lastNotTakenSat), "%s, other channel", newSat);
      static uint32_t lastChanLog = 0;
      if (millis() - lastChanLog > 5 * 60 * 1000)
      {
        lastChanLog = millis();
        const char* nm = doc["mode"] | "";
        char cur[40], nw[40];
        if (strcmp(status.modeminfo.modem_mode, "LoRa") == 0)
          snprintf(cur, sizeof(cur), "LoRa SF%u %g kHz @ %.4f MHz", (unsigned)status.modeminfo.sf, status.modeminfo.bw, status.modeminfo.frequency);
        else
          snprintf(cur, sizeof(cur), "%s @ %.4f MHz", status.modeminfo.modem_mode, status.modeminfo.frequency);
        if (strcmp(nm, "LoRa") == 0)
          snprintf(nw, sizeof(nw), "LoRa SF%u %g kHz @ %.4f MHz", (unsigned)(doc["sf"] | 0), (float)(doc["bw"] | 0.0f), (float)(doc["freq"] | 0.0f));
        else
          snprintf(nw, sizeof(nw), "%s @ %.4f MHz", nm, (float)(doc["freq"] | 0.0f));
        Log::consoleAsync(PSTR("Keeping %s on %s (CRC-ok packet %lu s ago); not moving to the assigned %s"),
                          status.modeminfo.satellite, cur, (unsigned long)((millis() - Radio::lastGoodPacketMs) / 1000), nw);
      }
      return;
    }
    if (hash == lastBegineHash && status.radio_ready)
    {
      // same modem settings: take the new orbit data without reconfiguring the radio
      uint8_t newTle[64] = {0};
      size_t outLen = 0;
      if (orbitB64 && strlen(orbitB64) <= 84 &&
          mbedtls_base64_decode(newTle, sizeof(newTle), &outLen, (const unsigned char*)orbitB64, strlen(orbitB64)) == 0 &&
          outLen <= sizeof(status.modeminfo.tle) &&
          memcmp(newTle, status.modeminfo.tle, sizeof(status.modeminfo.tle)) != 0)
      {
        memcpy(status.modeminfo.tle, newTle, sizeof(status.modeminfo.tle));
        Log::debug(PSTR("New orbit data for %s, radio not reconfigured"), status.modeminfo.satellite);
      }
      else
        Log::debug(PSTR("Same modem config for %s, radio not reconfigured"), status.modeminfo.satellite);
      return;
    }
 
    // Acquire mutex to protect radio configuration from race conditions
    if (xSemaphoreTake(radioConfigMutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Log::consoleAsync(PSTR("ERROR: Could not acquire radio config mutex"));
      return;
    }

    // disable interrup to avoid allocating received packet to the wrong satellite.
    radio.clearPacketReceivedAction();
    radio.disableInterrupt();

    ModemInfo &m = status.modeminfo;
    const char* mode = doc["mode"].as<const char*>();
    strncpy(m.modem_mode, mode ? mode : "", sizeof(m.modem_mode) - 1);
    m.modem_mode[sizeof(m.modem_mode) - 1] = '\0';
    strcpy(m.satellite, doc["sat"].as<const char*>());
    m.NORAD = doc["NORAD"];

  
    if (strcmp(mode, "LoRa") == 0)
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
     // sat tle
    if ((doc.containsKey("tle") && doc["tle"].is<const char*>()) || (doc.containsKey("tlx") && doc["tlx"].is<const char*>())) {
    
    const char* base64Tle = nullptr;

    status.tle.freqDoppler = 0;
    if (doc.containsKey("tle")) { 
        base64Tle = doc["tle"].as<const char*>();
        status.tle.freqComp = true;
    } else {
        base64Tle = doc["tlx"].as<const char*>();
        status.tle.freqComp = false;
     }

    size_t inputLen = strlen(base64Tle);
    size_t outputLen = 0;
    size_t maxTleSize = 64;

    // Calculate the maximum possible decoded length.
    // Base64 expands roughly 4 bytes into 3.
    size_t maxDecodedLength = (inputLen * 3 + 3) / 4;

    if(maxDecodedLength > maxTleSize){
 //     Serial.println("Error: Decoded TLE too large for buffer.");
      // do not leave the radio config mutex taken and the interrupt disabled, or every later assignment fails
      Log::consoleAsync(PSTR("ERROR: orbit data for %s too large, ignoring it"), m.satellite);
      m.tle[0] = 0;
      status.tle.freqDoppler = 0;
      status.tle.new_freqDoppler = 0;
      status.tle.freqComp = false;
      radio.begin();
      radio.enableInterrupt();
      lastBegineHash = 0;
      xSemaphoreGive(radioConfigMutex);
      return;
    }

    int ret = mbedtls_base64_decode(m.tle, maxTleSize, &outputLen, (const unsigned char*)base64Tle, inputLen);

    
    if (ret == 0) {
      // Decoding successful, 'm_tle' now contains the decoded data, and 'outputLen' is the length.
     // Serial.print("Base64 decoded. Length: ");
     // Serial.println(outputLen);

      // start from this satellite's own Doppler: the previous satellite's value must not carry over
      // (tle() leaves it untouched while the new satellite is still below the horizon)
      status.tle.freqDoppler = 0;
      status.tle.new_freqDoppler = 0;
      radio.tle(false);   // only the Doppler correction: radio.begin() below configures the radio once
      if (status.tle.freqComp && status.tle.dSatEL <= 0 && status.tle.dopplerCalc != 0)
        status.tle.freqDoppler = status.tle.dopplerCalc;   // not risen yet: wait on the frequency it will rise at

      //If you want to print the decoded data for debugging purposes:
    
      /*
      Serial.print("Decoded TLE: ");
      for (size_t i = 0; i < outputLen; i++) {
        Serial.print(m.tle[i], HEX); // Print in hexadecimal
        Serial.print(" ");
      }
      Serial.println();
     */
    } else {
     // Serial.print("Base64 decode error: ");
     // Serial.println(ret);
    }
  } else {
   // Serial.println("Error: 'tle' key not found or not a string.");
    m.tle[0]= 0;
    status.tle.freqDoppler = 0;
    status.tle.new_freqDoppler = 0;
    status.tle.freqComp = false; 
  }

  Radio::lastGoodPacketMs = 0;   // packets so far were with the old settings
  radio.begin();
  lastBegineHash = status.radio_ready ? hash : 0;   // remember only a config the radio accepted
  if (status.radio_ready && originalKept)
    saveAssignment(original, length);
  
  radio.enableInterrupt();
  
  // Release mutex after radio configuration is complete
  xSemaphoreGive(radioConfigMutex);
//    radio.currentRssi();
    result = 0;
  }

  // Remote_Begin_Lora [437.7,125.0,11,8,18,11,120,8,0], Remote_Begin_FSK [433.5,100.0,10.0,250.0,10,100,16,0,0], freq 437.5
  bool beginLora = !strcmp(command, commandBeginLora);
  bool beginFsk = !strcmp(command, commandBeginFSK);
  bool setFreq = !strcmp(command, commandFreq);
  if (beginLora || beginFsk || setFreq)
  {
    // same protection as "begine": no packet handling while the radio is reconfigured
    if (xSemaphoreTake(radioConfigMutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
      Log::consoleAsync(PSTR("ERROR: Could not acquire radio config mutex"));
      return;
    }
    lastBegineHash = 0;   // the radio config changes outside the "begine" assignment
    if (beginLora)
      result = radio.remote_begin_lora((char *)payload, length);
    else if (beginFsk)
      result = radio.remote_begin_fsk((char *)payload, length);
    else
      result = radio.remote_freq((char *)payload, length);
    xSemaphoreGive(radioConfigMutex);
  }



  // Remote_Satellite_Name [\"FossaSat-3\" , 46494 ]
  if (!strcmp(command, commandSat))
  {
    remoteSatCmnd((char *)payload, length);
    result = 0;
  }

  // Satellite_Filter [1,0,51]   (lenght,position,byte1,byte2,byte3,byte4)
  if (!strcmp(command, commandSatFilter))
  {
    remoteSatFilter((char *)payload, length);
    result = 0;
  }

  // Send station to lightsleep (siesta) x seconds
  if (!strcmp(command, commandGoToSiesta))
  {
    if (length < 1)
      return;
    remoteGoToSiesta((char *)payload, length);
    result = 0;
  }

 // Send station to deepsleep x seconds
  if (!strcmp(command, commandGoToSleep))
  {
    if (length < 1)
      return;
    remoteGoToSleep((char *)payload, length);
    result = 0;
  }

  // Set frequency offset
  if (!strcmp(command, commandSetFreqOffset))
  {
    if (length < 1)
      return;
    result = radio.remoteSetFreqOffset((char *)payload, length);
    lastBegineHash = 0;   // the next assignment applies the new offset even if it is unchanged
  
  }

  if (!strcmp(command, commandSetAdvParameters))
  {
    char buff[length + 1];
    memcpy(buff, payload, length);
    buff[length] = '\0';
    Log::debug(PSTR("%s"), buff);
    ConfigManager::getInstance().setAvancedConfig(buff);
    result = 0;
  }

  
  if (!strcmp(command, commandSetPosParameters))
  {
   
    manageSetPosParameters((char *)payload, length);
    return; // no ack

  }

  if (!strcmp(command, commandSetName))
  {
   
    manageSetName((char *)payload, length);
    return; // no ack
  }


  if (!strcmp(command, commandGetAdvParameters))
  {
    sendAdvParameters();
    result = 0;
    return;
  }



  if (!global && !replaying)
    publish(buildTopic(statTopic, command).c_str(), (uint8_t *)&result, 2U, false);
}


void MQTT_Client::manageSetPosParameters(char *payload, size_t payload_len)
{
  StaticJsonDocument<96> doc;
  deserializeJson(doc, payload, payload_len);
  if (doc.size()==1) {
    status.tle.tgsALT = doc[0];
    Log::debug(PSTR("Alt received= %.1f "),status.tle.tgsALT );
  }

  if (doc.size()==3) {
  
    float receivedLat = doc[0];
    float receivedLon = doc[1];
    status.tle.tgsALT = doc[2];
    //char buff[length + 1];
    //memcpy(buff, payload, length);
    //buff[length] = '\0';
    //Log::debug(PSTR("%s"), buff);
    float currentLat   = ConfigManager::getInstance().getLatitude();  // Latitude (Breitengrad): N -> +, S -> -
    float currentLon   = ConfigManager::getInstance().getLongitude(); ;  // Longitude (Längengrad): E -> +, W -> -
    Log::debug(PSTR("Lat received= %.3f Lat local= %.3f"),receivedLat,currentLat );
    Log::debug(PSTR("Lon received= %.3f Lon local= %.3f"),receivedLon,currentLon );
    Log::debug(PSTR("Alt received= %.1f "),status.tle.tgsALT );
    if (receivedLat != currentLat) {
          Log::debug(PSTR("Lat received= %.3f Lat local= %.3f"),receivedLat,currentLat );
          char buff[10];
          sprintf(buff, "%.3f", receivedLat);
          Log::debug(PSTR("%s"), buff);
          ConfigManager::getInstance().setLat(buff);
        }

    if (receivedLon != currentLon) {
          Log::debug(PSTR("Lat received= %.3f Lat local= %.3f"),receivedLon,currentLon );
          char buff[10];
          sprintf(buff, "%.3f", receivedLon);
          Log::debug(PSTR("%s"), buff);
          ConfigManager::getInstance().setLon(buff);
        } 
  }

}



void MQTT_Client::manageSetName(char *payload, size_t payload_len)
{
  StaticJsonDocument<128> doc;
  DeserializationError error = deserializeJson(doc, payload, payload_len);

  if (error) {
    Log::error(PSTR("deserializeJson() failed: %s"), error.c_str());
    return;
  }

  if (doc.is<JsonArray>() && doc.size() == 2) {
    const char* received_mac_temp = doc[0].as<const char*>();
    const char* new_name_temp = doc[1].as<const char*>();

    if (received_mac_temp && new_name_temp) {
      char received_mac[13]; 
      char new_name[32];     

      strcpy(received_mac, received_mac_temp);
      strcpy(new_name, new_name_temp);

      uint64_t chipId = ESP.getEfuseMac();
      char clientId[13];
      sprintf(clientId, "%04X%08X", (uint16_t)(chipId >> 32), (uint32_t)chipId);

      if (strcmp(received_mac, clientId) == 0) {

        Log::debug(PSTR("Renaming to %s"), new_name);
        ConfigManager::getInstance().setName(new_name);
      } else {
        Log::debug(PSTR("MAC don't match"));

      }
    } else {
      Log::debug(PSTR("Invalid values"));

    }
  } else {
    Log::debug(PSTR("Invalid format"));
  }
    
}





void MQTT_Client::manageSatPosOled(char *payload, size_t payload_len)
{
  StaticJsonDocument<64> doc;
  deserializeJson(doc, payload, payload_len);
  status.satPos[0] = doc[0];
  status.satPos[1] = doc[1];
}

void MQTT_Client::remoteSatCmnd(char *payload, size_t payload_len)
{
  StaticJsonDocument<256> doc;
  deserializeJson(doc, payload, payload_len);
  strcpy(status.modeminfo.satellite, doc[0]);
  uint32_t NORAD = doc[1];
  status.modeminfo.NORAD = NORAD;

  Log::debug(PSTR("Listening Satellite: %s NORAD: %u"), status.modeminfo.satellite, NORAD);
}

void MQTT_Client::remoteSatFilter(char *payload, size_t payload_len)
{
  StaticJsonDocument<256> doc;
  deserializeJson(doc, payload, payload_len);
  uint8_t filter_size = doc.size();

  status.modeminfo.filter[0] = doc[0];
  status.modeminfo.filter[1] = doc[1];

  Log::debug(PSTR("Set Sat Filter Size %d"), status.modeminfo.filter[0]);
  Log::debug(PSTR("Set Sat Filter POS  %d"), status.modeminfo.filter[1]);
  Log::debug(PSTR("-> "));
  for (uint8_t filter_pos = 2; filter_pos < filter_size; filter_pos++)
  {
    status.modeminfo.filter[filter_pos] = doc[filter_pos];
    Log::debug(PSTR(" 0x%x  ,"), status.modeminfo.filter[filter_pos]);
  }
  Log::debug(PSTR("Sat packets Filter enabled"));
}

void MQTT_Client::remoteGoToSleep(char *payload, size_t payload_len)
{
  Radio &radio = Radio::getInstance();
  StaticJsonDocument<64> doc;
  deserializeJson(doc, payload, payload_len);

  uint32_t sleep_seconds = doc[0];                        // max 
  //uint8_t  int_pin = doc [1];   // 99 no int pin

  Log::debug(PSTR("deep_sleep_enter"));
  esp_sleep_enable_timer_wakeup( 1000000ULL * sleep_seconds); // using ULL  Unsigned Long long
  //esp_sleep_enable_ext0_wakeup(int_pin,0);
  delay(100);
  Serial.flush();
  WiFi.disconnect(true);
  delay(100);
  //  TODO: apagar OLED
  radio.moduleSleep();
  esp_deep_sleep_start();
  delay(1000);   // shouldn't arrive here

}


void MQTT_Client::remoteGoToSiesta(char *payload, size_t payload_len)
{
  StaticJsonDocument<64> doc;
  deserializeJson(doc, payload, payload_len);

  uint32_t sleep_seconds = doc[0];                        // max 
  //uint8_t  int_pin = doc [1];   // 99 no int pin

  Log::debug(PSTR("light_sleep_enter"));
  esp_sleep_enable_timer_wakeup( 1000000ULL * sleep_seconds); // using ULL  Unsigned Long long
  //esp_sleep_enable_ext0_wakeup(int_pin,0);
  delay(100);
  Serial.flush();
  WiFi.disconnect(true);
  delay(100);
  int ret = esp_light_sleep_start();
  WiFi.disconnect(false);
  Log::debug(PSTR("light_sleep: %d\n"), ret);
  // for stations with sleep disable OLED
  //displayTurnOff();
  delay(500);
  esp_sleep_wakeup_cause_t wakeup_reason;
  wakeup_reason = esp_sleep_get_wakeup_cause();

  switch (wakeup_reason)
  {
  case ESP_SLEEP_WAKEUP_EXT0:
    Log::debug(PSTR("Wakeup caused by external signal using RTC_IO"));
    break;
  case ESP_SLEEP_WAKEUP_EXT1:
    Log::debug(PSTR("Wakeup caused by external signal using RTC_CNTL"));
    break;
  case ESP_SLEEP_WAKEUP_TIMER:
    Log::debug(PSTR("Wakeup caused by timer"));
    break;
  case ESP_SLEEP_WAKEUP_TOUCHPAD:
    Log::debug(PSTR("Wakeup caused by touchpad"));
    break;
  case ESP_SLEEP_WAKEUP_ULP:
    Log::debug(PSTR("Wakeup caused by ULP program"));
    break;
  default:
    Log::debug(PSTR("Wakeup was not caused by deep sleep: %d\n"), wakeup_reason);
    break;
  }
}





// Helper class to use as a callback
void manageMQTTDataCallback(char *topic, uint8_t *payload, unsigned int length)
{
  Log::debugAsync(PSTR("Received MQTT message: %s : %.*s"), topic, length, payload);
  MQTT_Client::getInstance().manageMQTTData(topic, payload, length);
}

void MQTT_Client::begin()
{
  static bool wifiEventRegistered = false;
  if (!wifiEventRegistered)
  {
    wifiEventRegistered = true;
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
      lastWifiDiscReason = info.wifi_sta_disconnected.reason;
      wifiDroppedSinceConnect = true;
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }
  ConfigManager &configManager = ConfigManager::getInstance();
  setServer(configManager.getMqttServer(), configManager.getMqttPort());
  // keep-alive 60 s instead of 15 s: a web page sent to a slow browser can hold the main loop for 10-25 s,
  // and with 15 s (the server closes after about 22 s of silence) the MQTT connection was lost
  setKeepAlive(60);
  setCallback(manageMQTTDataCallback);
}



int MQTT_Client::voltage() {
#if CONFIG_IDF_TARGET_ESP32S3
  // GPIO36 is not an ADC pin on the ESP32-S3 (on Heltec V3 boards it switches Vext): the reading always failed
  // and gave 0. The server expects a raw ADC value here, so 0 is sent without reading.
  return 0;
#endif
  int medianVoltage;
  int length = 21;
  int voltages[22];
  
  for (int i = 0; i < 21; i++)
  {
    voltages[i] = analogRead(36); 
    }
  
  //    BubbleSortAsc   from https://www.luisllamas.es/arduino-bubble-sort/
   int i, j, flag = 1;
   int temp;
   for (i = 1; (i <= length) && flag; i++)
   {
      flag = 0;
      for (j = 0; j < (length - 1); j++)
      {
         if (voltages[j + 1] < voltages[j])
         {
            temp = voltages[j];
            voltages[j] = voltages[j + 1];
            voltages[j + 1] = temp;
            flag = 1;
         }
      }
   }
  medianVoltage = voltages[10];
  return medianVoltage;
}


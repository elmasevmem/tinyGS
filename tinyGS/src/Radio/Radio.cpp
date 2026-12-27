/*
  Radio.cpp - Class to handle radio communications
  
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

#include "Radio.h"
#include "ArduinoJson.h"
#if ARDUINOJSON_USE_LONG_LONG == 0 && !PLATFORMIO
#error "Using Arduino IDE is not recommended, please follow this guide https://github.com/G4lile0/tinyGS/wiki/Arduino-IDE or /ArduinoJson/src/ArduinoJson/Configuration.hpp and amend to #define ARDUINOJSON_USE_LONG_LONG 1 around line 68"
#endif
#include <base64.h>
#include "../Logger/Logger.h"
#include <AioP13.h>
//@estbhan
//04/08/2023
#include "../BitCode/BitCode.h"
#include "../BitCode/ax100_mode5.h"
#include "../Stats/Stats.h"
#include "../Stats/PacketLog.h"
#include "../Options/Options.h"

#define CHECK_ERROR(errCode) { int16_t _e = (errCode); if (_e != RADIOLIB_ERR_NONE) { Log::console(PSTR("Radio failed, code %d (Radio.cpp:%d, %s %s @ %.4f MHz)\n Check that the configuration is valid for your board"), _e, __LINE__, status.modeminfo.satellite, status.modeminfo.modem_mode, status.modeminfo.frequency); status.radio_error=_e; return _e; } }

bool received = false;
bool eInterrupt = true;
bool noisyInterrupt = false;

bool allow_decode=true;

// CRC-32C (Castagnoli: poly 1EDC6F41, init and final xor FFFFFFFF, reflected), the CRC AX.100 Mode 5 frames
// carry at the end of the payload. From the upstream beta branch (work of Stefan/OE6ISP).
static uint32_t crc32c(const uint8_t *data, size_t len)
{
  uint32_t crc = 0xFFFFFFFF;
  while (len--)
  {
    crc ^= *data++;
    for (int i = 0; i < 8; i++)
      crc = (crc & 1) ? (crc >> 1) ^ 0x82F63B78 : crc >> 1;
  }
  return ~crc;
}

Radio::Radio()
#if CONFIG_IDF_TARGET_ESP32S3
  : spi(HSPI)
#elif CONFIG_IDF_TARGET_ESP32C3
  : spi(SPI)  
#else
  : spi(VSPI)
#endif
{
}

void Radio::init()
{
  Power& power = Power::getInstance();
  power.checkAXP();                                       // check and setup AXP192 and AXP2101 power controller
  applyFreqOffset();                                      // local value from Station options until the server sends one
  Log::console(PSTR("[SX12xx] Initializing ... "));
  board_t board;
  if (!ConfigManager::getInstance().getBoardConfig(board))
    return;

#if CONFIG_IDF_TARGET_ESP32S3
  if (ConfigManager::getInstance().getBoard() == LIGHTTRACKER_PLUS_V1) {   // LightTracker Plus: E22-400M30S is powered through GPIO21
    Log::console(PSTR("[SX1268] Enable radio VCC (GPIO21)... "));
    pinMode(21, OUTPUT);
    digitalWrite(21, HIGH);
    delay(100);
  }
#endif

  spi.begin(board.L_SCK, board.L_MISO, board.L_MOSI, board.L_NSS);

 switch (board.L_radio) {
    case RADIO_SX1278:
      radioHal = new RadioHal<SX1278>(new Module(board.L_NSS, board.L_DI00, board.L_RST, board.L_DI01, spi, SPISettings(2000000, MSBFIRST, SPI_MODE0)));
      moduleNameString="SX1278";
      break;
    case RADIO_SX1276:
      #if CONFIG_IDF_TARGET_ESP32                                    // Heltec Lora 32 V3 patch to enable TCXO
        if (ConfigManager::getInstance().getBoard()== LILYGO_T3_V1_6_1_HF_TCXO ) { 
          Log::console(PSTR("[SX1276] Enable TCXO 33... "));
          pinMode (33, OUTPUT); 
          digitalWrite(33, HIGH);
          delay(50);
        }
      #endif
      radioHal = new RadioHal<SX1276>(new Module(board.L_NSS, board.L_DI00, board.L_RST, board.L_DI01, spi, SPISettings(2000000, MSBFIRST, SPI_MODE0)));
      moduleNameString="SX1276";
      break;
    case RADIO_SX1268:
      radioHal = new RadioHal<SX1268>(new Module(board.L_NSS, board.L_DI01, board.L_RST, board.L_BUSSY, spi, SPISettings(2000000, MSBFIRST, SPI_MODE0)));
      moduleNameString="SX1268";
      break;
    case RADIO_SX1262:
      radioHal = new RadioHal<SX1262>(new Module(board.L_NSS, board.L_DI01, board.L_RST, board.L_BUSSY, spi, SPISettings(2000000, MSBFIRST, SPI_MODE0)));
      moduleNameString="SX1262";
      break;
    case RADIO_SX1280:
      radioHal = new RadioHal<SX1280>(new Module(board.L_NSS, board.L_DI01, board.L_RST, board.L_BUSSY, spi, SPISettings(2000000, MSBFIRST, SPI_MODE0)));
      moduleNameString="SX1280";
      break;
    case RADIO_LR1121:
      radioHal = new RadioHal<LR1121>(new Module(board.L_NSS, board.L_DI01, board.L_RST, board.L_BUSSY, spi, SPISettings(2000000, MSBFIRST, SPI_MODE0)));
      moduleNameString="LR1121";
      break;

     default:
      radioHal = new RadioHal<SX1268>(new Module(board.L_NSS, board.L_DI01, board.L_RST, board.L_BUSSY, spi, SPISettings(2000000, MSBFIRST, SPI_MODE0)));
      moduleNameString="default SX1268";
  }

  

  begin();

if (board.L_radio == RADIO_LR1121)
{


    rfswitch_pins[0] = RADIOLIB_LR11X0_DIO5;
    rfswitch_pins[1] = RADIOLIB_LR11X0_DIO6;
    rfswitch_pins[2] = RADIOLIB_LR11X0_DIO7;
    rfswitch_pins[3] = RADIOLIB_NC;
    rfswitch_pins[4] = RADIOLIB_NC;

    rfswitch_table[0] = {LR11x0::MODE_STBY,  {LOW,  LOW,  LOW }};
    rfswitch_table[1] = {LR11x0::MODE_RX,    {LOW,  HIGH, LOW }};
    rfswitch_table[2] = {LR11x0::MODE_TX,    {HIGH, HIGH, LOW }};
    rfswitch_table[3] = {LR11x0::MODE_TX_HP, {HIGH, LOW,  LOW }};
    rfswitch_table[4] = {LR11x0::MODE_TX_HF, {LOW,  LOW,  LOW }};
    rfswitch_table[5] = {LR11x0::MODE_GNSS,  {LOW,  LOW,  HIGH}};
    rfswitch_table[6] = {LR11x0::MODE_WIFI,  {LOW,  LOW,  LOW }};
    rfswitch_table[7] = END_OF_MODE_TABLE;



    radioHal->setRfSwitchTable(rfswitch_pins, rfswitch_table);
    Log::debug(PSTR("setRfSwitchTable(LR1121 DIO5/DIO6/DIO7)"));
}
else if (board.RX_EN != UNUSED && board.TX_EN != UNUSED)
{
    rfswitch_pins[0] = board.RX_EN;
    rfswitch_pins[1] = board.TX_EN;
    rfswitch_pins[2] = RADIOLIB_NC;
    rfswitch_pins[3] = RADIOLIB_NC;
    rfswitch_pins[4] = RADIOLIB_NC;

    rfswitch_table[0] = {Module::MODE_IDLE, {LOW,  LOW }};
    rfswitch_table[1] = {Module::MODE_RX,   {HIGH, LOW }};
    rfswitch_table[2] = {Module::MODE_TX,   {LOW,  HIGH}};
    rfswitch_table[3] = END_OF_MODE_TABLE;

    radioHal->setRfSwitchTable(rfswitch_pins, rfswitch_table);
    Log::debug(PSTR("setRfSwitchTable(RxEn->GPIO-%d, TxEn->GPIO-%d)"), board.RX_EN, board.TX_EN);
}



}

bool Radio::positionNow(const uint8_t* tle, double& az, double& el)
{
  time_t now = time(NULL);
  if (now < 1600000000 || tle[0] == 0)
    return false;
  ConfigManager& cm = ConfigManager::getInstance();
  P13Observer qth("tinyGS", cm.getLatitude(), cm.getLongitude(), status.tle.tgsALT);
  P13Satellite_tGS sat(tle);
  struct tm g;
  gmtime_r(&now, &g);
  P13DateTime dt(g.tm_year + 1900, g.tm_mon + 1, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec);
  sat.predict(dt);
  sat.elaz(qth, el, az);
  return true;
}

int Radio::minutesInView(const uint8_t* tle, int maxMinutes, float* score, int16_t (*path)[2], int* pathLen,
                         int startMinute, int* endMinute, bool fsk)
{
  if (score) *score = 0;
  if (pathLen) *pathLen = 0;
  if (endMinute) *endMinute = 0;
  time_t now = time(NULL);
  if (now < 1600000000 || tle[0] == 0)
    return 0;
  ConfigManager& cm = ConfigManager::getInstance();
  P13Observer qth("tinyGS", cm.getLatitude(), cm.getLongitude(), status.tle.tgsALT);
  P13Satellite_tGS sat(tle);
  struct tm g;
  gmtime_r(&now, &g);
  P13DateTime dt(g.tm_year + 1900, g.tm_mon + 1, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec);
  // Minutes in the open sky during this pass, within the next maxMinutes: a satellite low in a blocked
  // direction now that climbs into the open sky later in the same pass counts too. The pass must start
  // within 3 minutes; the count stops when the satellite sets.
  int minutes = 0;
  bool up = false;
  int endAny = 0;   // after the last minute up in any direction with a weight above 0 (when no open minute is left)
  for (int k = 0; k <= maxMinutes; k++) {
    double el, az;
    sat.predict(dt);
    sat.elaz(qth, el, az);
    if (el > 0) up = true;
    else if (up || k >= 3) break;
    float w = Options::skyWeight(az, el);
    if (fsk && el < Options::get().fskMinEl) w = 0;   // few FSK packets low in the sky come in whole
    // the end of the pass is the end of its open sky (weight 50 % or more): a satellite that goes on behind the
    // building in a low weight direction is not worth staying for
    if (endMinute && el > 0 && w >= 0.5f) *endMinute = k + 1;
    if (el > 0 && w > 0) endAny = k + 1;
    if (k < startMinute) { dt.add(60.0 / 86400.0); continue; }
    if (w >= 0.5f) minutes++;
    if (score) *score += (1.0f + (float)(el < 60 ? el : 60) / 30.0f) * w;
    if (path && pathLen && el > 0) { path[*pathLen][0] = (int16_t)lround(az); path[*pathLen][1] = (int16_t)lround(el); (*pathLen)++; }
    dt.add(60.0 / 86400.0);
  }
  if (endMinute && *endMinute == 0) *endMinute = endAny;
  return minutes;
}

// Doppler retune threshold and recompute period: finer for FSK satellites when "Fine Doppler tracking" is on.
// The server can still set larger defaults (freqTol, refresh); the smaller value is used.
static bool fineDoppler()
{
  return Options::fineFskDoppler() && strcmp(status.modeminfo.modem_mode, "FSK") == 0;
}

float Radio::dopplerTolerance()
{
  float tol = status.tle.freqTol;
  if (fineDoppler() && tol > 300) tol = 300;
  return tol;
}

uint32_t Radio::tleRefreshMs()
{
  uint32_t ms = status.tle.refresh;
  if (fineDoppler() && ms > 1000) ms = 1000;
  return ms;
}

bool Radio::frequencyAllowed(float mhz, float* minMhz, float* maxMhz)
{
  board_t board;
  float lo = 0, hi = 100000;
  if (ConfigManager::getInstance().getBoardConfig(board))
  {
    switch (board.L_radio)
    {
      case RADIO_SX1278: lo = 137; hi = 525;  break;
      case RADIO_SX1276: lo = 137; hi = 1020; break;
      case RADIO_SX1268: lo = 410; hi = 810;  break;
      case RADIO_SX1262: lo = 150; hi = 960;  break;
      case RADIO_SX1280: lo = 2400; hi = 2500; break;
      default: break;   // e.g. LR1121: no limit here, as before
    }
#if CONFIG_IDF_TARGET_ESP32S3
    if (ConfigManager::getInstance().getBoard() == LIGHTTRACKER_PLUS_V1) { lo = 410; hi = 493; }
#endif
  }
  if (minMhz) *minMhz = lo;
  if (maxMhz) *maxMhz = hi;
  return mhz >= lo && mhz <= hi;
}

bool Radio::checkFrequency(float mhz, const char* satellite)
{
  float lo, hi;
  if (frequencyAllowed(mhz, &lo, &hi))
    return true;
  Log::consoleAsync(PSTR("Ignoring %s @ %.4f MHz: this board only tunes %.0f-%.0f MHz. Still listening to %s."),
                    (satellite && satellite[0]) ? satellite : "request", mhz, lo, hi, status.modeminfo.satellite);
  return false;
}

// set while the Doppler tracking retunes the radio (setFrequency() runs begin()): no "Starting to listen" line
static bool dopplerRetuning = false;

int16_t Radio::begin()
{
  status.radio_ready = false;
  board_t board;
  if (!ConfigManager::getInstance().getBoardConfig(board))
    return -1;
  
  ModemInfo &m = status.modeminfo;
  // last safety net: never send a frequency the module rejects (the radio would stay unconfigured)
  if (m.frequency != 0 && !frequencyAllowed(m.frequency))
  {
    Log::console(PSTR("Radio not configured: %.4f MHz (%s) is outside the range of this board"), m.frequency, m.satellite);
    status.radio_error = RADIOLIB_ERR_INVALID_FREQUENCY;
    return RADIOLIB_ERR_INVALID_FREQUENCY;
  }
  if (strcmp(m.modem_mode, "LoRa") == 0)
  {
    if (m.frequency != 0) 
    {
      CHECK_ERROR(radioHal->begin((status.modeminfo.frequency * 1000000 + (status.modeminfo.freqOffset +  status.tle.freqDoppler)) / 1000000, m.bw, m.sf, m.cr, m.sw, m.power, m.preambleLength, m.gain, board.L_TCXO_V));
      if (m.fldro == 2)
        radioHal->autoLDRO();
      else
        radioHal->forceLDRO(m.fldro);
      radioHal->setCRC(m.crc ? 2 : 0);
      radioHal->invertIQ(m.iIQ);

      if (m.len==0) {
       CHECK_ERROR(radioHal->explicitHeader());}
      else  {
       CHECK_ERROR(radioHal->implicitHeader(m.len));}
      
    } 
    else 
    {
        CHECK_ERROR(radioHal->begin());
    }
  }
  else
  {
    float rxBw = Options::fskRxBw(m.satellite, m.bw);   // wider for some satellites (Station options)
    int shift = Options::fskShift(m.satellite);         // and moved in frequency (only here: not LoRa, not foff)
    if ((rxBw != m.bw || shift) && !dopplerRetuning)
      Log::console(PSTR("FSK receiver bandwidth %.1f kHz (server: %.1f), frequency %+d Hz (Station options)"), rxBw, m.bw, shift);
    CHECK_ERROR(radioHal->beginFSK((status.modeminfo.frequency * 1000000 + (status.modeminfo.freqOffset +  status.tle.freqDoppler) + shift) / 1000000, m.bitrate, m.freqDev, rxBw, m.power, m.preambleLength, (m.OOK == 255), board.L_TCXO_V));
    CHECK_ERROR(radioHal->setDataShaping(m.OOK));
    CHECK_ERROR(radioHal->setCRC(0));
    if (m.len!=0) CHECK_ERROR(radioHal->fixedPacketLengthMode(m.len));
    CHECK_ERROR(radioHal->setSyncWord(m.fsw, m.swSize));
    CHECK_ERROR(radioHal->setEncoding(m.enc));
    uint16_t seed;
    if (m.enc==2){
      if (board.L_radio==RADIO_SX1268)
      { 
        CHECK_ERROR(radioHal->setWhitening(true,m.whitening_seed));
      }else{
        Log::console(PSTR("The whitening seed could not be configured for your board"));
      }
    }      
  }

  // set the function that will be called
  // when new packet is received
  // attach the ISR to radio interrupt
  radioHal->setPacketReceivedAction(setFlag);
  // start listening for LoRa packets
  //Log::console(PSTR("[%s] Starting to listen to %s"), moduleNameString, m.satellite);
  if (!dopplerRetuning) {   // a Doppler retune is not logged: the count comes at the end of the pass
    char how[24] = "";   // LoRa settings, so that a change of channel shows in the log
    if (strcmp(m.modem_mode, "LoRa") == 0)
      snprintf(how, sizeof(how), " (SF%u %g kHz)", (unsigned)m.sf, m.bw);
    Log::console(PSTR("[%s] Starting to listen to %s @ %s mode @ %.4f MHz%s"), moduleNameString, m.satellite, m.modem_mode,
                 (status.modeminfo.frequency * 1000000 + (status.modeminfo.freqOffset + status.tle.freqDoppler)) / 1000000, how);
  }
  radioHal->setRxBoostedGainMode(true);
  CHECK_ERROR(radioHal->startReceive());
  status.modeminfo.currentRssi = radioHal->getRSSI(false,true);

  status.radio_ready = true;
  return RADIOLIB_ERR_NONE;
}



// Doppler retunes of an FSK pass, logged once at its end: how many, how many waited for a packet coming in
// (setFrequency() reconfigures the radio and would cut it off) and how many could not wait any longer.
// LoRa satellites are retuned rarely and a line for each of their passes would say little.
static char passSat[25] = "";
static uint16_t retunes = 0, waited = 0, forced = 0;
static uint32_t waitSince = 0;

static void logRetunes()
{
  if (retunes) {
    if (forced)
      Log::console(PSTR("Doppler retunes for %s this pass: %u, %u waited for a packet being received (%u of them not to its end)"),
                   passSat, (unsigned)retunes, (unsigned)waited, (unsigned)forced);
    else
      Log::console(PSTR("Doppler retunes for %s this pass: %u, %u waited for a packet being received"),
                   passSat, (unsigned)retunes, (unsigned)waited);
  }
  retunes = waited = forced = 0;
  waitSince = 0;
}

void Radio::tle(bool retune)
{
  // another satellite (of any mode, with or without orbit data): the last one's pass is over
  if (strncmp(passSat, status.modeminfo.satellite, sizeof(passSat) - 1) != 0) {
    logRetunes();
    strncpy(passSat, status.modeminfo.satellite, sizeof(passSat) - 1);
  }

  if (status.modeminfo.tle[0] != 0) {

#define MAP_MAXX 128
#define MAP_MAXY 64

#define MAP_YOFFSET 20
    int i;
    char tmpstring[100];
    // const char *tleName = "ISS (ZARYA)";
    // const char *tlel1   = "1 25544U 98067A   20300.83097691  .00001534
    // 00000-0  35580-4 0  9996"; const char *tlel2   = "2
    // 25544  51.6453  57.0843 0001671  64.9808  73.0513 15.49338189252428";
    // const uint8_t tiny_tle[34] =  { 0x15, 0x01, 0x62, 0x05, 0x4D, 0xB5, 0xED,
    // 0x00, 0x00, 0x04, 0xBB, 0x0E, 0xE8, 0xD3, 0x2C, 0x7D, 0x47, 0x00, 0x00,
    // 0x48, 0x5A, 0x18, 0xE0, 0xEE, 0x1E, 0x14, 0xCD, 0x59, 0xA4, 0x45, 0x1C,
    // 0x00, 0x1A, 0x4F };

    const char *pcMyName = "tinyGS"; // Observer name
    double dMyLAT =
        ConfigManager::getInstance()
            .getLatitude(); // Latitude (Breitengrad): N -> +, S -> -
    double dMyLON = ConfigManager::getInstance().getLongitude();
    ;                                  // Longitude (Längengrad): E -> +, W -> -
    double dMyALT = status.tle.tgsALT; // Altitude ASL (m)

    double dfreqRX = status.modeminfo.frequency; // Nominal downlink frequency
    double dfreqTX = status.modeminfo.frequency; // Nominal uplink frequency

    struct tm *timeinfo;
    time_t currenttime =
        time(NULL); // oe6isp  time(NULL) +(status.tle.refresh/2000);       //
                    // calculate the TLE for now + the half of the refresh time.
    timeinfo = gmtime(&currenttime);

    int iYear = 1900 + timeinfo->tm_year; // Set start year
    int iMonth = 1 + timeinfo->tm_mon;    // Set start month
    int iDay = timeinfo->tm_mday;         // Set start day
    int iHour = timeinfo->tm_hour;        // Set start hour
    int iMinute = timeinfo->tm_min;       // Set start minute
    int iSecond = timeinfo->tm_sec;       // Set start second

    // Expecting the ISS to be at 289,61° elevation and 20,12° azimuth
    // (Gpredict) Result will be 289,74° elevation and 20,44° azimuth...
    // Expecting the sun to be at -60.79° elevation and 0.86° azimuth
    // (https://www.sunearthtools.com/dp/tools/pos_sun.php) Result will be
    // -60.79° elevation and 0.89° azimuth...

    double dSunLAT = 0; // Sun latitude
    double dSunLON = 0; // Sun longitude
    double dSunAZ = 0;  // Sun azimuth
    double dSunEL = 0;  // Sun elevation

    // int          ixQTH    = 0;           // Map pixel coordinate x of QTH
    // int          iyQTH    = 0;           // Map pixel coordinate y of QTH
    int ixSAT = 0; // Map pixel coordinate x of satellite
    int iySAT = 0; // Map pixel coordinate y of satellite
    // int          ixSUN    = 0;           // Map pixel coordinate x of sun
    // int          iySUN    = 0;           // Map pixel coordinate y of sun

    char acBuffer[20]; // Buffer for ASCII time

    int aiSatFP[90]
               [2]; // Array for storing the satellite footprint map coordinates
    int aiSunFP[180]
               [2]; // Array for storing the sunlight footprint map coordinates
    P13Sun Sun;     // Create object for the sun
    P13DateTime MyTime(iYear, iMonth, iDay, iHour, iMinute,
                       iSecond); // Set start time for the prediction
    P13Observer MyQTH(pcMyName, dMyLAT, dMyLON,
                      dMyALT);                    // Set observer coordinates
    P13Satellite_tGS MySAT(status.modeminfo.tle); // Create ISS data from TLE

    // latlon2xy(ixQTH, iyQTH, dMyLAT, dMyLON, MAP_MAXX, MAP_MAXY);      // Get
    // x/y for the pixel map
    // Serial.printf("\r\nPrediction for %s at %s (MAP %dx%d: x = %d,y =
    // %d):\r\n\r\n", MySAT.c_ccSatName, MyQTH.c_ccObsName, MAP_MAXX, MAP_MAXY,
    // ixQTH, iyQTH); Log::debug(PSTR( "Prediction for %s at %s"),
    // MySAT.c_ccSatName, MyQTH.c_ccObsName); Log::debug(PSTR("Prediction for
    // (Lat = %.2f%c, Lon = %.2f%c), Alt = %.1f m ASL):"), dMyLAT, (char)39,
    // dMyLON, (char)39, dMyALT);
    MyTime.ascii(acBuffer); // Get time for prediction as ASCII string
    MySAT.predict(MyTime);  // Predict ISS for specific time
    MySAT.latlon(status.tle.dSatLAT,
                 status.tle.dSatLON); // Get the rectangular coordinates
    MySAT.elaz(MyQTH, status.tle.dSatEL,
               status.tle.dSatAZ); // Get azimut and elevation for MyQTH
    // distance to the station (slant range) and altitude, km; same vectors elaz() uses
    {
      double rx = MySAT.c_vecS[0] - MyQTH.c_vecO[0];
      double ry = MySAT.c_vecS[1] - MyQTH.c_vecO[1];
      double rz = MySAT.c_vecS[2] - MyQTH.c_vecO[2];
      status.tle.dSatRange = sqrt(rx * rx + ry * ry + rz * rz);
      status.tle.dSatALT = sqrt(MySAT.c_vecS[0] * MySAT.c_vecS[0] + MySAT.c_vecS[1] * MySAT.c_vecS[1] +
                                MySAT.c_vecS[2] * MySAT.c_vecS[2]) - 6378.137;
    }

    latlon2xy(ixSAT, iySAT, status.tle.dSatLAT, status.tle.dSatLON, MAP_MAXX,
              MAP_MAXY); // Get x/y for the pixel map
    status.satPos[0] = ixSAT;
    status.satPos[1] = iySAT;

    // Log::debug(PSTR("%s -> Lat: %.4f Lon: %.4f (MAP %dx%d: x = %d,y = %d) Az:
    // %.2f El: %.2f\r\n\r\n"), acBuffer, status.tle.dSatLAT,
    // status.tle.dSatLON, MAP_MAXX, MAP_MAXY, ixSAT, iySAT, status.tle.dSatAZ,
    // status.tle.dSatEL); Log::debug(PSTR( "%s UTC"), acBuffer);
    // Log::debug(PSTR( "Lat: %.2f%c Lon: %.2f%c Az: %.2f%c El: %.2f%c"),
    // status.tle.dSatLAT, (char)39, status.tle.dSatLON, (char)39,
    // status.tle.dSatAZ, (char)39, status.tle.dSatEL, (char)39);
    // Log::debug(PSTR("RX: %.6f MHz, TX: %.6f MHz\r\n\r\n"),
    // MySAT.doppler(dfreqRX, P13_FRX), MySAT.doppler(dfreqTX, P13_FTX));
    // Log::debug(PSTR( "RX: %.5f MHz"), MySAT.doppler(dfreqRX, P13_FRX));

    // Doppler from the orbit data, computed also when the server sends it without compensation ("tlx"), so the
    // packet log can show it next to the measured frequency error; it is applied to the radio only with freqComp
    {
      float previousDoppler = status.tle.dopplerCalc;
      status.tle.dopplerCalc = (MySAT.doppler(dfreqRX, P13_FRX) - dfreqRX) * 1000000;
      static uint32_t lastDopplerMs = 0;
      uint32_t nowMs = millis();
      float rate = 0;
      if (lastDopplerMs != 0 && nowMs - lastDopplerMs >= 200 && nowMs - lastDopplerMs < 10000 && previousDoppler != 0)
        rate = (status.tle.dopplerCalc - previousDoppler) * 1000.0f / (nowMs - lastDopplerMs);
      status.tle.dopplerRate = fabsf(rate) < 1000 ? rate : 0;   // a jump means another satellite, not a rate
      lastDopplerMs = nowMs;
    }

    if (status.tle.freqComp) {

      status.tle.new_freqDoppler = status.tle.dopplerCalc;
      // Log::console(PSTR("[%s] Starting to listen to %s @ %s mode @ %.4f
      // MHz"), moduleNameString,
      // m.satellite,m.modem_mode,(status.modeminfo.frequency * 1000000 +
      // (status.modeminfo.freqOffset +  status.tle.freqDoppler)) / 1000000);

      // Serial.println( status.tle.freqDoppler );
      // sprintf(tmpstring, "TX: %.5f MHz", MySAT.doppler(dfreqTX, P13_FTX));

      // Calcualte ISS footprint
      // Serial.printf("Satellite footprint map coordinates:\n\r");

      // MySAT.footprint(aiSatFP, (sizeof(aiSatFP)/sizeof(int)/2), MAP_MAXX,
      // MAP_MAXY, status.tle.dSatLAT, status.tle.dSatLON);

      // Predict sun
      // Sun.predict(MyTime);                // Predict ISS for specific time
      // Sun.latlon(dSunLAT, dSunLON);       // Get the rectangular coordinates
      // Sun.elaz(MyQTH, dSunEL, dSunAZ);    // Get azimut and elevation for
      // MyQTH

      // latlon2xy(ixSUN, iySUN, dSunLAT, dSunLON, MAP_MAXX, MAP_MAXY);

      // Serial.printf("\r\nSun -> Lat: %.4f Lon: %.4f (MAP %dx%d: x = %d,y =
      // %d) Az: %.2f El: %.2f\r\n\r\n", dSunLAT, dSunLON, MAP_MAXX, MAP_MAXY,
      // ixSUN, iySUN, dSunAZ, dSunEL);

      Log::debugAsync(
          PSTR("Doppler -> New: %.2f Hz Old: %.2f Hz  Dif: %.2f Hz"),
          status.tle.new_freqDoppler, status.tle.freqDoppler,
          abs(status.tle.new_freqDoppler - status.tle.freqDoppler));

      if (status.tle.dSatEL <= 0) logRetunes();
      bool fsk = strcmp(status.modeminfo.modem_mode, "FSK") == 0;

      if (status.tle.dSatEL > 0) // oe6isp
      {
        float tol = dopplerTolerance();
        if (abs(status.tle.new_freqDoppler - status.tle.freqDoppler) > tol) {
          // a packet is being received: retune after it, at the next check (1 s with fine FSK tracking). At most
          // 3 s: the longest packets (255 bytes at 1200 bps) take 1.7 s, and the frequency must not drift on.
          bool busy = retune && radioHal && radioHal->rxInProgress();
          if (busy && !waitSince) {
            waitSince = millis() | 1;
            if (fsk) waited++;
          }
          if (busy && millis() - waitSince < 3000)
            return;
          if (busy && fsk) forced++;
          waitSince = 0;
          //  status.tle.freqDoppler = status.tle.new_freqDoppler;
          status.tle.freqDoppler =
              status.tle.new_freqDoppler - tol; // OE6ISP
          if (retune) {
            if (fsk) retunes++;
            dopplerRetuning = true;
            setFrequency();
            dopplerRetuning = false;
          }
        }
      }
    }
  } else {

    status.tle.freqDoppler = 0;
    status.tle.new_freqDoppler = 0;
  }
}


void Radio::setFlag()
{
  if (received || !eInterrupt)
    noisyInterrupt = true;

  if (!eInterrupt)
    return;

  received = true;
}

void Radio::enableInterrupt()
{ 
  eInterrupt = true;
}

void Radio::disableInterrupt()
{
  eInterrupt = false;
}

void Radio::startRx()
{
  radioHal->setRxBoostedGainMode(true);
  // put module back to listen mode
  radioHal->startReceive();

  // we're rea  dy to receive more packets,
  // enable interrupt service routine
  enableInterrupt();
  }

  void Radio::clearPacketReceivedAction()
  {
    radioHal->clearPacketReceivedAction();
  }

 void Radio::currentRssi()
{
  // get current RSSI
  status.modeminfo.currentRssi = radioHal->getRSSI(false,true);

}

void Radio::setFrequency()
{
  // get current RSSI
  Log::debugAsync(PSTR("Base: %.4f Mhz Offset: %.1f Hz Doppler: %.1f Hz "),status.modeminfo.frequency, status.modeminfo.freqOffset,status.tle.freqDoppler);
  begin();
  //radioHal->setFrequency( (status.modeminfo.frequency * 1000000 + (status.modeminfo.freqOffset +  status.tle.freqDoppler)) / 1000000);
  //Log::debug(PSTR("Base: %.4f Mhz Offset: %.1f Hz Doppler: %.1f Hz --> Modem: %.4f Mhz"),status.modeminfo.frequency, status.modeminfo.freqOffset,status.tle.freqDoppler,(status.modeminfo.frequency * 1000000 + (status.modeminfo.freqOffset +  status.tle.freqDoppler)) / 1000000);
  //Serial.print("base: ");
  //Serial.println( status.modeminfo.frequency ,4 );
  //Serial.print("offset: ");
  //Serial.println( status.modeminfo.freqOffset , 4 );
  //Serial.print("Dopler: " );
  //Serial.println( status.tle.freqDoppler ,4 );
  //Serial.print("modem: ");
  //Serial.println( (status.modeminfo.frequency * 1000000 + (status.modeminfo.freqOffset +  status.tle.freqDoppler)) / 1000000 , 4);


}




int16_t Radio::sendTx(uint8_t *data, size_t length)
{
  if (!ConfigManager::getInstance().getAllowTx())
  {
    Log::error(PSTR("TX disabled by config"));
    return -1;
  }
  disableInterrupt();

  // send data
  int16_t state = 0;

  state = radioHal->transmit(data, length);
  radioHal->setPacketReceivedAction(setFlag); // TODO: Check, is this needed?? include it inside startRX ??
  startRx();

  return state;
}

int16_t Radio::sendTestPacket()
{
  return sendTx((uint8_t *)TEST_STRING, strlen(TEST_STRING));
}

int16_t Radio::moduleSleep()
{
  return radioHal->sleep();
}

static void ledFlash();
uint32_t Radio::lastGoodPacketMs = 0;

// FSK noise level for the estimated SNR: the SX126x gives no SNR in FSK (getSNR() returns the error code -20).
// While no packet comes in, the instantaneous RSSI is read every 2 s and averaged, skipping readings 6 dB or more
// above the average (a packet on the air); a change of mode or receiver bandwidth starts over.
static float fskNoise = 0;              // dBm, 0 = not measured yet
static uint32_t fskNoiseAt = 0;
static float fskNoiseBw = 0;
static uint8_t fskNoiseCount = 0;

void Radio::sampleFskNoise()
{
  if (!status.radio_ready || strcmp(status.modeminfo.modem_mode, "FSK") != 0) return;
  if (fskNoiseAt != 0 && millis() - fskNoiseAt < 2000) return;
  fskNoiseAt = millis() | 1;
  if (status.modeminfo.bw != fskNoiseBw) { fskNoise = 0; fskNoiseCount = 0; fskNoiseBw = status.modeminfo.bw; }
  float r = radioHal->getRSSI(false, true);
  if (r < -160 || r >= 0) return;
  if (fskNoise == 0) fskNoise = r;
  else if (r < fskNoise + 6) fskNoise = fskNoise * 0.9f + r * 0.1f;
  if (fskNoiseCount < 255) fskNoiseCount++;
}

uint8_t Radio::listen()
{
  // check if the flag is set (received interruption)
  if (!received)
  {
    sampleFskNoise();
    return 1;
  }

  // disable the interrupt service routine while
  // processing the data
  disableInterrupt();

  // reset flag
  received = false;

  size_t respLen = 0;
  size_t respLenRaw = 0;
  int16_t state = 0;

  PacketInfo newPacketInfo;
  status.lastPacketInfo.crc_error = false;
  bool crcFailNotReported = false;   // long FSK packet sent without the CRC error mark (Station options)
  bool crcFixed = false;             // one wrong bit corrected (Station options)
  // read received data
  respLen = radioHal->getPacketLength();
  // workaround for radiolib FSX fixed packet definition returning always a size of 255bytes
  if (respLen == 255) respLen = status.modeminfo.len;

 uint8_t* respFrame = new uint8_t[respLen];
 uint8_t* respFrame_raw = new uint8_t[respLen];
 respLenRaw =  respLen;

 state = radioHal->readData(respFrame, respLen);
 memcpy(respFrame_raw, respFrame, respLen);
 
 newPacketInfo.rssi = radioHal->getRSSI();
 newPacketInfo.snr = radioHal->getSNR();
 newPacketInfo.frequencyerror = radioHal->getFrequencyError();
 
  // An interrupt with no new packet leaves the last packet's data and values in the radio. FSK on the SX126x
  // reports no SNR or frequency error (-20 dB, 0 Hz every time) and RSSI in 0.5 dB steps, so a new FSK packet
  // often has the same three values as the one before: the bytes are compared too.
  static uint32_t lastHash = 0;
  static size_t lastLen = 0;
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < respLen; i++)
    hash = (hash ^ respFrame[i]) * 16777619u;
  bool sameBytes = respLen == lastLen && hash == lastHash;
  lastHash = hash;
  lastLen = respLen;
  static float lastRawSnr = 0;          // the radio's own value: the stored one can be the FSK estimate
  bool sameSnr = newPacketInfo.snr == lastRawSnr;
  lastRawSnr = newPacketInfo.snr;
  if (sameBytes &&
      newPacketInfo.rssi == status.lastPacketInfo.rssi &&
      sameSnr &&
      newPacketInfo.frequencyerror == status.lastPacketInfo.frequencyerror)
  {
    Log::consoleAsync(PSTR("Interrupt triggered but no new data available. Check wiring and electrical interferences."));
    delete[] respFrame;
    delete[] respFrame_raw;
    startRx();
    return 4;
  }

  // an interrupt with no packet (0 bytes), e.g. right after the radio is retuned to another satellite: the
  // RSSI/SNR read then are not of a packet (-53 dBm, +4 dB, 0 Hz), so nothing is recorded
  if (state == RADIOLIB_ERR_NONE && respLen == 0)
  {
    Log::consoleAsync(PSTR("[%s] Interrupt without a packet (0 bytes), ignored"), moduleNameString);
    delete[] respFrame;
    delete[] respFrame_raw;
    startRx();
    return 4;
  }

  status.modeminfolastpckt = status.modeminfo;
  if (status.tle.freqDoppler!=0)  status.lastPacketInfo.freqDoppler = status.tle.freqDoppler; else status.lastPacketInfo.freqDoppler =0;

  struct tm *timeinfo;
  time_t currenttime = time(NULL);
  struct timeval tv_rx;
  gettimeofday(&tv_rx, NULL);
  status.lastPacketInfo.unix_time = currenttime;
  status.lastPacketInfo.usec_time = (int64_t)tv_rx.tv_usec + tv_rx.tv_sec * 1000000LL;
  if (currenttime < 0)
  {
    Log::error(PSTR("Failed to obtain time"));
    status.lastPacketInfo.time[0] = '\0';
  }
  else
  {
    // store time of the last packet received:
    timeinfo = localtime(&currenttime);
    char timeBuffer[12];
    snprintf(timeBuffer, sizeof(timeBuffer), "%2d:%02d:%02d", 
             timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
    strncpy(status.lastPacketInfo.time, timeBuffer, sizeof(status.lastPacketInfo.time) - 1);
    status.lastPacketInfo.time[sizeof(status.lastPacketInfo.time) - 1] = '\0';
  }

  // FSK: no SNR from the radio (the error code -20 comes back): estimate it as the packet RSSI minus the noise
  // level measured with the same settings (at least 5 readings, about 10 s of listening)
  bool snrEstimated = false;
  if (strcmp(status.modeminfo.modem_mode, "FSK") == 0 && newPacketInfo.snr == RADIOLIB_ERR_WRONG_MODEM &&
      fskNoise != 0 && fskNoiseCount >= 5 && fskNoiseBw == status.modeminfo.bw)
  {
    newPacketInfo.snr = roundf((newPacketInfo.rssi - fskNoise) * 4) / 4;   // 0.25 dB steps, as LoRa reports it
    if (newPacketInfo.snr == RADIOLIB_ERR_WRONG_MODEM) newPacketInfo.snr += 0.25f;   // never the "no SNR" value
    snrEstimated = true;
  }

  status.lastPacketInfo.rssi = newPacketInfo.rssi;
  status.lastPacketInfo.snr = newPacketInfo.snr;
  status.lastPacketInfo.frequencyerror = newPacketInfo.frequencyerror;

  // where the satellite was (from its orbit data, recomputed every 1-4 s)
  {
    // mode and the frequency listened at (satellite frequency + offset + Doppler), e.g. "LoRa SF9 500 kHz @ 400.4475 MHz"
    char how[64];
    double mhz = (status.modeminfo.frequency * 1000000 + (status.modeminfo.freqOffset + status.tle.freqDoppler)) / 1000000;
    if (strcmp(status.modeminfo.modem_mode, "LoRa") == 0)
      snprintf(how, sizeof(how), "LoRa SF%u %g kHz @ %.4f MHz", (unsigned)status.modeminfo.sf, status.modeminfo.bw, mhz);
    else
      snprintf(how, sizeof(how), "%s %g kbps @ %.4f MHz", status.modeminfo.modem_mode, status.modeminfo.bitrate, mhz);
    // a Tianqi named from its packet may not be the assigned one: the position is the assigned satellite's
    const char* sat = packetSat(respFrame_raw, respLenRaw, state == RADIOLIB_ERR_NONE && !status.lastPacketInfo.crc_error);
    bool other = sat != status.modeminfo.satellite;
    if (status.modeminfo.tle[0] != 0)
      Log::consoleAsync(PSTR("[%s] Satellite: %s (%s), %s%.0f km away, elevation %.1f deg, azimuth %.1f deg, altitude %.0f km"),
                        moduleNameString, sat, how, other ? "assigned Tianqi " : "",
                        status.tle.dSatRange, status.tle.dSatEL, status.tle.dSatAZ, status.tle.dSatALT);
    else
      Log::consoleAsync(PSTR("[%s] Satellite: %s (%s)"), moduleNameString, sat, how);
  }

  // print RSSI (Received Signal Strength Indicator) - use async to avoid blocking
  Log::consoleAsync(PSTR("[%s] RSSI:\t\t%f dBm\n[%s] SNR:\t\t%f dB%s\n[%s] Frequency error:\t%f Hz"),
   moduleNameString, status.lastPacketInfo.rssi, 
   moduleNameString, status.lastPacketInfo.snr, snrEstimated ? " (estimated: RSSI minus the FSK noise level)" : "",
   moduleNameString, status.lastPacketInfo.frequencyerror);

  if (state == RADIOLIB_ERR_NONE && respLen > 0)
  {
    // read optional data - use async logging to avoid blocking
    if (strcmp(status.modeminfo.modem_mode, "LoRa") == 0)
    {
      // the radio drops a LoRa packet with a wrong CRC (CRC error line), so one shown here passed it, if it had one
      int c = radioHal->loraCrcPresent();
      Log::consoleAsync(PSTR("Packet (%u bytes, %s):"), respLen,
                        c == 1 ? "CRC ok" : (c == 0 ? "sent without CRC, not checked" : "CRC ok if it has one"));
    }
    else
      Log::consoleAsync(PSTR("Packet (%u bytes):"), respLen);   // FSK: the CRC check follows (Received / Calculated CRC)
    // uint16_t buffSize = respLen * 2 + 1;
    // if (buffSize > 255)
    //   buffSize = 255;
    // char *byteStr = new char[buffSize];
    // for (int i = 0; i < respLen; i++)
    // {
    //   sprintf(byteStr + i * 2 % (buffSize - 1), "%02x", respFrame[i]);
    //   if (i * 2 % buffSize == buffSize - 3 || i == respLen - 1)
    //     Log::consoleAsync(PSTR("%s"), byteStr); // async logging for hex dump
    // }
    // delete[] byteStr;


    bool packet_logged=false;
    if (allow_decode){
      if (strcmp(status.modeminfo.modem_mode, "FSK") == 0){
      int bytes_sincro=0;
      int frame_error=0;
      if (status.modeminfo.framing==1  //framing=1 -> NRZS -> AX.25 Frame
       || status.modeminfo.framing==3  //framing=3 -> Scrambled(x17x12) -> NRZS -> AX.25                       
         ) 
        {
        Log::consoleAsync(PSTR("Processing AX.25 frame..."));
        // Add Synch Frame Word to the received data 
        for (int i=0;i<sizeof(status.modeminfo.fsw);i++){
          if (status.modeminfo.fsw[i]!=0){bytes_sincro++;}
        }
        size_t buffSize_pck = bytes_sincro + respLen;
        uint8_t *respFrame_fsk = new uint8_t[buffSize_pck];
        for (int i=0;i<bytes_sincro;i++){
          respFrame_fsk[i]=status.modeminfo.fsw[i];
          }
        for (int i = 0; i < respLen; i++)
        {
          respFrame_fsk[bytes_sincro+i]=respFrame[i];
        }
        uint8_t *ax25bin;
        size_t sizeAx25bin=0;
        // at least 12 bytes: "Frame error!" is written over it below when the frame cannot be decoded
        ax25bin=new uint8_t[buffSize_pck < 12 ? 12 : buffSize_pck];
        frame_error=BitCode::nrz2ax25(respFrame_fsk,buffSize_pck,ax25bin,&sizeAx25bin,status.modeminfo.framing);
        delete[] respFrame_fsk; // Clean up respFrame_fsk
        if (frame_error!=0){
          if (sizeAx25bin>=1){
            Log::log_packet(ax25bin,sizeAx25bin);
          }else{
            Log::consoleAsync(PSTR("No data found in packet."));
          }
          packet_logged=true;
          Log::consoleAsync(PSTR("Frame error!"));
          sizeAx25bin=12;
          const char texto[] = "Frame error!";
          for (int i=0;i<(sizeAx25bin);i++){
            ax25bin[i]=(uint8_t)texto[i];
	        }
          
          status.lastPacketInfo.crc_error = true;
        }
        //RAW packet is replaced by the processed packet.
        delete[] respFrame; // Clean up original respFrame before reassignment
        respFrame=ax25bin;
        respLen=sizeAx25bin;
      }

      if (status.modeminfo.framing==2){ //framing=2 -> PN9(Fixed 8 bits shift) de-scrambler
        uint8_t *salida;
        size_t sizeSalida=0;              
        salida=new uint8_t[respLen];
        BitCode::pn9(respFrame,respLen,salida);
        delete[] respFrame; // Clean up original respFrame before reassignment
        respFrame=salida;
      }

      // framing=10 -> AX.100 Mode 5 (GomSpace): Golay coded length, CCSDS randomised RS(255,223) block and a CRC-32C
      // at the end of the payload. The SX126x stops at 255 bytes, so up to 3 missing bytes of a 258 byte frame are
      // filled in by the Reed-Solomon code. From the upstream beta branch (work of Stefan/OE6ISP).
      if (status.modeminfo.framing==10){
        uint8_t *ax100_out = new uint8_t[AX100_M5_MAX_OUT];
        int ax100_len = 0;
        ax100_mode5_info_t ax100_info;
        int ax100_result = ax100_mode5_decode(respFrame, (int)respLen, ax100_out, &ax100_len, &ax100_info);
        if (ax100_result == 0 && ax100_len > 4) {
          uint32_t got = ((uint32_t)ax100_out[ax100_len-4] << 24) | ((uint32_t)ax100_out[ax100_len-3] << 16) |
                         ((uint32_t)ax100_out[ax100_len-2] << 8) | (uint32_t)ax100_out[ax100_len-1];
          uint32_t calc = crc32c(ax100_out, ax100_len - 4);
          Log::consoleAsync(PSTR("AX.100 Mode 5: %d byte frame, %d bit errors fixed in the length, %d byte errors fixed by Reed-Solomon, %d byte payload, CRC-32C %s"),
                            ax100_info.frame_len, ax100_info.golay_errors, ax100_info.rs_errors, ax100_len,
                            got == calc ? "ok" : "wrong");
          delete[] respFrame;
          respFrame = ax100_out;
          respLen = (size_t)ax100_len;
          Log::log_packet(respFrame, respLen);
          packet_logged = true;
          if (got != calc) {
            status.lastPacketInfo.crc_error = true;
            frame_error = 1;
          }
        } else {
          static const char *const why[] = {"", "no data", "too short", "length not readable (Golay)", "length out of range",
                                            "too many byte errors (Reed-Solomon)", "more than 3 bytes missing"};
          int w = -ax100_result;
          Log::consoleAsync(PSTR("AX.100 Mode 5: not decoded (%s)"), (w >= 1 && w <= 6) ? why[w] : "payload too short");
          delete[] ax100_out;
          status.lastPacketInfo.crc_error = true;
          frame_error = 1;
        }
      }
      board_t board;
      ConfigManager::getInstance().getBoardConfig(board);
      // check CRC by software if pckt is <65 bytes, of if it's bigger only for modules SX126x 
      // A CRC needs its size and polynomial: when the assignment does not carry them (they read as 0) the
      // computed value is always 0 and every packet would fail, so the check is skipped (logged below).
      bool crcSettingsOk = status.modeminfo.crc_nbytes > 0 && status.modeminfo.crc_poly != 0;
      if (status.modeminfo.crc_by_sw && !crcSettingsOk && status.modeminfo.framing!=10)
        Log::consoleAsync(PSTR("CRC check skipped: the assignment has no CRC size or polynomial (%u bytes, poly %X)"),
                          (unsigned)status.modeminfo.crc_nbytes, (unsigned)status.modeminfo.crc_poly);
      if (frame_error==0 && status.modeminfo.framing!=10 && status.modeminfo.crc_by_sw && crcSettingsOk && respLen > status.modeminfo.crc_nbytes && respLen >= 2 && ( board.L_radio==RADIO_SX1268 || board.L_radio==RADIO_SX1262 || respLen < 65 )){
        size_t newsize=respLen-status.modeminfo.crc_nbytes;
        RadioLibCRCInstance.size = status.modeminfo.crc_nbytes*8;
        RadioLibCRCInstance.poly = status.modeminfo.crc_poly;
        RadioLibCRCInstance.init = status.modeminfo.crc_init;
        RadioLibCRCInstance.out = status.modeminfo.crc_finalxor;
        RadioLibCRCInstance.refIn = status.modeminfo.crc_refIn;
        RadioLibCRCInstance.refOut = status.modeminfo.crc_refOut;
        uint16_t fcs=RadioLibCRCInstance.checksum(respFrame,newsize);
        //If the input is reflected (refIn=true) for the CRC calculation, the CRC value
        //is computed from last two bytes of respFrame reflecting in first place the bytes. 
        //If the input is not reflected (refIn=false) then the CRC calculation is computed
        //with the two last bytes directly taken from respFrame.
        uint8_t msb,lsb,msbinv,lsbinv;
        msb=respFrame[respLen-2];
        lsb=respFrame[respLen-1];
        BitCode::invierte_bits_de_un_byte(msb,&msbinv);
        BitCode::invierte_bits_de_un_byte(lsb,&lsbinv);
        uint16_t crcfield=0;
        if (status.modeminfo.crc_refIn){
          crcfield=msbinv*256+lsbinv;
        }else{
          crcfield=msb*256+lsb;
        }
        Log::consoleAsync(PSTR("Received CRC: %X Calculated CRC: %X (server CRC settings: %u bytes, poly %X, init %X, xor %X, refIn %u, refOut %u)"),
                          crcfield, fcs, (unsigned)status.modeminfo.crc_nbytes, (unsigned)status.modeminfo.crc_poly,
                          (unsigned)status.modeminfo.crc_init, (unsigned)status.modeminfo.crc_finalxor,
                          (unsigned)status.modeminfo.crc_refIn, (unsigned)status.modeminfo.crc_refOut);
        // A 16 bit CRC tells a single wrong bit apart from every other one in packets of this length: flip each
        // bit in turn (the CRC field included) and keep the packet if exactly one flip makes the CRC match.
        if (fcs != crcfield && Options::crcFix1Bit() && status.modeminfo.crc_nbytes == 2 && respLen > 2 && respLen <= 128)
        {
          auto crcOk = [&]() -> bool {
            uint16_t c = RadioLibCRCInstance.checksum(respFrame, newsize);
            uint8_t m = respFrame[respLen - 2], l = respFrame[respLen - 1], mi, li;
            if (status.modeminfo.crc_refIn) {
              BitCode::invierte_bits_de_un_byte(m, &mi);
              BitCode::invierte_bits_de_un_byte(l, &li);
              return c == (uint16_t)(mi * 256 + li);
            }
            return c == (uint16_t)(m * 256 + l);
          };
          int found = -1, matches = 0;
          for (size_t bit = 0; bit < respLen * 8 && matches < 2; bit++)
          {
            respFrame[bit / 8] ^= 0x80 >> (bit % 8);
            if (crcOk()) { matches++; found = (int)bit; }
            respFrame[bit / 8] ^= 0x80 >> (bit % 8);
          }
          if (matches == 1)
          {
            respFrame[found / 8] ^= 0x80 >> (found % 8);
            crcFixed = true;
            fcs = crcfield = 0;   // treated as a CRC match below
            Log::consoleAsync(PSTR("CRC fixed: one wrong bit corrected (byte %d, bit %d)"), found / 8, 7 - found % 8);
          }
        }
        if ((  status.modeminfo.framing==1  //framing=1 -> NRZS -> AX.25 Frame
            || status.modeminfo.framing==3  //framing=3 -> Scrambled(x17x12) -> NRZS -> AX.25  
            ) && respLen>=16
           ) {
             Log::log_packet_ax25(respFrame,respLen);
           }else{
             if (respLen>0){ 
                Log::log_packet(respFrame,respLen);
             }
           }
        packet_logged=true;
        if (fcs!=crcfield && respLen >= 65 && Options::longFskNoCrc()){
            // SX127x boards do not check FSK packets of 65 bytes or more and send them as received;
            // do the same, but keep the real result for the packet log and the statistics
            crcFailNotReported = true;
            Log::consoleAsync(PSTR("CRC mismatch on a %u byte packet: sent without the CRC error mark (Station options)"), (unsigned)respLen);
        }
        else if (fcs!=crcfield){
            status.lastPacketInfo.crc_error = true;
            Log::consoleAsync(PSTR("Error_CRC"));
            const char cad[] = "Error_CRC";
            if (respLen < 9) {   // a short packet: make room for the 9 byte text
              delete[] respFrame;
              respFrame = new uint8_t[9];
            }
            respLen=9;
            for (int i=0;i<9;i++){
              respFrame[i]=(uint8_t)cad[i];
            }
          }          
        }else if (status.modeminfo.framing!=10){Log::consoleAsync(PSTR("CRC Check not performed"));}
      }
    }

    if (!packet_logged && respLen>0){Log::log_packet(respFrame,respLen);}

    // if Filter enabled filter the received packet
    if (status.modeminfo.filter[0] != 0)
    {
      bool filter_flag = false;
      uint8_t filter_size = status.modeminfo.filter[0];
      uint8_t filter_ini = status.modeminfo.filter[1];

      if (filter_size > sizeof(status.modeminfo.filter) - 2)
        filter_size = sizeof(status.modeminfo.filter) - 2;
      char want[3 * 6 + 1] = "", got[3 * 6 + 1] = "";   // the expected and the received bytes, for the log
      for (uint8_t filter_pos = 0; filter_pos < filter_size; filter_pos++)
      {
        size_t at = (size_t)filter_ini + filter_pos;
        snprintf(want + 3 * filter_pos, 4, "%02X ", status.modeminfo.filter[2 + filter_pos]);
        if (at < respLen)
          snprintf(got + 3 * filter_pos, 4, "%02X ", respFrame[at]);
        else
          snprintf(got + 3 * filter_pos, 4, "-- ");
        if (at >= respLen || status.modeminfo.filter[2 + filter_pos] != respFrame[at])
          filter_flag = true;
      }
      if (filter_size) { want[3 * filter_size - 1] = 0; got[3 * filter_size - 1] = 0; }

      // if the msg start with tiny (test packet) remove filter
      if (respLen >= 4 && respFrame[0] == 0x54 && respFrame[1] == 0x69 && respFrame[2] == 0x6e && respFrame[3] == 0x79)
        filter_flag = false;

      if (filter_flag)
      {
        Log::consoleAsync(PSTR("Filter enabled, doesn't looks like the expected satellite packet: byte %u on should be %s, it is %s"),
                          (unsigned)filter_ini, want, got);
        {
          bool fBad = status.lastPacketInfo.crc_error || crcFailNotReported;
          Stats::countFiltered(packetSat(respFrame_raw, respLenRaw, !fBad), status.lastPacketInfo.snr, fBad);
        }
        PacketLog::add(PacketLog::FILTERED | ((status.lastPacketInfo.crc_error || crcFailNotReported) ? PacketLog::CRC_ERROR : 0) | (crcFixed ? PacketLog::CRC_FIXED : 0),
                       respFrame_raw, respLenRaw, respFrame, respLen);
        delete[] respFrame;
        delete[] respFrame_raw;
        startRx();
        return 5;
      }
    }

//    status.lastPacketInfo.crc_error = false;
    bool crcBad = status.lastPacketInfo.crc_error || crcFailNotReported;   // the station's own result
    Stats::recordPacket(packetSat(respFrame_raw, respLenRaw, !crcBad), status.lastPacketInfo.rssi, status.lastPacketInfo.snr,
                        status.lastPacketInfo.frequencyerror, respLen, crcBad);
    if (!crcBad && strcmp(status.modeminfolastpckt.modem_mode, "LoRa") == 0 &&
        status.modeminfolastpckt.tle[0] != 0 &&
        strncmp(status.modeminfolastpckt.satellite, "Tianqi", 6) != 0)
    {
      // RadioLib SX126x reports frequency_error = tuned - received; compensate Doppler difference from tuning time
      float implied = status.modeminfolastpckt.freqOffset -
                      (status.lastPacketInfo.frequencyerror + (status.tle.dopplerCalc - status.lastPacketInfo.freqDoppler));
      Stats::recordFreqSample(status.modeminfolastpckt.satellite, implied);
    }
    PacketLog::add((crcBad ? PacketLog::CRC_ERROR : 0) | (crcFixed ? PacketLog::CRC_FIXED : 0), respFrame_raw, respLenRaw, respFrame, respLen);
    MQTT_Client::getInstance().queueRx(base64::encode(respFrame, respLen), noisyInterrupt, base64::encode(respFrame_raw, respLenRaw));
    if (!crcBad)
    {
      ledFlash();
      lastGoodPacketMs = millis() | 1;
    }
  }
  else if (state == RADIOLIB_ERR_CRC_MISMATCH || status.lastPacketInfo.crc_error )
  {
    // packet was received, but is malformed
    status.lastPacketInfo.crc_error = true;

    // if filter is active, filter the CRC errors
    if (status.modeminfo.filter[0] == 0)
    {
      Stats::recordPacket(packetSat(respFrame_raw, respLenRaw, false), status.lastPacketInfo.rssi, status.lastPacketInfo.snr,
                          status.lastPacketInfo.frequencyerror, respLenRaw, true);
      PacketLog::add(PacketLog::CRC_ERROR, respFrame_raw, respLenRaw, nullptr, 0);
      MQTT_Client::getInstance().queueRx(base64::encode("Error_CRC"), noisyInterrupt, base64::encode(respFrame_raw, respLenRaw));
    }
    else
    {
      Log::consoleAsync(PSTR("Filter enabled, Error CRC filtered"));
      Stats::countFiltered(packetSat(respFrame_raw, respLenRaw, false), status.lastPacketInfo.snr, true);
      PacketLog::add(PacketLog::CRC_ERROR | PacketLog::FILTERED, respFrame_raw, respLenRaw, nullptr, 0);
      delete[] respFrame;
      delete[] respFrame_raw;
      startRx();
      return 5;
    }
  }

  delete[] respFrame;
  delete[] respFrame_raw;

  noisyInterrupt = false;

  // Commented, force TLE calculation might be problem when we receive many messages in a row on FSK.
  // // force doppler-recalc
  // status.tle.freqDoppler = 1; // oe6isp 99999  
  // tle(); // oe6isp


  // put module back to listen mode
  startRx();

  if (state == RADIOLIB_ERR_NONE)
  {
    return 0;
  }
  else if (state == RADIOLIB_ERR_CRC_MISMATCH)
  {
    // packet was received, but is malformed
    Log::consoleAsync(PSTR("[%s] CRC error! Data cannot be retrieved"), moduleNameString);
    return 2;
  }
  else if (state == RADIOLIB_ERR_LORA_HEADER_DAMAGED)
  {
    // packet was received, but is malformed
    Log::consoleAsync(PSTR("[%S] Damaged header! Data cannot be retrieved"), moduleNameString);
    return 2;
  }
  else
  {
    // some other error occurred
    Log::consoleAsync(PSTR("[%s] Failed, code %d"), moduleNameString, state);
    return 3;
  }
}

void Radio::readState(int state)
{
  if (state == RADIOLIB_ERR_NONE)
  {
    Log::error(PSTR("success!"));
  }
  else
  {
    Log::error(PSTR("failed, code %d"), state);
    return;
  }
}

// remote
// Applies a changed modem config through Radio::begin() (radioHal, every chip), like the "begine" command.
// If the radio rejects it, the previous config is restored so the station keeps listening.
int16_t Radio::applyModemConfig(const ModemInfo& previous)
{
  clearPacketReceivedAction();
  disableInterrupt();
  int16_t state = begin();
  if (state != RADIOLIB_ERR_NONE)
  {
    Log::console(PSTR("Radio rejected the new config (%d), going back to %s @ %.4f MHz"), state, previous.satellite, previous.frequency);
    status.modeminfo = previous;
    begin();
  }
  enableInterrupt();
  return state;
}

// "freq" command: 437.5
int16_t Radio::remote_freq(char *payload, size_t payload_len)
{
  float frequency = _atof(payload, payload_len);
  if (!checkFrequency(frequency, nullptr))
    return RADIOLIB_ERR_INVALID_FREQUENCY;
  Log::console(PSTR("Set Frequency: %.3f MHz"), frequency);

  ModemInfo previous = status.modeminfo;
  status.modeminfo.frequency = frequency;
  return applyModemConfig(previous);
}

// Frequency offset: the value from the TinyGS server, or the local one from Station options when that is on
static float serverFreqOffset = 0;
static bool serverFreqOffsetSet = false;

// Packet LED: the board's LED (board template "led") lights for LED_MS when a packet is sent to TinyGS
static const uint32_t LED_MS = 150;
static int ledPin = -1;          // -1: not looked up yet, -2: the board has none
static uint32_t ledOnAt = 0;     // 0: off

static void ledFlash()
{
  if (!Options::ledBlink())
    return;
  if (ledPin == -1) {
    board_t board;
    ConfigManager::getInstance().getBoardConfig(board);
    ledPin = (board.BOARD_LED == UNUSED || board.BOARD_LED == 0 || board.BOARD_LED >= 49) ? -2 : board.BOARD_LED;
    if (ledPin >= 0)
      pinMode(ledPin, OUTPUT);
  }
  if (ledPin < 0)
    return;
  digitalWrite(ledPin, HIGH);
  ledOnAt = millis() | 1;
}

void Radio::ledTick()
{
  if (ledOnAt && millis() - ledOnAt >= LED_MS) {
    digitalWrite(ledPin, LOW);
    ledOnAt = 0;
  }
}

// Groups of satellites that the TinyGS server assigns under one name, named from the packet header:
// - Tianqi packets (100 bytes) start EB Fx .. 10 and carry the satellite number in byte 7: 0x10 = Tianqi-16 ...
//   0x28 = Tianqi-40. Checked against the names the TinyGS server gave 634 packets (all matched, no other
//   satellite's packet looked like this).
// - ET-001 (assigned as Surv-ET-001, 465.5 MHz): 60 byte frames, header "to" FE, "from" 1..26, identifier 0;
//   from 1 = ET-001A, 2 = ET-001B, 4 = ET-001D as the TinyGS server names them (all 78 of its packets matched;
//   3 = ET-001C by the same rule, not heard yet)
const char* Radio::packetSat(const uint8_t* raw, size_t len, bool crcOk)
{
  static char name[sizeof(status.modeminfo.satellite)];
  const char* sat = status.modeminfo.satellite;
  if (!crcOk)
    return sat;
  if (strncmp(sat, "Tianqi", 6) == 0 && len == 100 && raw[0] == 0xEB && (raw[1] & 0xF0) == 0xF0 && raw[3] == 0x10 &&
      raw[7] >= 1 && raw[7] <= 99) {
    snprintf(name, sizeof(name), "Tianqi-%u", (unsigned)raw[7]);
    return name;
  }
  if (strstr(sat, "ET-001") && len == 60 && raw[0] == 0xFE && raw[1] >= 1 && raw[1] <= 26 && raw[2] == 0) {
    snprintf(name, sizeof(name), "ET-001%c", 'A' + raw[1] - 1);
    return name;
  }
  return sat;
}

bool Radio::serverFreqOffsetKnown(float* hz) { if (hz) *hz = serverFreqOffset; return serverFreqOffsetSet; }

void Radio::setServerFreqOffset(float hz)
{
  serverFreqOffset = hz;
  serverFreqOffsetSet = true;
  if (Options::localFoff())
    Log::console(PSTR("Frequency offset from the TinyGS server: %.0f Hz (ignored: Station options uses %d Hz)"), hz, Options::foffHz());
  else
    Log::console(PSTR("Frequency offset from the TinyGS server: %.0f Hz (used)"), hz);
  applyFreqOffset();
}

void Radio::applyFreqOffset()
{
  float hz = Options::localFoff() ? (float)Options::foffHz() : serverFreqOffset;
  status.modeminfo.freqOffset = hz;
}

int16_t Radio::remoteSetFreqOffset(char *payload, size_t payload_len)
{
  StaticJsonDocument<96> doc;
  deserializeJson(doc, payload, payload_len);

  if (doc.size()==1) {
    float frequency_offset = doc[0];
    setServerFreqOffset(frequency_offset);
    return 0;
  }


  if (doc.size()==0) {
     float frequency_offset = _atof(payload, payload_len);
    setServerFreqOffset(frequency_offset);
    return 0;
  } 


  if (doc.size()==3) {
    float frequency_offset = doc[0];
    status.tle.freqTol =  doc[1];
    status.tle.refresh =  doc[2];
    Log::console(PSTR("Doppler settings from the TinyGS server: tolerance %d Hz, refresh %d ms"), status.tle.freqTol, status.tle.refresh);
    setServerFreqOffset(frequency_offset);
    return 0;
  }




/*
  float frequency_offset = _atof(payload, payload_len);
  Log::console(PSTR("Set Frequency OffSet to %.3f Hz"), frequency_offset);
  status.modeminfo.freqOffset = frequency_offset ;
  */
  
  //status.radio_ready = false;
  //CHECK_ERROR(radioHal->sleep());  // sleep mandatory if FastHop isn't ON.
  //delay(150);
  //CHECK_ERROR(radioHal->setFrequency(status.modeminfo.frequency * 1000000 + (status.modeminfo.freqOffset +  status.tle.freqDoppler)) / 1000000); 
  //delay(150);
  //CHECK_ERROR(radioHal->startReceive()); 
  //delay(150);
  //status.radio_ready = true;
  return RADIOLIB_ERR_NONE;
}









// "begin_lora" command: [437.7,125.0,11,8,18,11,120,8,0] = freq, bw, sf, cr, sync word, power, current limit, preamble, gain
int16_t Radio::remote_begin_lora(char *payload, size_t payload_len)
{
  StaticJsonDocument<256> doc;
  deserializeJson(doc, payload, payload_len);
  float freq = doc[0];
  float bw = doc[1];
  uint8_t sf = doc[2];
  uint8_t cr = doc[3];
  uint8_t syncWord = doc[4];
  int8_t power = doc[5];
  uint8_t current_limit = doc[6];
  uint16_t preambleLength = doc[7];
  uint8_t gain = doc[8];
  if (!checkFrequency(freq, nullptr))
    return RADIOLIB_ERR_INVALID_FREQUENCY;

  Log::console(PSTR("Set Frequency: %.3f MHz\nSet bandwidth: %.3f kHz\nSet spreading factor: %u\nSet coding rate: %u\nSet sync word: 0x%x"), freq, bw, sf, cr, syncWord);
  Log::console(PSTR("Set Power: %d\nSet C limit: %u (not used)\nSet Preamble: %u\nSet Gain: %u"), power, current_limit, preambleLength, gain);

  ModemInfo previous = status.modeminfo;
  ModemInfo &m = status.modeminfo;
  strcpy(m.modem_mode, "LoRa");
  m.frequency = freq;
  m.bw = bw;
  m.sf = sf;
  m.cr = cr;
  m.sw = syncWord;
  m.power = power;
  m.preambleLength = preambleLength;
  m.gain = gain;
  m.fldro = 2;        // automatic low data rate optimization
  m.iIQ = false;
  m.len = 0;          // explicit header
  m.filter[0] = 0;
  m.tle[0] = 0;       // a different satellite: no Doppler correction from the old orbit data
  status.tle.freqDoppler = 0;
  status.tle.new_freqDoppler = 0;
  return applyModemConfig(previous);
}

// "begin_fsk" command: [433.5,100.0,10.0,250.0,10,100,16,0,0] = freq, bit rate, deviation, rx bandwidth, power, preamble, OOK / data shaping, length
int16_t Radio::remote_begin_fsk(char *payload, size_t payload_len)
{
  StaticJsonDocument<256> doc;
  deserializeJson(doc, payload, payload_len);
  float freq = doc[0];
  float br = doc[1];
  float freqDev = doc[2];
  float rxBw = doc[3];
  int8_t power = doc[4];
  uint16_t preambleLength = doc[5];
  uint8_t ook = doc[6]; // ook and datashape
  uint8_t len = doc[7];
  if (!checkFrequency(freq, nullptr))
    return RADIOLIB_ERR_INVALID_FREQUENCY;

  Log::console(PSTR("Set Frequency: %.3f MHz\nSet bit rate: %.3f\nSet Frequency deviation: %.3f kHz\nSet receiver bandwidth: %.3f kHz\nSet Power: %d"), freq, br, freqDev, rxBw, power);
  Log::console(PSTR("Set Preamble Length: %u\nOOK Modulation %s\nSet datashaping %u"), preambleLength, (ook == 255) ? "ON" : "OFF", ook);

  ModemInfo previous = status.modeminfo;
  ModemInfo &m = status.modeminfo;
  strcpy(m.modem_mode, "FSK");
  m.frequency = freq;
  m.bitrate = br;
  m.freqDev = freqDev;
  m.bw = rxBw;
  m.power = power;
  m.preambleLength = preambleLength;
  m.OOK = ook;
  m.len = len;
  m.enc = 0;          // NRZ, no framing or software CRC, as the old command did
  m.framing = 0;
  m.crc_by_sw = 0;
  m.filter[0] = 0;
  m.tle[0] = 0;
  status.tle.freqDoppler = 0;
  status.tle.new_freqDoppler = 0;
  return applyModemConfig(previous);
}

double Radio::_atof(const char *buff, size_t length)
{
  char str[length + 1];
  memcpy(str, buff, length);
  str[length] = '\0';
  return atof(str);
}

int Radio::_atoi(const char *buff, size_t length)
{
  char str[length + 1];
  memcpy(str, buff, length);
  str[length] = '\0';
  return atoi(str);
}

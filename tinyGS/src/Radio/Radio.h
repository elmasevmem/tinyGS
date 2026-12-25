/*
  Radio.h - Class to handle radio communications
  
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

#ifndef RADIO_H
#define RADIO_H
#define RADIOLIB_EXCLUDE_HTTP

#include <RadioLib.h>
#include "../ConfigManager/ConfigManager.h"
#include "../Status.h"
#include "../Mqtt/MQTT_Client.h"
#include "RadioHal.hpp"
#include "../Power/Power.h"

extern Status status;

enum RadioModelNum {
  RADIO_SX1278 = 1,
  RADIO_SX1276 = 2,
  RADIO_SX1268 = 5,
  RADIO_SX1262 = 6,
  RADIO_SX1280 = 8,
  RADIO_LR1121 = 10,
  RADIO_LR2021 = 20
};



class Radio {
public:
  static Radio& getInstance()
  {
    static Radio instance; 
    return instance;
  }

  void init();
  int16_t begin();
  void setFrequency();
  void enableInterrupt();
  void disableInterrupt();
  void startRx();
  // azimuth and elevation (degrees) of a satellite right now, from its tiny TLE (as in the "begine" command)
  void setServerFreqOffset(float hz);   // "foff" from the server
  static void applyFreqOffset();        // server or Station options value into status.modeminfo.freqOffset
  static bool serverFreqOffsetKnown(float* hz);   // has the server sent a "foff" since the start, and its value
  static void ledTick();   // turns the packet LED off after its flash; call from the main loop
  static uint32_t lastGoodPacketMs;   // millis() of the last CRC-ok packet with the current modem settings, 0 = none
  // name of the satellite a received packet comes from: the assignment's name, or for a group the server assigns
  // under one name on shared frequencies (Tianqi, Surv-ET-001) the satellite's own name from the header of a
  // packet that passed its CRC ("Tianqi-N", "ET-001A"; a damaged one gives numbers such as 113 or 211)
  static const char* packetSat(const uint8_t* raw, size_t len, bool crcOk);  // crcOk false: the assignment's name
  static bool positionNow(const uint8_t* tle, double& az, double& el);
  // how many of the next minutes (from now, 1-minute steps, at most maxMinutes) the satellite stays inside the
  // horizon mask; 0 when it is not in view now or there is no orbit data
  // Minutes of the rest of this pass with a sky weight of 50 % or more (Options::skyWeight); score (optional)
  // adds up every minute as (1 + min(el, 60) / 30) x sky weight: about 1.3 at 10 deg, 2 at 30 deg and 3 at
  // 60 deg and above (closer = stronger), times how open the sky is in that direction
  // path (optional, room for maxMinutes + 1 points): azimuth and elevation of each minute above the horizon
  // startMinute: count and score only from this minute on (the rest of a pass after another one ends)
  // endMinute (optional): the minute after the last one in the open sky (weight 50 % or more); without such a
  // minute, after the last one with any weight; 0 if none
  // fsk: an FSK satellite: nothing counts below the FSK minimum elevation (Station options)
  static int minutesInView(const uint8_t* tle, int maxMinutes = 15, float* score = nullptr,
                           int16_t (*path)[2] = nullptr, int* pathLen = nullptr, int startMinute = 0, int* endMinute = nullptr,
                           bool fsk = false);
  float dopplerTolerance();      // Hz: retune when the Doppler shift has moved more than this
  uint32_t tleRefreshMs();       // how often loop() recomputes the satellite position and Doppler
  void tle(bool retune = true);   // retune=false: only compute the Doppler correction, the caller configures the radio
  void currentRssi();
  void sampleFskNoise();
  int16_t moduleSleep();
  uint8_t listen();
  bool isReady() { return status.radio_ready; }
  // Frequency range this board can tune: the chip's range, narrowed for boards whose module is band
  // limited (LightTracker Plus: 410-493 MHz, the SX1268 rejects lower frequencies and the E22-400M30S front
  // end is built for 410-493 MHz). Every remote tune command and the saved startup modem config go through it.
  static bool frequencyAllowed(float mhz, float* minMhz = nullptr, float* maxMhz = nullptr);
  static bool checkFrequency(float mhz, const char* satellite);   // logs and returns false when not allowed
  int16_t remote_freq(char* payload, size_t payload_len);
  int16_t applyModemConfig(const ModemInfo& previous);

  int16_t remote_begin_lora(char* payload, size_t payload_len);
  int16_t remote_begin_fsk(char* payload, size_t payload_len);

  int16_t sendTx(uint8_t* data, size_t length);
  int16_t sendTestPacket();
  int16_t remoteSetFreqOffset(char* payload, size_t payload_len);
  void clearPacketReceivedAction();


private:
  Radio();
  IRadioHal* radioHal;
  void readState(int state);
  static void setFlag();
  SPIClass spi;
  uint32_t rfswitch_pins[5];
  Module::RfSwitchMode_t rfswitch_table[8];
  const char* TEST_STRING = "TinyGS-test "; // make sure this always start with "TinyGS-test"!!!
  const char* moduleNameString = "Uninitalised";

  double _atof(const char* buff, size_t length);
  int _atoi(const char* buff, size_t length);
};

#endif

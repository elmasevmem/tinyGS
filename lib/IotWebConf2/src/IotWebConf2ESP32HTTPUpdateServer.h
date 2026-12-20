/**
 * IotWebConfESP32HTTPUpdateServer.h -- IotWebConf is an ESP8266/ESP32
 *   non blocking WiFi/AP web configuration library for Arduino.
 *   https://github.com/prampec/IotWebConf
 *
 * Copyright (C) 2020 Balazs Kelemen <prampec+arduino@gmail.com>
 *
 * This software may be modified and distributed under the terms
 * of the MIT license.  See the LICENSE file for details.
 *
 * Notes on IotWebConfESP32HTTPUpdateServer:
 * ESP32 doesn't implement a HTTPUpdateServer. However it seams, that to code
 * from ESP8266 covers nearly all the same functionality.
 * So we need to implement our own HTTPUpdateServer for ESP32, and code is
 * reused from
 * https://github.com/esp8266/Arduino/blob/master/libraries/ESP8266HTTPUpdateServer/src/
 * version: 41de43a26381d7c9d29ce879dd5d7c027528371b
 */
#ifdef ESP32

#ifndef __HTTP_UPDATE_SERVER_H
#define __HTTP_UPDATE_SERVER_H

#include <WiFi.h>
#include <WiFiClient.h>
#include <WebServer.h>
#include <StreamString.h>
#include <Update.h>
#include <functional>

#define emptyString F("")

class WebServer;

class HTTPUpdateServer
{
  public:
    HTTPUpdateServer(bool serial_debug=false)
    {
        _serial_output = serial_debug;
        _server = NULL;
        _username = emptyString;
        _password = emptyString;
        _authenticated = false;
    }


    void setup(WebServer *server)
    {
      setup(server, emptyString, emptyString);
    }

    void setup(WebServer *server, const String& path)
    {
      setup(server, path, emptyString, emptyString);
    }

    void setup(WebServer *server, const String& username, const String& password)
    {
      setup(server, "/update", username, password);
    }

    void setup(WebServer *server, const String& path, const String& username, const String& password)
    {
      _server = server;
      _username = username;
      _password = password;

      // handler for the /update form page
      _server->on(path.c_str(), HTTP_GET, [&](){
          if(_username != emptyString && _password != emptyString && !_server->authenticate(_username.c_str(), _password.c_str()))
              return _server->requestAuthentication();
          _server->send_P(200, PSTR("text/html"), serverIndex);
      });

      // handler for the /update form POST (once file upload finishes)
      _server->on(path.c_str(), HTTP_POST, [&](){
          if(!_authenticated)
              return _server->requestAuthentication();
          // restart only after a complete, verified image: an upload that never started,
          // was refused, came in empty or broke off must not restart the station
          if (!_done || Update.hasError() || _updaterError.length()) {
              if (!_updaterError.length()) _updaterError = _started ? F("the file did not arrive completely") : F("no file received");
              _failed(_updaterError);
              _server->send(200, F("text/html"), String(F("Update error: ")) + _updaterError +
                            F("<br>The station keeps running the current firmware. <a href=''>Try again</a>"));
          } else {
              _server->client().setNoDelay(true);
              _server->send_P(200, PSTR("text/html"), successResponse);
              if (_beforeRestart) _beforeRestart(_uploadedSize);   // e.g. log the update and keep the restart cause
              delay(100);
              _server->client().stop();
              ESP.restart();
          }
          _resetState();
      },[&](){
          // handler for the file upload, get's the sketch bytes, and writes
          // them through the Update object
          HTTPUpload& upload = _server->upload();

          if(upload.status == UPLOAD_FILE_START){
              _resetState();
              _started = true;
              _startMs = millis();
              if (_serial_output)
                  Serial.setDebugOutput(true);

              _authenticated = (_username == emptyString || _password == emptyString || _server->authenticate(_username.c_str(), _password.c_str()));
              if(!_authenticated){
                  if (_serial_output)
                      Serial.printf("Unauthenticated Update\n");
                  return;
              }
              // the web server gives up on a body after 5 s without data; a short WiFi
              // stall should not end a 1.8 MB upload
              _server->client().setTimeout(UPLOAD_STALL_MS);

              String why;
              if (_canStart && !_canStart(why)) {
                  _updaterError = why;
                  return;
              }
              if (Update.isRunning()) {
                  _updaterError = F("another update is in progress");
                  return;
              }
              if (_serial_output)
                  Serial.printf("Update: %s\n", upload.filename.c_str());
              if(!Update.begin(UPDATE_SIZE_UNKNOWN)){//start with max available size
                  _setUpdaterError();
              } else {
                  _began = true;
                  if (_onStart) _onStart();
              }
          } else if(_authenticated && upload.status == UPLOAD_FILE_WRITE && _began && !_updaterError.length()){
              if (_serial_output) Serial.printf(".");
              _uploadedSize += upload.currentSize;
              if(Update.write(upload.buf, upload.currentSize) != upload.currentSize){
                  _setUpdaterError();
              }
          } else if(_authenticated && upload.status == UPLOAD_FILE_END && _began && !_updaterError.length()){
              _uploadedSize = upload.totalSize;
              if (upload.totalSize == 0) {
                  _updaterError = F("empty file");
                  Update.abort();
              } else if(Update.end(true)){ //true to set the size to the current progress
                  _done = true;
                  if (_serial_output) Serial.printf("Update Success: %u\nRebooting...\n", upload.totalSize);
              } else {
                  _setUpdaterError();
              }
              if (_serial_output) Serial.setDebugOutput(false);
          } else if(_authenticated && upload.status == UPLOAD_FILE_ABORTED && _started){
              // connection lost or stalled: the POST handler is not called after this
              if (_began && Update.isRunning()) Update.abort();
              _failed(F("the connection broke off"));
              if (_serial_output) Serial.println("Update was aborted");
              _resetState();
          }
          delay(0);
      });
    }

    // called after a successful upload, just before the restart
    void onBeforeRestart(std::function<void(size_t)> cb) { _beforeRestart = cb; }
    // asked when an upload starts; return false and a reason to refuse it
    void onCanStart(std::function<bool(String&)> cb) { _canStart = cb; }
    // called when an upload does not end in a restart: bytes received, ms since the start, reason
    void onStart(std::function<void()> cb) { _onStart = cb; }   // a file is being received
    void onFailed(std::function<void(size_t, uint32_t, const String&)> cb) { _onFailed = cb; }

    void updateCredentials(const String& username, const String& password)
    {
      _username = username;
      _password = password;
    }

  protected:
    static const uint32_t UPLOAD_STALL_MS = 20000;
    void _resetState() { _started = _began = _done = false; _uploadedSize = 0; _updaterError = String(); }
    void _failed(const String& why)
    {
        if (_onFailed) _onFailed(_uploadedSize, _started ? millis() - _startMs : 0, why);
    }
    void _setUpdaterError()
    {
        if (_serial_output) Update.printError(Serial);
        StreamString str;
        Update.printError(str);
        _updaterError = str.c_str();
    }

  private:
    bool _serial_output;
    WebServer *_server;
    String _username;
    String _password;
    bool _authenticated;
    String _updaterError;
    size_t _uploadedSize = 0;
    bool _started = false;   // an upload reached this server
    bool _began = false;     // Update.begin() succeeded for it
    bool _done = false;      // the image was written and verified
    uint32_t _startMs = 0;
    std::function<void(size_t)> _beforeRestart;
    std::function<bool(String&)> _canStart;
    std::function<void()> _onStart;
    std::function<void(size_t, uint32_t, const String&)> _onFailed;
    const char* serverIndex PROGMEM =
R"(<html><body><form method='POST' action='' enctype='multipart/form-data'>
                  <input type='file' name='update'>
                  <input type='submit' value='Update'>
               </form>
         </body></html>)";
  const char* successResponse PROGMEM =
"<META http-equiv=\"refresh\" content=\"15;URL=/\">Update Success! Rebooting...\n";
};

/////////////////////////////////////////////////////////////////////////////////

#endif

#endif


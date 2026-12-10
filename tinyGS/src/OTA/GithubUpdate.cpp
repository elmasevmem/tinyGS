#include "GithubUpdate.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include "ArduinoJson.h"
#include "../Status.h"
#include "../Logger/Logger.h"
#include "../Stats/Stats.h"
#include "../Battery/Battery.h"
#include "../Logger/ConsoleLog.h"
#include "../ResetReason.h"
#include "../Options/Options.h"

extern Status status;

namespace {
  const size_t MAX_BUILDS = 8;
  GithubUpdate::Build builds[MAX_BUILDS];
  size_t buildCount = 0;
  bool loaded = false;
  int pendingIndex = -1;
  String lastErr;
  int lastPct = -1;
}

static bool fetch(const String& url, bool api, String& body, String& error)
{
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, url)) {
    error = "could not start the HTTPS connection";
    return false;
  }
  if (api)
    http.addHeader("Accept", "application/vnd.github.raw");
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    error = code < 0 ? http.errorToString(code) : ("HTTP " + String(code));
    http.end();
    return false;
  }
  body = http.getString();
  http.end();
  return true;
}

using namespace GithubUpdate;
static bool checkInner(String& error);

// both run at full CPU speed without WiFi power saving (TLS at 80 MHz with maximum power saving is slow); the
// Station options are restored afterwards, and an update restarts the station with them
bool GithubUpdate::check(String& error)
{
  Options::boost();
  bool ok = checkInner(error);
  Options::apply();
  return ok;
}

static bool checkInner(String& error)
{
  String body, apiError;
  if (!fetch(String(API_URL) + "manifest.json" + API_REF, true, body, apiError)) {
    Log::console(PSTR("Update from GitHub: API not available (%s), using raw.githubusercontent.com"), apiError.c_str());
    if (!fetch(String(BASE_URL) + "manifest.json", false, body, error))
      return false;
  }

  DynamicJsonDocument doc(6144);
  DeserializationError e = deserializeJson(doc, body);
  if (e) {
    error = String("manifest.json: ") + e.c_str();
    return false;
  }
  JsonArray arr = doc["builds"].as<JsonArray>();
  buildCount = 0;
  for (JsonObject o : arr) {
    if (buildCount >= MAX_BUILDS) break;
    Build& b = builds[buildCount];
    b.name = o["name"] | "";
    b.title = o["title"] | "";
    b.commit = o["commit"] | "";
    b.date = o["date"] | "";
    b.notes = o["notes"] | "";
    b.file = o["file"] | "";
    b.size = o["size"] | 0;
    if (b.file.length() && b.file.indexOf('/') < 0 && b.file.endsWith(".bin"))   // only files next to the manifest
      buildCount++;
  }
  loaded = true;
  return true;
}

size_t GithubUpdate::count() { return buildCount; }
const GithubUpdate::Build& GithubUpdate::build(size_t i) { return builds[i]; }
bool GithubUpdate::checked() { return loaded; }
bool GithubUpdate::pending() { return pendingIndex >= 0; }
const String& GithubUpdate::lastError() { return lastErr; }

bool GithubUpdate::isInstalled(const Build& b)
{
  return b.commit.length() >= 7 && String(status.git_version).startsWith(b.commit);
}

bool GithubUpdate::schedule(size_t i, const String& commit)
{
  if (i >= buildCount || builds[i].commit != commit)
    return false;
  pendingIndex = i;
  lastErr = "";
  return true;
}

void GithubUpdate::loop()
{
  if (pendingIndex < 0)
    return;
  delay(500);   // let the web page that scheduled it be sent
  Build b = builds[pendingIndex];
  pendingIndex = -1;

  Options::boost();
  Log::console(PSTR("Update from GitHub: downloading %s (%s), %u bytes. The station restarts when it is done."),
               b.title.c_str(), b.commit.c_str(), (unsigned)b.size);
  Stats::flush();     // the update restarts the station
  Battery::flush();
  ConsoleLog::flush();
  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(false);   // restart below, after the log is saved
  lastPct = -1;
  httpUpdate.onProgress([](int cur, int total) {
    int pct = total > 0 ? (int)((int64_t)cur * 100 / total) : 0;
    if (pct / 10 != lastPct / 10) {
      lastPct = pct;
      Log::console(PSTR("Update from GitHub: %d%%"), pct);
    }
  });
  // up to 4 tries: the API (newest file) and raw.githubusercontent.com in turn. Each try has its own TLS client,
  // closed before the next one (two open TLS clients do not fit in memory: the second was refused).
  t_httpUpdate_return ret = HTTP_UPDATE_FAILED;
  for (int attempt = 0; attempt < 4 && ret != HTTP_UPDATE_OK; attempt++)
  {
    bool api = attempt % 2 == 0;
    if (attempt)
    {
      // a stalled download was followed by refused connections for several seconds: wait longer each time
      static const uint16_t WAIT_S[4] = {0, 10, 30, 60};
      Log::console(PSTR("Update from GitHub: try %d of 4 (%s) in %u s"), attempt + 1, api ? "GitHub API" : "raw.githubusercontent.com", WAIT_S[attempt]);
      for (uint32_t t0 = millis(); millis() - t0 < WAIT_S[attempt] * 1000UL; )
        delay(100);
      if (!WiFi.isConnected())
        Log::console(PSTR("Update from GitHub: WiFi is not connected"));
    }
    lastPct = -1;
    WiFiClientSecure client;
    client.useBuiltinCACertBundle();
    if (api)
      ret = httpUpdate.update(client, String(API_URL) + b.file + API_REF, "",
                              [](HTTPClient* h) { h->addHeader("Accept", "application/vnd.github.raw"); });
    else
      ret = httpUpdate.update(client, String(BASE_URL) + b.file);
    if (ret == HTTP_UPDATE_FAILED)
      Log::console(PSTR("Update from GitHub: download from %s failed (%s; WiFi %s, RSSI %d dBm, free memory %u bytes, largest block %u)"),
                   api ? "the GitHub API" : "raw.githubusercontent.com", httpUpdate.getLastErrorString().c_str(),
                   WiFi.isConnected() ? "connected" : "not connected", (int)WiFi.RSSI(), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    client.stop();
  }
  if (ret == HTTP_UPDATE_OK) {
    Log::console(PSTR("Update from GitHub: %s (%s) installed, restarting"), b.title.c_str(), b.commit.c_str());
    delay(50);   // the logger task writes the line
    ConsoleLog::flush();
    delay(200);
    {
      String c = "update from GitHub to " + b.commit;
      setRestartCause(c.c_str());
    }
    ESP.restart();
  }
  if (ret == HTTP_UPDATE_FAILED) {
    lastErr = "(" + String(httpUpdate.getLastError()) + ") " + httpUpdate.getLastErrorString();
    Log::console(PSTR("Update from GitHub failed: %s"), lastErr.c_str());
  }
  Options::apply();   // only reached when the update failed
}

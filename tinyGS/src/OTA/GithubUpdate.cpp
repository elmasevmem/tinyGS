#include "GithubUpdate.h"
#include <WiFi.h>
#include <stdarg.h>
#include <time.h>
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
#include "../Mqtt/MQTT_Client.h"

extern Status status;

namespace {
  const size_t MAX_BUILDS = 8;
  GithubUpdate::Build builds[MAX_BUILDS];
  size_t buildCount = 0;
  bool loaded = false;
  int pendingIndex = -1;
  String lastErr;
  int lastPct = -1;
  uint32_t dlStart = 0;   // millis() when the current try started, for the speed in the log
  // lines of the current/last update for the "Update from GitHub" page (also written to the console)
  String ulog;
  int ustate = 0;   // see GithubUpdate::state()
  void (*serviceHook)() = nullptr;
  uint32_t lastService = 0;
}

static void ul(const char* fmt, ...)
{
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Log::console(PSTR("%s"), buf);
  char ts[12] = "";
  time_t now = time(nullptr);
  struct tm tmv;
  if (now > 1600000000 && localtime_r(&now, &tmv))
    strftime(ts, sizeof(ts), "%H:%M:%S ", &tmv);
  if (ulog.length() > 3000)
    ulog = ulog.substring(ulog.indexOf('\n', 1000) + 1);
  ulog += ts;
  ulog += buf;
  ulog += '\n';
}

// keeps the web pages answering while the download runs (the update page polls its progress)
static void service(bool force = false)
{
  if (serviceHook && (force || millis() - lastService > 200)) {
    lastService = millis();
    serviceHook();
  }
}

static void waitServing(uint32_t ms)
{
  for (uint32_t t0 = millis(); millis() - t0 < ms; ) {
    service(true);
    delay(20);
  }
}

void GithubUpdate::setServiceHook(void (*hook)()) { serviceHook = hook; }
int GithubUpdate::state() { return ustate; }
const String& GithubUpdate::log() { return ulog; }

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

// Commit of the builds branch now (GitHub API, a 40 character answer). raw.githubusercontent.com serves a file
// under a commit's URL unchanged for ever, so it is never an older cached copy as the branch URL can be.
static String buildsCommit()
{
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  http.setTimeout(10000);
  String sha;
  if (http.begin(client, "https://api.github.com/repos/elmasevmem/tinyGS/commits/builds")) {
    http.addHeader("Accept", "application/vnd.github.sha");
    if (http.GET() == HTTP_CODE_OK) {
      sha = http.getString();
      sha.trim();
    }
    http.end();
  }
  client.stop();
  for (size_t i = 0; i < sha.length(); i++)
    if (!isxdigit((unsigned char)sha[i])) return "";
  return sha.length() == 40 ? sha : "";
}

// both run at full CPU speed without WiFi power saving (TLS at 80 MHz with maximum power saving is slow); the
// Station options are restored afterwards, and an update restarts the station with them
bool GithubUpdate::check(String& error)
{
  if (ustate == 1) {
    error = "an update is being installed";
    return false;
  }
  Options::boost();
  bool ok = checkInner(error);
  // With the MQTT TLS connection open the largest free memory block can be too small for a second HTTPS
  // connection ("connection refused"). Try once more with MQTT closed; the main loop connects again.
  if (!ok && MQTT_Client::getInstance().connected())
  {
    Log::console(PSTR("Update from GitHub: list not read (%s; free memory %u, largest block %u), trying again with MQTT closed"),
                 error.c_str(), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    MQTT_Client::getInstance().disconnectFor("GitHub update check");
    delay(300);   // called from a web page handler: no waitServing() (it would serve pages inside this one)
    error = "";
    ok = checkInner(error);
  }
  if (!ok)
    error += " (WiFi " + String(WiFi.isConnected() ? "connected" : "not connected") + ", free memory " + String(ESP.getFreeHeap()) +
             ", largest block " + String(ESP.getMaxAllocHeap()) + ")";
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
    // only files next to the manifest, or older builds kept in its "archive" folder
    bool here = b.file.indexOf('/') < 0 || (b.file.startsWith("archive/") && b.file.indexOf('/', 8) < 0);
    if (b.file.length() && here && b.file.indexOf("..") < 0 && b.file.endsWith(".bin"))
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
  // git_version is "git describe" output, e.g. "2603242-217-g1c5dd40" (or a bare hash without a tag)
  if (b.commit.length() < 7)
    return false;
  String v(status.git_version);
  return v.startsWith(b.commit) || v.indexOf("-g" + b.commit) >= 0;
}

bool GithubUpdate::schedule(size_t i, const String& commit)
{
  if (ustate == 1 || i >= buildCount || builds[i].commit != commit)
    return false;
  pendingIndex = i;
  lastErr = "";
  return true;
}

void GithubUpdate::loop()
{
  if (pendingIndex < 0)
    return;
  Build b = builds[pendingIndex];
  pendingIndex = -1;
  ustate = 1;
  ulog = "";
  waitServing(500);   // let the web page that scheduled it be sent

  Options::boost();
  ul("Update from GitHub: downloading %s (%s), %u bytes. The station restarts when it is done.",
     b.title.c_str(), b.commit.c_str(), (unsigned)b.size);
  // The MQTT connection is TLS too and holds a large part of the memory: with it open the largest free block
  // was 17-19 KB, the download stalled at 70-80 % and new HTTPS connections were refused. It is closed for the
  // download; the main loop connects again if the update fails.
  if (MQTT_Client::getInstance().connected())
  {
    MQTT_Client::getInstance().disconnectFor("GitHub update download");
    waitServing(300);
  }
  ul("Update from GitHub: MQTT closed for the download; free memory %u bytes, largest block %u",
     (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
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
      uint32_t s = (millis() - dlStart) / 1000;
      ul("Update from GitHub: %d%% (%u KB/s)", pct, s ? (unsigned)(cur / 1024 / s) : 0);
    }
    service();
  });
  // Up to 4 tries: raw.githubusercontent.com and the API in turn. Downloads from the API stalled at 80-90 %
  // three times while raw.githubusercontent.com finished, so raw goes first, under the builds commit's URL
  // (never an old cached copy); without that commit the API (newest file) goes first. Each try has its own
  // TLS client, closed before the next one.
  String sha = buildsCommit();
  String rawUrl = sha.length() ? "https://raw.githubusercontent.com/elmasevmem/tinyGS/" + sha + "/" GITHUB_BUILD_DIR "/" + b.file
                               : String(BASE_URL) + b.file;
  if (sha.length())
    ul("Update from GitHub: builds commit %s", sha.substring(0, 7).c_str());
  t_httpUpdate_return ret = HTTP_UPDATE_FAILED;
  for (int attempt = 0; attempt < 4 && ret != HTTP_UPDATE_OK; attempt++)
  {
    bool api = (attempt % 2 == 0) != (sha.length() > 0);
    if (attempt)
    {
      // a stalled download was followed by refused connections for several seconds: wait longer each time
      static const uint16_t WAIT_S[4] = {0, 10, 30, 60};
      ul("Update from GitHub: try %d of 4 (%s) in %u s", attempt + 1, api ? "GitHub API" : "raw.githubusercontent.com", WAIT_S[attempt]);
      waitServing(WAIT_S[attempt] * 1000UL);
      if (!WiFi.isConnected())
        ul("Update from GitHub: WiFi is not connected");
    }
    lastPct = -1;
    dlStart = millis();
    WiFiClientSecure client;
    client.useBuiltinCACertBundle();
    if (api)
      ret = httpUpdate.update(client, String(API_URL) + b.file + API_REF, "",
                              [](HTTPClient* h) { h->addHeader("Accept", "application/vnd.github.raw"); });
    else
      ret = httpUpdate.update(client, rawUrl);
    if (ret == HTTP_UPDATE_FAILED)
      ul("Update from GitHub: download from %s failed (%s; WiFi %s, RSSI %d dBm, free memory %u bytes, largest block %u)",
                   api ? "the GitHub API" : "raw.githubusercontent.com", httpUpdate.getLastErrorString().c_str(),
                   WiFi.isConnected() ? "connected" : "not connected", (int)WiFi.RSSI(), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    client.stop();
  }
  if (ret == HTTP_UPDATE_OK) {
    ul("Update from GitHub: %s (%s) installed, restarting", b.title.c_str(), b.commit.c_str());
    ustate = 2;
    waitServing(1500);   // the update page reads this line before the restart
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
    ul("Update from GitHub failed: %s", lastErr.c_str());
  }
  ustate = 3;
  Options::apply();   // only reached when the update failed
}

/*
  GithubUpdate.h - Install prebuilt firmware from the "builds" branch of this fork on GitHub, on request
  from the "Update from GitHub" page. The list of builds comes from manifest.json next to the .bin files.
  HTTPS with the ESP32 built-in root CA bundle, so the server certificate is verified.
*/
#ifndef GITHUB_UPDATE_H
#define GITHUB_UPDATE_H

#include <Arduino.h>

namespace GithubUpdate {
  // The GitHub API serves the newest file at once (raw.githubusercontent.com may serve a copy up to 5 min old),
  // but allows 60 requests per hour without a login; raw.githubusercontent.com is the fallback.
  // Each board's builds are in their own folder of the builds branch (platformio.ini sets GITHUB_BUILD_DIR).
#ifndef GITHUB_BUILD_DIR
#define GITHUB_BUILD_DIR "lighttracker-plus"
#endif
  constexpr const char* API_URL  = "https://api.github.com/repos/elmasevmem/tinyGS/contents/" GITHUB_BUILD_DIR "/";
  constexpr const char* API_REF  = "?ref=builds";
  constexpr const char* BASE_URL = "https://raw.githubusercontent.com/elmasevmem/tinyGS/builds/" GITHUB_BUILD_DIR "/";

  struct Build {
    String name;      // e.g. "main"
    String title;
    String commit;    // short git hash
    String date;
    String notes;
    String file;      // file name next to manifest.json
    uint32_t size = 0;
  };

  bool check(String& error);          // downloads manifest.json; true on success
  size_t count();
  const Build& build(size_t i);
  bool checked();                     // a manifest was loaded since boot
  bool isInstalled(const Build& b);   // the running firmware was built from this commit
  bool schedule(size_t i, const String& commit);   // install on the next loop(); commit must match the list
  bool pending();
  void loop();                        // call from loop(); downloads, flashes and restarts
  const String& lastError();
  // progress for the update page: 0 none since the start, 1 downloading, 2 installed (restarting), 3 failed
  int state();
  const String& log();                // lines of the current or last update
  void setServiceHook(void (*hook)());   // called during the download so the web server keeps answering
}

#endif

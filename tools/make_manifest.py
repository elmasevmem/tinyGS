#!/usr/bin/env python3
"""Write <folder>/manifest.json from <folder>/builds.json.

builds.json lists the builds (name, title, commit, date, notes, file); this adds the size and
SHA-256 of each file. The station's "Update from GitHub" page reads manifest.json.
Run from the repository root:  python3 tools/make_manifest.py [folder]   (default lighttracker-plus)
"""
import hashlib, json, os, sys

DIR = sys.argv[1] if len(sys.argv) > 1 else "lighttracker-plus"
with open(os.path.join(DIR, "builds.json")) as f:
    builds = json.load(f)
for b in builds:
    path = os.path.join(DIR, b["file"])
    data = open(path, "rb").read()
    b["size"] = len(data)
    b["sha256"] = hashlib.sha256(data).hexdigest()
with open(os.path.join(DIR, "manifest.json"), "w") as f:
    json.dump({"builds": builds}, f, indent=1)
    f.write("\n")
print("manifest.json: %d builds" % len(builds))

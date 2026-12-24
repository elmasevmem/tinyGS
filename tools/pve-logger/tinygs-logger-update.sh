#!/bin/sh
# Automatic update of the TinyGS logger from GitHub (run by tinygs-logger-update.timer, as root).
# The new script is put in place only if it downloads whole and compiles; if the service does not
# come up with it, the previous script is put back.
set -eu
REPO=elmasevmem/tinyGS
# raw.githubusercontent.com keeps a branch's files cached for about 5 minutes; a file asked for by its
# commit is never stale, so the newest commit of main is asked from the GitHub API first
SHA=$(curl -fsSL --max-time 30 -H "Accept: application/vnd.github.sha" "https://api.github.com/repos/$REPO/commits/main" || true)
case "$SHA" in
    [0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]*) ;;
    *) SHA=main ;;
esac
BASE=https://raw.githubusercontent.com/$REPO/$SHA/tools/pve-logger
DIR=/opt/tinygs-logger
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# the service is up and its pages answer (summary page, packet and console views, a download);
# tried for up to a minute after the restart
works() {
    for i in 1 2 3 4 5 6; do
        sleep 10
        systemctl is-active --quiet tinygs-logger || continue
        python3 - <<'PY' && return 0
import base64, sys, urllib.request
conf = {"WEB_PORT": "8080", "WEB_PASSWORD": ""}
for line in open("/etc/tinygs-logger.conf", encoding="utf-8"):
    line = line.strip()
    if line and not line.startswith("#") and "=" in line:
        k, v = line.split("=", 1)
        conf[k.strip()] = v.strip().strip('"').strip("'")
port = int(conf["WEB_PORT"] or 0)
if not port:
    sys.exit(0)   # no web page: the service running is enough
for path in ("/", "/?day=yesterday", "/view?r=today", "/viewc?r=today", "/packets.json?r=1h", "/packets.csv?r=1h"):
    rq = urllib.request.Request(f"http://127.0.0.1:{port}{path}")
    if conf["WEB_PASSWORD"]:
        rq.add_header("Authorization", "Basic " + base64.b64encode(("tinygs:" + conf["WEB_PASSWORD"]).encode()).decode())
    try:
        with urllib.request.urlopen(rq, timeout=20) as r:
            r.read()
            if r.status != 200:
                sys.exit(1)
    except Exception as ex:
        print(f"{path}: {ex}")
        sys.exit(1)
PY
    done
    return 1
}

curl -fsSL --max-time 120 "$BASE/tinygs_logger.py" -o "$T/tinygs_logger.py"
python3 -m py_compile "$T/tinygs_logger.py"
if ! cmp -s "$T/tinygs_logger.py" "$DIR/tinygs_logger.py"; then
    cp -p "$DIR/tinygs_logger.py" "$DIR/tinygs_logger.py.prev"
    install -m 644 "$T/tinygs_logger.py" "$DIR/tinygs_logger.py"
    systemctl restart tinygs-logger
    if works; then
        echo "logger updated to $(sha256sum "$DIR/tinygs_logger.py" | cut -c1-8)"
    else
        echo "new logger did not start or its pages failed, previous one put back"
        install -m 644 "$DIR/tinygs_logger.py.prev" "$DIR/tinygs_logger.py"
        systemctl restart tinygs-logger
        exit 1
    fi
fi

# this script itself
if curl -fsSL --max-time 60 "$BASE/tinygs-logger-update.sh" -o "$T/update.sh" && sh -n "$T/update.sh" \
   && ! cmp -s "$T/update.sh" "$DIR/update.sh"; then
    install -m 755 "$T/update.sh" "$DIR/update.sh"
    echo "update script updated"
fi

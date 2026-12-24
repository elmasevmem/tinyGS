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

curl -fsSL --max-time 120 "$BASE/tinygs_logger.py" -o "$T/tinygs_logger.py"
python3 -m py_compile "$T/tinygs_logger.py"
if ! cmp -s "$T/tinygs_logger.py" "$DIR/tinygs_logger.py"; then
    cp -p "$DIR/tinygs_logger.py" "$DIR/tinygs_logger.py.prev"
    install -m 644 "$T/tinygs_logger.py" "$DIR/tinygs_logger.py"
    systemctl restart tinygs-logger
    sleep 20
    if systemctl is-active --quiet tinygs-logger; then
        echo "logger updated to $(sha256sum "$DIR/tinygs_logger.py" | cut -c1-8)"
    else
        echo "new logger did not start, previous one put back"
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

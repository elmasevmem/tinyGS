#!/usr/bin/env python3
"""TinyGS station logger: keeps the station's packet log and console on a server (e.g. an LXC on Proxmox VE).

Live:      the station sends every packet and console line over UDP as it happens (syslog-style datagrams).
Complete:  UDP can lose a datagram, so packets are also fetched from the station's own flash log over HTTP
           (/packets.csv?h=N): when a gap in the sequence numbers is seen, at start, and once an hour.
           Rows are kept once (key: time_utc + raw_hex), so the files hold every packet exactly once.
           Until the station sends UDP, the hourly fetch alone keeps the packet files complete.

Datagram (UTF-8, one record each; anything before "tinygs: " is the syslog header and is ignored):
    tinygs: P <boot> <seq> <csv row as in /packets.csv>
    tinygs: C <boot> <seq> <console line as in /console.txt>
    tinygs: H <boot> <seq> p=<last packet seq> c=<last console seq>      (heartbeat, every 60 s)
<boot> is a hex id that changes at every start of the station, <seq> counts from 1 per type and boot.

Files (DATA_DIR): packets-YYYY-MM-DD.csv (UTC day of time_utc, sorted, same columns as the station's CSV),
console-YYYY-MM-DD.txt (day of the line's own time stamp, in the order received), state.json.

Standard library only. Configuration: /etc/tinygs-logger.conf (KEY=VALUE lines), see tinygs-logger.conf.example.
"""
import base64
import csv
import io
import json
import os
import re
import socket
import sys
import threading
import time
import urllib.error
import urllib.request
from datetime import datetime, timezone

CONF_PATH = os.environ.get("TINYGS_LOGGER_CONF", "/etc/tinygs-logger.conf")
DEFAULTS = {
    "LISTEN_ADDR": "0.0.0.0",
    "LISTEN_PORT": "5514",
    "DATA_DIR": "/var/lib/tinygs-logger",
    "ALLOW_FROM": "",          # station IP; empty = accept from anyone
    "BOARD_URL": "",           # e.g. http://192.168.1.50 ; empty = no HTTP fetch (UDP only)
    "BOARD_USER": "admin",
    "BOARD_PASSWORD": "",      # the station's web panel password
    "RECONCILE_MIN": "60",     # fetch the last hours of the station's packet log this often (minutes)
    "GAP_DELAY_S": "60",       # after a gap is seen, wait this long before fetching (more may be missing)
    "KUMA_PUSH_URL": "",       # Uptime Kuma push monitor URL, called when the station is heard (max once a minute)
}

RECORD = re.compile(r"tinygs(?:\[\d+\])?: ([PCH]) ([0-9A-Fa-f]{1,16}) (\d{1,10}) ?(.*)$", re.S)
CONSOLE_TIME = re.compile(r"^(\d{4}-\d{2}-\d{2}) \d{2}:\d{2}:\d{2} ")


def log(msg):
    print(time.strftime("%Y-%m-%d %H:%M:%S ") + msg, flush=True)


def load_conf():
    conf = dict(DEFAULTS)
    try:
        with open(CONF_PATH, encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith("#") or "=" not in line:
                    continue
                k, v = line.split("=", 1)
                conf[k.strip()] = v.strip().strip('"').strip("'")
    except FileNotFoundError:
        log(f"no {CONF_PATH}, using the defaults")
    return conf


class Store:
    """Packet and console files, with the keys already stored (so nothing is written twice)."""

    def __init__(self, data_dir):
        self.dir = data_dir
        os.makedirs(data_dir, exist_ok=True)
        self.lock = threading.Lock()
        self.header = None                 # CSV header line of the station (without CRLF)
        self.cols = None
        self.pkt_keys = {}                 # day -> set of (time_utc, raw_hex)
        self.con_keys = {}                 # day -> set of lines (only lines with a time stamp)
        self.last_pkt_time = 0.0           # epoch of the newest packet stored

    # ---- packets ----
    def _pkt_path(self, day):
        return os.path.join(self.dir, f"packets-{day}.csv")

    def _set_header(self, header):
        header = header.strip("\r\n")
        if self.header is None:
            self.header = header
            self.cols = header.split(",")

    def _load_pkt_day(self, day):
        if day in self.pkt_keys:
            return self.pkt_keys[day]
        keys = set()
        p = self._pkt_path(day)
        if os.path.exists(p):
            with open(p, encoding="utf-8", newline="") as f:
                r = csv.reader(f)
                hdr = next(r, None)
                if hdr:
                    self._set_header(",".join(hdr))
                    it, ir = hdr.index("time_utc"), hdr.index("raw_hex")
                    for row in r:
                        if len(row) > max(it, ir):
                            keys.add((row[it], row[ir]))
        self.pkt_keys[day] = keys
        return keys

    @staticmethod
    def _epoch(t):
        try:
            return datetime.strptime(t[:19], "%Y-%m-%dT%H:%M:%S").replace(tzinfo=timezone.utc).timestamp()
        except ValueError:
            return 0.0

    def add_packets(self, rows):
        """rows: list of CSV lines (strings, no CRLF) in the station's column order. Returns how many were new."""
        if not rows or self.cols is None:
            return 0
        it, ir = self.cols.index("time_utc"), self.cols.index("raw_hex")
        new = {}
        with self.lock:
            for line in rows:
                fields = next(csv.reader([line]), None)
                if not fields or len(fields) <= max(it, ir):
                    continue
                t, raw = fields[it], fields[ir]
                day = t[:10]
                if not re.match(r"\d{4}-\d{2}-\d{2}$", day):
                    continue
                keys = self._load_pkt_day(day)
                if (t, raw) in keys:
                    continue
                keys.add((t, raw))
                new.setdefault(day, []).append((t, line))
                self.last_pkt_time = max(self.last_pkt_time, self._epoch(t))
            for day, items in new.items():
                self._write_day(day, items)
        return sum(len(v) for v in new.values())

    def _write_day(self, day, items):
        p = self._pkt_path(day)
        exists = os.path.exists(p)
        last = ""
        if exists:
            with open(p, "rb") as f:   # newest time in the file: appending keeps the file sorted if not older
                f.seek(0, 2)
                size = f.tell()
                f.seek(max(0, size - 4096))
                tail = f.read().decode("utf-8", "replace").rstrip("\r\n").split("\n")
                if len(tail) > 1 or size <= 4096:
                    last = tail[-1].split(",", 1)[0]
        items.sort()
        if not exists or items[0][0] >= last:
            with open(p, "a", encoding="utf-8", newline="") as f:
                if not exists:
                    f.write(self.header + "\r\n")
                for _, line in items:
                    f.write(line + "\r\n")
            return
        # an older packet (filled in from the station's log): rewrite the day sorted
        with open(p, encoding="utf-8", newline="") as f:
            lines = [l.rstrip("\r\n") for l in f][1:]
        rows = [(l.split(",", 1)[0], l) for l in lines if l] + items
        rows.sort()
        tmp = p + ".tmp"
        with open(tmp, "w", encoding="utf-8", newline="") as f:
            f.write(self.header + "\r\n")
            for _, line in rows:
                f.write(line + "\r\n")
        os.replace(tmp, p)

    def newest_packet_time(self):
        if self.last_pkt_time:
            return self.last_pkt_time
        days = sorted(n[8:18] for n in os.listdir(self.dir) if n.startswith("packets-") and n.endswith(".csv"))
        if days:
            p = self._pkt_path(days[-1])
            with open(p, encoding="utf-8", newline="") as f:
                lines = [l for l in f.read().splitlines() if l]
            if len(lines) > 1:
                self._set_header(lines[0])
                self.last_pkt_time = max(self._epoch(l.split(",", 1)[0]) for l in lines[1:])
        return self.last_pkt_time

    # ---- console ----
    def add_console(self, lines, live):
        """Live lines are all kept; lines fetched from the station only if they carry a time stamp and are new."""
        n = 0
        with self.lock:
            for line in lines:
                line = line.rstrip("\r\n")
                if not line:
                    continue
                m = CONSOLE_TIME.match(line)
                if m:
                    day = m.group(1)
                elif live:
                    day = time.strftime("%Y-%m-%d")
                else:
                    continue
                keys = self._load_con_day(day)
                if m:
                    if line in keys:
                        continue
                    keys.add(line)
                with open(os.path.join(self.dir, f"console-{day}.txt"), "a", encoding="utf-8") as f:
                    f.write(line + "\n")
                n += 1
        return n

    def _load_con_day(self, day):
        if day not in self.con_keys:
            keys = set()
            p = os.path.join(self.dir, f"console-{day}.txt")
            if os.path.exists(p):
                with open(p, encoding="utf-8", errors="replace") as f:
                    keys = {l.rstrip("\n") for l in f if CONSOLE_TIME.match(l)}
            self.con_keys[day] = keys
            for old in sorted(self.con_keys)[:-3]:   # keep the keys of the last 3 days in memory
                del self.con_keys[old]
        return self.con_keys[day]


class Logger:
    def __init__(self, conf):
        self.conf = conf
        self.store = Store(conf["DATA_DIR"])
        self.state_path = os.path.join(conf["DATA_DIR"], "state.json")
        self.seq = {"boot": None, "P": 0, "C": 0}
        self.fetch_at = 0.0                # when to fetch the station's packet log (0 = not planned)
        self.con_fetch = False             # fetch the console too (a console line was lost)
        self.last_heard = 0.0
        self.last_kuma = 0.0
        self.stats = {"udp_packets": 0, "udp_console": 0, "filled_packets": 0, "filled_console": 0,
                      "gaps": 0, "fetch_errors": 0}
        self.pending_rows = []             # packets heard before the CSV header is known
        self.lock = threading.Lock()

    # ---- UDP ----
    def handle(self, data, addr):
        allow = self.conf["ALLOW_FROM"]
        if allow and addr[0] != allow:
            return
        text = data.decode("utf-8", "replace")
        m = RECORD.search(text)
        if not m:
            return
        kind, boot, seq, payload = m.group(1), m.group(2).lower(), int(m.group(3)), m.group(4).rstrip("\r\n")
        now = time.time()
        self.last_heard = now
        with self.lock:
            if boot != self.seq["boot"]:
                if self.seq["boot"] is not None:
                    log(f"station restarted (boot {boot})")
                    self.plan_fetch(console=True)   # what was sent just before the restart may be lost
                self.seq = {"boot": boot, "P": 0, "C": 0}
            if kind == "H":
                hp = re.search(r"p=(\d+)", payload)
                hc = re.search(r"c=(\d+)", payload)
                self.check_gap("P", int(hp.group(1)) if hp else 0, heartbeat=True)
                self.check_gap("C", int(hc.group(1)) if hc else 0, heartbeat=True)
            else:
                self.check_gap(kind, seq)
        if kind == "P":
            if self.store.cols is None:
                with self.lock:
                    self.pending_rows.append(payload)
                self.plan_fetch(soon=True)          # the header comes with the station's CSV
            else:
                self.stats["udp_packets"] += self.store.add_packets([payload])
        elif kind == "C":
            self.stats["udp_console"] += self.store.add_console([payload], live=True)
        self.kuma(now)

    def check_gap(self, kind, seq, heartbeat=False):
        last = self.seq[kind]
        if seq > last + (0 if heartbeat else 1) and (last or seq > 1):
            missing = seq - last - (0 if heartbeat else 1)
            if missing > 0:
                self.stats["gaps"] += 1
                log(f"{'packet' if kind == 'P' else 'console'} records lost on the way: {missing}, filling in from the station")
                self.plan_fetch(console=(kind == "C"))
        if seq > last:
            self.seq[kind] = seq

    def plan_fetch(self, soon=False, console=False):
        delay = 5 if soon else float(self.conf["GAP_DELAY_S"])
        t = time.time() + delay
        if not self.fetch_at or t < self.fetch_at:
            self.fetch_at = t
        self.con_fetch = self.con_fetch or console

    def kuma(self, now):
        url = self.conf["KUMA_PUSH_URL"]
        if not url or now - self.last_kuma < 60:
            return
        self.last_kuma = now
        threading.Thread(target=self._kuma, args=(url,), daemon=True).start()

    @staticmethod
    def _kuma(url):
        try:
            urllib.request.urlopen(url, timeout=10).read()
        except Exception as e:  # noqa: BLE001 - only a notice
            log(f"Uptime Kuma push failed: {e}")

    # ---- HTTP fetch from the station ----
    def get(self, path):
        url = self.conf["BOARD_URL"].rstrip("/") + path
        req = urllib.request.Request(url)
        if self.conf["BOARD_PASSWORD"]:
            tok = base64.b64encode(f"{self.conf['BOARD_USER']}:{self.conf['BOARD_PASSWORD']}".encode()).decode()
            req.add_header("Authorization", "Basic " + tok)
        with urllib.request.urlopen(req, timeout=120) as r:
            return r.read().decode("utf-8", "replace")

    def fetch(self, console):
        newest = self.store.newest_packet_time()
        if newest:
            hours = int((time.time() - newest) // 3600) + 2
            hours = max(2, min(hours, 720))
        else:
            hours = 0   # nothing stored yet: the whole log of the station
        try:
            text = self.get(f"/packets.csv?h={hours}" if hours else "/packets.csv")
            lines = text.splitlines()
            if lines and lines[0].startswith("time_utc,"):
                self.store._set_header(lines[0])
                rows = [l for l in lines[1:] if l]
                with self.lock:
                    rows += self.pending_rows
                    self.pending_rows = []
                n = self.store.add_packets(rows)
                self.stats["filled_packets"] += n
                if n:
                    log(f"packets filled in from the station: {n} (of {len(rows)} in the last {hours or 'all'} h)")
            else:
                raise ValueError("no CSV header in the answer")
            if console:
                text = self.get(f"/console.txt?h={max(hours, 2) if hours else 2}")
                n = self.store.add_console(text.splitlines(), live=False)
                self.stats["filled_console"] += n
                if n:
                    log(f"console lines filled in from the station: {n}")
            return True
        except (urllib.error.URLError, OSError, ValueError) as e:
            self.stats["fetch_errors"] += 1
            log(f"fetch from the station failed: {e}")
            return False

    def fetch_loop(self):
        if not self.conf["BOARD_URL"]:
            log("BOARD_URL not set: UDP only, lost records are not filled in")
            return
        every = max(5, int(self.conf["RECONCILE_MIN"])) * 60
        next_reconcile = time.time() + 10          # at start: fill in what came while the logger was off
        while True:
            now = time.time()
            due = (self.fetch_at and now >= self.fetch_at) or now >= next_reconcile
            if due:
                console = self.con_fetch or now >= next_reconcile
                self.fetch_at, self.con_fetch = 0.0, False
                ok = self.fetch(console)
                next_reconcile = now + (every if ok else 300)
                self.save_state()
            time.sleep(5)

    def save_state(self):
        st = dict(self.stats)
        st["last_heard"] = datetime.fromtimestamp(self.last_heard).isoformat(timespec="seconds") if self.last_heard else None
        st["newest_packet_utc"] = (datetime.fromtimestamp(self.store.last_pkt_time, timezone.utc).isoformat(timespec="seconds")
                                   if self.store.last_pkt_time else None)
        tmp = self.state_path + ".tmp"
        with open(tmp, "w") as f:
            json.dump(st, f, indent=1)
        os.replace(tmp, self.state_path)

    def run(self):
        addr = (self.conf["LISTEN_ADDR"], int(self.conf["LISTEN_PORT"]))
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
        sock.bind(addr)
        log(f"listening on UDP {addr[0]}:{addr[1]}, files in {self.conf['DATA_DIR']}")
        threading.Thread(target=self.fetch_loop, daemon=True).start()
        last_state = 0.0
        while True:
            sock.settimeout(30)
            try:
                data, src = sock.recvfrom(4096)
                self.handle(data, src)
            except socket.timeout:
                pass
            except Exception as e:  # noqa: BLE001 - one bad datagram must not stop the logger
                log(f"datagram skipped: {e}")
            if time.time() - last_state > 60:
                last_state = time.time()
                self.save_state()


if __name__ == "__main__":
    if len(sys.argv) > 1:
        CONF_PATH = sys.argv[1]
    Logger(load_conf()).run()

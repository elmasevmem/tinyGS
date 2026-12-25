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

Web page (WEB_PORT, 8080): summary of today/yesterday per satellite, last packets and console lines, and downloads of
the packets, the console or both (zip) for the last 1 h / 8 h, today, yesterday, 7 days, 30 days or all.

Standard library only. Configuration: /etc/tinygs-logger.conf (KEY=VALUE lines), see tinygs-logger.conf.example.
"""
import base64
import csv
import io
import hashlib
import json
import os
import re
import signal
import socket
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import html
import tempfile
import zipfile
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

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
    "WEB_PORT": "8080",        # summary page and downloads; 0 = off
    "WEB_PASSWORD": "",        # optional: password for the page (user name: tinygs)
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



def fsize(path):
    try:
        return os.path.getsize(path)
    except OSError:   # renamed or removed meanwhile
        return 0

# shown on the page, so an automatic update can be seen
with open(__file__, "rb") as _f:
    SCRIPT_VERSION = hashlib.sha256(_f.read()).hexdigest()[:8]
SCRIPT_TIME = datetime.fromtimestamp(os.path.getmtime(__file__)).strftime("%Y-%m-%d %H:%M")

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
        self.con_last = {}                 # day -> newest time stamp in its file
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
        """Live lines are all kept; lines fetched from the station only if they carry a time stamp and are new.
        Fetched lines older than the day file's newest line are put in their place by time, not at the end."""
        n = 0
        late = {}                                   # day -> fetched lines that belong before the end of the file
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
                    ts = line[:19]
                    if not live and ts < self.con_last.get(day, ""):
                        late.setdefault(day, []).append(line)
                        n += 1
                        continue
                    self.con_last[day] = max(ts, self.con_last.get(day, ""))
                with open(os.path.join(self.dir, f"console-{day}.txt"), "a", encoding="utf-8") as f:
                    f.write(line + "\n")
                n += 1
            for day, new in late.items():
                self._insert_console(day, new)
        return n

    def _sort_console(self, p, lines):
        """Order a day file by time; start-up lines without a time stamp go with the next line that has one."""
        groups, held = [], []
        for line in lines:
            if CONSOLE_TIME.match(line):
                groups.append((line[:19], held + [line]))
                held = []
            else:
                held.append(line)
        groups.sort(key=lambda g: g[0])   # stable
        out = [l for _, g in groups for l in g] + held
        fd, tmp = tempfile.mkstemp(dir=self.dir, suffix=".tmp")
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write("\n".join(out) + "\n")
        os.replace(tmp, p)

    def _insert_console(self, day, new):
        """Merge lines into the day file by time; lines without a time stamp (start-up lines) stay just before
        the next line that has one."""
        p = os.path.join(self.dir, f"console-{day}.txt")
        with open(p, encoding="utf-8", errors="replace") as f:
            old = f.read().splitlines()
        new = sorted(new, key=lambda l: l[:19])   # stable: lines of the same second keep their order
        out, i, held = [], 0, []
        for line in old:
            if not CONSOLE_TIME.match(line):
                held.append(line)
                continue
            while i < len(new) and new[i][:19] < line[:19]:
                out.append(new[i])
                i += 1
            out += held + [line]
            held = []
        out += new[i:] + held
        fd, tmp = tempfile.mkstemp(dir=self.dir, suffix=".tmp")
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write("\n".join(out) + "\n")
        os.replace(tmp, p)

    def _load_con_day(self, day):
        if day not in self.con_keys:
            keys = set()
            p = os.path.join(self.dir, f"console-{day}.txt")
            if os.path.exists(p):
                with open(p, encoding="utf-8", errors="replace") as f:
                    lines = f.read().splitlines()
                stamps = [l[:19] for l in lines if CONSOLE_TIME.match(l)]
                if any(a > b for a, b in zip(stamps, stamps[1:])):
                    self._sort_console(p, lines)   # written out of order by an older logger
                keys = {l for l in lines if CONSOLE_TIME.match(l)}
            self.con_last[day] = max((k[:19] for k in keys), default="")
            self.con_keys[day] = keys
            for old in sorted(self.con_keys)[:-3]:   # keep the keys of the last 3 days in memory
                del self.con_keys[old]
                self.con_last.pop(old, None)
        return self.con_keys[day]


class Logger:
    def __init__(self, conf):
        self.conf = conf
        self.store = Store(conf["DATA_DIR"])
        self.state_path = os.path.join(conf["DATA_DIR"], "state.json")
        self.seq = {"boot": None, "P": 0, "C": 0}
        self.fresh = {"P": True, "C": True}
        self.fetch_at = 0.0                # when to fetch the station's packet log (0 = not planned)
        self.con_fetch = False             # fetch the console too (a console line was lost)
        self.last_heard = 0.0
        self.last_kuma = 0.0
        self.stats = {"udp_packets": 0, "udp_console": 0, "filled_packets": 0, "filled_console": 0,
                      "gaps": 0, "fetch_errors": 0}
        self.pending_rows = []             # packets heard before the CSV header is known
        self.lock = threading.Lock()
        self.load_state()

    def load_state(self):
        """Counters and the last time the station was heard go on across restarts of the logger."""
        try:
            with open(self.state_path) as f:
                st = json.load(f)
        except (OSError, ValueError):
            return
        for k in self.stats:
            if isinstance(st.get(k), int):
                self.stats[k] = st[k]
        if st.get("last_fetch_ok"):
            self.stats["last_fetch_ok"] = st["last_fetch_ok"]
        try:
            self.last_heard = datetime.fromisoformat(st["last_heard"]).timestamp() if st.get("last_heard") else 0.0
        except (TypeError, ValueError):
            pass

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
        if self.fresh[kind]:
            # first record of this kind since the logger started: its number is where the station is, not a gap
            # (what came while the logger was off is fetched at start)
            self.fresh[kind] = False
            self.seq[kind] = seq
            return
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
                self.stats["last_fetch_ok"] = datetime.now().isoformat(timespec="seconds")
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
        def stop(signum, frame):   # systemctl stop / restart: keep the counters
            self.save_state()
            sys.exit(0)
        signal.signal(signal.SIGTERM, stop)
        if int(self.conf["WEB_PORT"]):
            threading.Thread(target=Web(self).serve, daemon=True).start()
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


# ---------------------------------------------------------------- web page: summary and downloads

RANGES = [("1h", "Last 1 h"), ("8h", "Last 8 h"), ("today", "Today"), ("yesterday", "Yesterday"),
          ("7d", "Last 7 days"), ("30d", "Last 30 days"), ("all", "All")]


def range_bounds(name):
    """(start, end) as local naive datetimes; None = open."""
    now = datetime.now()
    midnight = now.replace(hour=0, minute=0, second=0, microsecond=0)
    return {
        "1h": (now - timedelta(hours=1), None),
        "8h": (now - timedelta(hours=8), None),
        "today": (midnight, None),
        "yesterday": (midnight - timedelta(days=1), midnight),
        "7d": (now - timedelta(days=7), None),
        "30d": (now - timedelta(days=30), None),
        "all": (None, None),
    }.get(name)


def in_range(t, start, end):
    return (start is None or t >= start) and (end is None or t < end)


def utc_to_local(t):
    """'2026-12-24T13:35:02.311Z' -> local naive datetime (None if it does not parse)."""
    try:
        return datetime.strptime(t[:19], "%Y-%m-%dT%H:%M:%S").replace(tzinfo=timezone.utc).astimezone().replace(tzinfo=None)
    except ValueError:
        return None


def day_files(data_dir, prefix, ext, start, end):
    """The day files that can hold lines of [start, end) (one day of margin: packet files are UTC days)."""
    out = []
    for n in sorted(os.listdir(data_dir)):
        if not (n.startswith(prefix) and n.endswith(ext)):
            continue
        try:
            d = datetime.strptime(n[len(prefix):len(prefix) + 10], "%Y-%m-%d")
        except ValueError:
            continue
        if start is not None and d + timedelta(days=2) < start:
            continue
        if end is not None and d - timedelta(days=1) > end:
            continue
        out.append(os.path.join(data_dir, n))
    return out


def packet_lines(data_dir, start, end):
    """Header, then the CSV lines of the packets in [start, end), oldest first."""
    header = None
    for p in day_files(data_dir, "packets-", ".csv", start, end):
        with open(p, encoding="utf-8", newline="") as f:
            first = f.readline().rstrip("\r\n")
            if header is None:
                header = first
                yield header
            for line in f:
                line = line.rstrip("\r\n")
                t = utc_to_local(line[:24])
                if t and in_range(t, start, end):
                    yield line


def console_lines(data_dir, start, end):
    for p in day_files(data_dir, "console-", ".txt", start, end):
        last = None
        with open(p, encoding="utf-8", errors="replace") as f:
            for line in f:
                line = line.rstrip("\n")
                if CONSOLE_TIME.match(line):
                    try:
                        last = datetime.strptime(line[:19], "%Y-%m-%d %H:%M:%S")
                    except ValueError:
                        pass
                if last is None:   # lines before the first time stamp of the day: by the file's day
                    last = datetime.strptime(os.path.basename(p)[8:18], "%Y-%m-%d")
                if in_range(last, start, end):
                    yield line


def day_summary(data_dir, day_start):
    """Per satellite of one local day: good, CRC errors, filtered, best SNR, highest elevation, last time."""
    sats, tot = {}, {"good": 0, "crc": 0, "filtered": 0}
    rows = packet_lines(data_dir, day_start, day_start + timedelta(days=1))
    header = next(rows, None)
    if header is None:
        return sats, tot
    cols = header.split(",")
    for row in csv.reader(rows):
        r = dict(zip(cols, row))
        name = r.get("satellite", "?")
        if name.startswith("Tianqi"):
            name = "Tianqi"
        s = sats.setdefault(name, {"good": 0, "crc": 0, "filtered": 0, "snr": None, "el": None, "last": ""})
        bad = r.get("crc_error") in ("1", "true", "True")
        filt = r.get("filtered") in ("1", "true", "True")
        k = "crc" if bad else ("filtered" if filt else "good")
        s[k] += 1
        tot[k] += 1
        try:
            if not bad:
                v = float(r.get("snr_db", ""))
                s["snr"] = v if s["snr"] is None else max(s["snr"], v)
            e = float(r.get("elevation_deg", ""))
            s["el"] = e if s["el"] is None else max(s["el"], e)
        except ValueError:
            pass
        s["last"] = r.get("time_utc", "")
    return sats, tot


PAGE_CSS = """body{font-family:system-ui,sans-serif;margin:0;padding:12px;background:#f4f4f4;color:#222}
.c{background:#fff;border-radius:8px;padding:12px;margin:0 auto 12px;max-width:900px;box-shadow:0 1px 3px #0002}
h1{font-size:1.3em;margin:4px auto 12px;max-width:900px}h2{font-size:1.05em;margin:0 0 8px}
table{border-collapse:collapse;width:100%;font-size:.9em}td,th{padding:3px 6px;text-align:right;border-bottom:1px solid #eee}
td:first-child,th:first-child{text-align:left}.k td{text-align:left}.k td:first-child{color:#666;width:45%}
a.b{display:inline-block;margin:2px;padding:5px 9px;border-radius:5px;background:#1d6fb8;color:#fff;text-decoration:none;font-size:.85em}
a.z{background:#2a7d2e}td a{color:#1d6fb8;text-decoration:none}a.b{color:#fff!important}.bad{color:#c62828}.ok{color:#2a7d2e}.m{color:#666;font-size:.85em}
pre{white-space:pre-wrap;font-size:.78em;max-height:22em;overflow:auto;background:#111;color:#ddd;padding:8px;border-radius:6px}
@media(prefers-color-scheme:dark){body{background:#1b1b1b;color:#ddd}.c{background:#262626}td a{color:#8ab4f8}td,th{border-color:#333}.k td:first-child,.m{color:#999}}"""

VIEW_HTML = r"""<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>TinyGS packets</title><style>
body{font-family:system-ui,sans-serif;margin:0;padding:10px;background:#f4f4f4;color:#222;font-size:14px}
a{color:#1d6fb8}.bar{display:flex;flex-wrap:wrap;gap:6px;align-items:center;margin-bottom:8px}
select,input,button{font:inherit;padding:4px 6px;border:1px solid #bbb;border-radius:5px;background:#fff;color:inherit}
button.on{background:#1d6fb8;color:#fff;border-color:#1d6fb8}
.wrap{overflow-x:auto;background:#fff;border-radius:8px;box-shadow:0 1px 3px #0002}
table{border-collapse:collapse;width:100%;font-size:.85em}th,td{padding:3px 6px;border-bottom:1px solid #eee;white-space:nowrap;text-align:right}
th{position:sticky;top:0;background:#e9eef3;cursor:pointer;user-select:none}th:nth-child(2),td:nth-child(2),th:nth-child(3),td:nth-child(3){text-align:left}
tr.r:hover{background:#eef5ff;cursor:pointer}.bad{color:#c62828}.ok{color:#2a7d2e}.fl{color:#b26a00}.m{color:#666;font-size:.85em}
td.hex{white-space:normal;word-break:break-all;text-align:left;font-family:monospace;font-size:.95em;background:#fafafa}
@media(prefers-color-scheme:dark){body{background:#1b1b1b;color:#ddd}select,input,button{background:#2a2a2a;border-color:#444}
.wrap{background:#262626}th{background:#333}td,th{border-color:#333}tr.r:hover{background:#2f3a46}td.hex{background:#1f1f1f}.m{color:#999}}
</style></head><body>
<div class="bar"><a href="/">&larr; Summary</a> <b>Packets</b> <span id="rng"></span></div>
<div class="bar">
<select id="sat"></select>
<select id="st"><option value="">all</option><option value="good">good CRC</option><option value="crc">CRC error</option><option value="filt">filtered</option><option value="notsent">not sent</option></select>
<select id="md"><option value="">LoRa + FSK</option><option>LoRa</option><option>FSK</option></select>
<input id="q" placeholder="search (name, hex)" size="16">
<button id="csv">CSV of this view</button>
</div>
<div class="bar m" id="sum">Loading&hellip;</div>
<div class="wrap"><table><thead><tr id="hd"></tr></thead><tbody id="tb"></tbody></table></div>
<div class="bar" id="pg"></div>
<script>
var RANGES=[["1h","1 h"],["8h","8 h"],["today","Today"],["yesterday","Yesterday"],["7d","7 days"],["30d","30 days"],["all","All"]];
var P=new URLSearchParams(location.search),R=P.get('r')||'today',COLS=[],ROWS=[],VIEW=[],sortK='t',sortD=-1,page=0,PER=200,open=-1;
var SHOW=[["t","Time"],["satellite","Satellite"],["mode","Mode"],["frequency_mhz","MHz"],["rssi_dbm","RSSI"],["snr_db","SNR"],
["frequency_error_hz","FE"],["doppler_hz","Doppler"],["st","Status"],["raw_bytes","Bytes"],["elevation_deg","El"],["azimuth_deg","Az"],["distance_km","km"]];
var NUM={frequency_mhz:1,rssi_dbm:1,snr_db:1,frequency_error_hz:1,doppler_hz:1,raw_bytes:1,elevation_deg:1,azimuth_deg:1,distance_km:1};
function esc(s){return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;');}
function rngBar(){var h='';RANGES.forEach(function(x){h+='<button class="'+(x[0]==R?'on':'')+'" onclick="go(\''+x[0]+'\')">'+x[1]+'</button> ';});document.getElementById('rng').innerHTML=h;}
function go(r){P.set('r',r);location.search=P.toString();}
function pad(n){return ('0'+n).slice(-2);}
function loc(t){var d=new Date(t);return isNaN(d)?t:pad(d.getDate())+'.'+pad(d.getMonth()+1)+' '+pad(d.getHours())+':'+pad(d.getMinutes())+':'+pad(d.getSeconds());}
function status(o){if(o.crc_error=='1')return 'crc';if(o.filtered=='1')return 'filt';if(o.sent_to_tinygs=='0')return 'notsent';return 'good';}
fetch('/packets.json?r='+R).then(function(r){return r.json();}).then(function(d){
 COLS=d.cols;ROWS=d.rows.map(function(a){var o={};for(var i=0;i<COLS.length;i++)o[COLS[i]]=a[i]||'';o.t=o.time_utc;o.st=status(o);return o;});
 var c={},tq=0;ROWS.forEach(function(o){c[o.satellite]=(c[o.satellite]||0)+1;if(o.satellite.indexOf('Tianqi')==0)tq++;});
 var names=Object.keys(c).sort(function(a,b){return c[b]-c[a]||a.localeCompare(b);});
 var h='<option value="">all satellites ('+ROWS.length+')</option>';if(tq)h+='<option value="Tianqi*">Tianqi, all ('+tq+')</option>';
 names.forEach(function(n){h+='<option value="'+esc(n)+'">'+esc(n)+' ('+c[n]+')</option>';});
 var s=document.getElementById('sat');s.innerHTML=h;if(P.get('sat'))s.value=P.get('sat');
 apply();}).catch(function(e){document.getElementById('sum').textContent='Could not load: '+e;});
function apply(){
 var sat=document.getElementById('sat').value,st=document.getElementById('st').value,md=document.getElementById('md').value,q=document.getElementById('q').value.trim().toUpperCase();
 VIEW=ROWS.filter(function(o){
  if(sat=='Tianqi*'){if(o.satellite.indexOf('Tianqi')!=0)return false;}else if(sat&&o.satellite!=sat)return false;
  if(st&&o.st!=st)return false;if(md&&o.mode!=md)return false;
  if(q&&o.satellite.toUpperCase().indexOf(q)<0&&o.raw_hex.indexOf(q)<0&&o.data_hex.indexOf(q)<0)return false;return true;});
 VIEW.sort(function(a,b){var x=a[sortK],y=b[sortK];if(NUM[sortK]){x=parseFloat(x);y=parseFloat(y);if(isNaN(x))x=-1e9;if(isNaN(y))y=-1e9;}return (x<y?-1:x>y?1:0)*sortD;});
 var n={good:0,crc:0,filt:0,notsent:0},snr=[];VIEW.forEach(function(o){n[o.st]++;if(o.st!='crc'&&o.snr_db!=='')snr.push(parseFloat(o.snr_db));});
 snr.sort(function(a,b){return a-b;});
 document.getElementById('sum').innerHTML=VIEW.length+' packets: <span class="ok">'+n.good+' good</span>, <span class="bad">'+n.crc+' CRC errors</span>, <span class="fl">'+n.filt+' filtered</span>'+(n.notsent?', '+n.notsent+' not sent':'')+
  (snr.length?' &middot; SNR median '+snr[snr.length>>1].toFixed(1)+', best '+snr[snr.length-1].toFixed(1):'')+' &middot; click a row for its bytes';
 page=0;open=-1;draw();}
function draw(){
 var h='';SHOW.forEach(function(c){h+='<th onclick="srt(\''+c[0]+'\')">'+c[1]+(sortK==c[0]?(sortD<0?' &darr;':' &uarr;'):'')+'</th>';});document.getElementById('hd').innerHTML=h;
 var b='',a=page*PER,e=Math.min(VIEW.length,a+PER);
 for(var i=a;i<e;i++){var o=VIEW[i];b+='<tr class="r" onclick="tog('+i+')">';
  SHOW.forEach(function(c){var v=o[c[0]];if(c[0]=='t')v=loc(v);else if(c[0]=='st')v='<span class="'+(o.st=='crc'?'bad':o.st=='filt'?'fl':'ok')+'">'+(o.st=='crc'?'CRC':o.st=='filt'?'filtered':o.st=='notsent'?'not sent':'ok')+'</span>';else v=esc(v);b+='<td>'+v+'</td>';});
  b+='</tr>';
  if(i==open){var d='<b>raw</b> '+esc(o.raw_hex);if(o.data_hex)d+='<br><b>data</b> '+esc(o.data_hex);
   d+='<br><span class="m">'+COLS.filter(function(k){return k.indexOf('_hex')<0;}).map(function(k){return esc(k)+'='+esc(o[k]);}).join(' &middot; ')+'</span>';
   b+='<tr><td class="hex" colspan="'+SHOW.length+'">'+d+'</td></tr>';}}
 document.getElementById('tb').innerHTML=b||'<tr><td colspan="'+SHOW.length+'" style="text-align:center">No packets</td></tr>';
 var pages=Math.ceil(VIEW.length/PER),p='';if(pages>1){p+='Page ';for(var k=0;k<pages;k++)p+='<button class="'+(k==page?'on':'')+'" onclick="pg('+k+')">'+(k+1)+'</button> ';}
 document.getElementById('pg').innerHTML=p;}
function srt(k){if(sortK==k)sortD=-sortD;else{sortK=k;sortD=(k=='t'||NUM[k])?-1:1;}apply();}
function tog(i){open=open==i?-1:i;draw();}
function pg(k){page=k;open=-1;draw();scrollTo(0,0);}
['sat','st','md'].forEach(function(id){document.getElementById(id).onchange=apply;});
var qt;document.getElementById('q').oninput=function(){clearTimeout(qt);qt=setTimeout(apply,250);};
document.getElementById('csv').onclick=function(){
 var lines=[COLS.join(',')];VIEW.forEach(function(o){lines.push(COLS.map(function(k){return o[k];}).join(','));});
 var a=document.createElement('a');a.href=URL.createObjectURL(new Blob([lines.join('\r\n')+'\r\n'],{type:'text/csv'}));a.download='tinygs-packets-view.csv';a.click();};
rngBar();
</script></body></html>
"""

VIEWC_HTML = r"""<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>TinyGS console</title><style>
body{font-family:system-ui,sans-serif;margin:0;padding:10px;background:#f4f4f4;color:#222;font-size:14px}
a{color:#1d6fb8}.bar{display:flex;flex-wrap:wrap;gap:6px;align-items:center;margin-bottom:8px}
input,button,select{font:inherit;padding:4px 6px;border:1px solid #bbb;border-radius:5px;background:#fff;color:inherit}
button.on{background:#1d6fb8;color:#fff;border-color:#1d6fb8}.m{color:#666;font-size:.85em}
pre{white-space:pre-wrap;word-break:break-word;font-size:.8em;background:#111;color:#ddd;padding:8px;border-radius:6px;margin:0}
mark{background:#806600;color:#fff}.e{color:#ff7b72}.p{color:#7ee787}
@media(prefers-color-scheme:dark){body{background:#1b1b1b;color:#ddd}input,button,select{background:#2a2a2a;border-color:#444}.m{color:#999}}
</style></head><body>
<div class="bar"><a href="/">&larr; Summary</a> <b>Console</b> <span id="rng"></span></div>
<div class="bar"><input id="q" placeholder="search, e.g. Doppler retunes" size="28">
<select id="k"><option value="">all lines</option><option value="PKT">packets (PKT)</option><option value="err">errors, failed, lost</option><option value="sel">satellite selection</option><option value="mqtt">MQTT, WiFi</option></select>
<label><input type="checkbox" id="rev"> newest first</label></div>
<div class="bar m" id="sum">Loading&hellip;</div><pre id="out"></pre>
<script>
var RANGES=[["1h","1 h"],["8h","8 h"],["today","Today"],["yesterday","Yesterday"],["7d","7 days"],["30d","30 days"],["all","All"]];
var P=new URLSearchParams(location.search),R=P.get('r')||'today',L=[];
var KIND={PKT:/ PKT /,err:/error|fail|lost|Brownout|restart/i,sel:/Switching|Keeping|Leaving|Taking up|Listen/,mqtt:/MQTT|WiFi/};
function esc(s){return s.replace(/&/g,'&amp;').replace(/</g,'&lt;');}
var h='';RANGES.forEach(function(x){h+='<button class="'+(x[0]==R?'on':'')+'" onclick="P.set(\'r\',\''+x[0]+'\');location.search=P.toString()">'+x[1]+'</button> ';});
document.getElementById('rng').innerHTML=h;
fetch('/console.txt?r='+R).then(function(r){return r.text();}).then(function(t){L=t.split('\n').filter(function(l){return l&&l.indexOf('Generated OTP')<0;});apply();});
function apply(){
 var q=document.getElementById('q').value.trim(),k=KIND[document.getElementById('k').value],ql=q.toLowerCase();
 var v=L.filter(function(l){return (!k||k.test(l))&&(!q||l.toLowerCase().indexOf(ql)>=0);});
 if(document.getElementById('rev').checked)v=v.slice().reverse();
 var shown=v.slice(0,5000),re=q?new RegExp(q.replace(/[.*+?^${}()|[\]\\]/g,'\\$&'),'gi'):null;
 document.getElementById('sum').textContent=v.length+' of '+L.length+' lines'+(v.length>5000?' (first 5000 shown; narrow the search)':'');
 document.getElementById('out').innerHTML=shown.map(function(l){var s=esc(l);if(re)s=s.replace(re,function(m){return '<mark>'+m+'</mark>';});
  return / PKT .*CRC error|error|failed/i.test(l)?'<span class="e">'+s+'</span>':/ PKT .*CRC ok/.test(l)?'<span class="p">'+s+'</span>':s;}).join('\n');}
var t;document.getElementById('q').oninput=function(){clearTimeout(t);t=setTimeout(apply,250);};
document.getElementById('k').onchange=apply;document.getElementById('rev').onchange=apply;
</script></body></html>
"""


class Web:
    def __init__(self, logger):
        self.lg = logger
        self.dir = logger.conf["DATA_DIR"]

    def serve(self):
        web = self

        class H(BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_GET(self):
                try:
                    web.route(self)
                except (BrokenPipeError, ConnectionResetError):
                    pass

        port = int(self.lg.conf["WEB_PORT"])
        srv = ThreadingHTTPServer(("0.0.0.0", port), H)
        log(f"web page on http://<this host>:{port}/")
        srv.serve_forever()

    def route(self, h):
        pw = self.lg.conf["WEB_PASSWORD"]
        if pw:
            tok = "Basic " + base64.b64encode(f"tinygs:{pw}".encode()).decode()
            if h.headers.get("Authorization") != tok:
                h.send_response(401)
                h.send_header("WWW-Authenticate", 'Basic realm="tinygs-logger"')
                h.end_headers()
                return
        u = urlparse(h.path)
        q = {k: v[0] for k, v in parse_qs(u.query).items()}
        rng = q.get("r", "today")
        if u.path in ("/view", "/viewc"):
            b = (VIEW_HTML if u.path == "/view" else VIEWC_HTML).encode()
            h.send_response(200)
            h.send_header("Content-Type", "text/html; charset=utf-8")
            h.send_header("Content-Length", str(len(b)))
            h.end_headers()
            h.wfile.write(b)
        elif u.path == "/packets.json" and range_bounds(rng):
            self.packets_json(h, rng)
        elif u.path == "/":
            self.page(h, q.get("day", "today"))
        elif u.path in ("/packets.csv", "/console.txt", "/both.zip") and range_bounds(rng):
            self.download(h, u.path, rng)
        else:
            h.send_response(404)
            h.end_headers()

    def packets_json(self, h, rng):
        """{"cols": [...], "rows": [[...], ...]} for the viewer page."""
        start, end = range_bounds(rng)
        lines = packet_lines(self.dir, start, end)
        header = next(lines, None)
        h.send_response(200)
        h.send_header("Content-Type", "application/json")
        h.send_header("Cache-Control", "no-store")
        h.end_headers()
        cols = header.split(",") if header else []
        h.wfile.write(('{"cols":' + json.dumps(cols) + ',"rows":[').encode())
        first, buf = True, []
        for row in csv.reader(lines):
            buf.append(("" if first else ",") + json.dumps(row))
            first = False
            if len(buf) >= 500:
                h.wfile.write("".join(buf).encode())
                buf = []
        h.wfile.write(("".join(buf) + "]}").encode())

    def download(self, h, path, rng):
        start, end = range_bounds(rng)
        stamp = datetime.now().strftime("%Y%m%d-%H%M")
        if path == "/both.zip":
            with tempfile.SpooledTemporaryFile(max_size=8 << 20) as tmp:
                with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as z:
                    def entry(name):
                        zi = zipfile.ZipInfo(name, datetime.now().timetuple()[:6])
                        zi.compress_type = zipfile.ZIP_DEFLATED
                        return z.open(zi, "w")
                    with entry(f"tinygs-packets-{rng}-{stamp}.csv") as f:
                        for line in packet_lines(self.dir, start, end):
                            f.write((line + "\r\n").encode())
                    with entry(f"tinygs-console-{rng}-{stamp}.txt") as f:
                        for line in console_lines(self.dir, start, end):
                            f.write((line + "\n").encode())
                size = tmp.tell()
                tmp.seek(0)
                h.send_response(200)
                h.send_header("Content-Type", "application/zip")
                h.send_header("Content-Length", str(size))
                h.send_header("Content-Disposition", f'attachment; filename="tinygs-{rng}-{stamp}.zip"')
                h.end_headers()
                while True:
                    b = tmp.read(65536)
                    if not b:
                        break
                    h.wfile.write(b)
            return
        csvfile = path == "/packets.csv"
        h.send_response(200)
        h.send_header("Content-Type", "text/csv; charset=utf-8" if csvfile else "text/plain; charset=utf-8")
        name = f"tinygs-packets-{rng}-{stamp}.csv" if csvfile else f"tinygs-console-{rng}-{stamp}.txt"
        h.send_header("Content-Disposition", f'attachment; filename="{name}"')
        h.end_headers()
        lines = packet_lines(self.dir, start, end) if csvfile else console_lines(self.dir, start, end)
        buf = []
        for line in lines:
            buf.append(line + ("\r\n" if csvfile else "\n"))
            if len(buf) >= 500:
                h.wfile.write("".join(buf).encode())
                buf = []
        h.wfile.write("".join(buf).encode())

    def page(self, h, which):
        e = html.escape
        st = dict(self.lg.stats)
        now = time.time()
        heard = self.lg.last_heard
        newest = self.lg.store.newest_packet_time()
        midnight = datetime.now().replace(hour=0, minute=0, second=0, microsecond=0)
        day = midnight - timedelta(days=1) if which == "yesterday" else midnight
        sats, tot = day_summary(self.dir, day)

        def ago(t):
            if not t:
                return "never"
            s = int(now - t)
            return f"{s} s ago" if s < 120 else (f"{s // 60} min ago" if s < 7200 else f"{s // 3600} h ago")

        size = sum(fsize(os.path.join(self.dir, n)) for n in os.listdir(self.dir) if n.endswith((".csv", ".txt")))
        days = sorted(n[8:18] for n in os.listdir(self.dir) if n.startswith("packets-") and n.endswith(".csv"))
        o = [f"<!DOCTYPE html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
             f"<title>TinyGS logger</title><style>{PAGE_CSS}</style></head><body>"
             "<h1>TinyGS logger</h1>"]
        udp_ok = heard and now - heard < 180
        o.append("<div class='c' id='p1'><h2>Station</h2><table class='k'>")
        o.append(f"<tr><td>Heard over UDP</td><td class='{'ok' if udp_ok else 'bad'}'>{ago(heard)}</td></tr>")
        o.append(f"<tr><td>Newest packet</td><td>{ago(newest)}</td></tr>")
        o.append(f"<tr><td>Last fill-in from the station</td><td>{e(str(st.get('last_fetch_ok') or 'not yet'))}"
                 f"{' &middot; <span class=bad>' + str(st['fetch_errors']) + ' failed</span>' if st.get('fetch_errors') else ''}</td></tr>")
        o.append(f"<tr><td>Totals</td><td>{st['udp_packets']} packets over UDP, {st['filled_packets']} filled in "
                 f"from the station, {st['gaps']} gaps</td></tr>")
        o.append(f"<tr><td>Stored</td><td>{len(days)} days ({e(days[0]) if days else '-'} &ndash; {e(days[-1]) if days else '-'}), "
                 f"{size / 1048576:.1f} MB</td></tr>")
        o.append(f"<tr><td>Logger script</td><td>{SCRIPT_VERSION} &middot; installed {e(SCRIPT_TIME)}</td></tr></table></div>")

        o.append("<div class='c'><h2>Download</h2><table><tr><th></th>" + "".join(f"<th>{e(l)}</th>" for _, l in RANGES) + "</tr>")
        o.append("<tr><td><b>View</b></td>" + "".join(f"<td><a class='b' style='background:#6a4fb3' href='/view?r={k}'>Pkts</a>"
                                                       f"<a class='b' style='background:#555' href='/viewc?r={k}'>Con</a></td>" for k, _ in RANGES) + "</tr>")
        for path, label, cls in (("/both.zip", "Both (zip)", "b z"), ("/packets.csv", "Packets", "b"), ("/console.txt", "Console", "b")):
            o.append(f"<tr><td>{label}</td>" + "".join(f"<td><a class='{cls}' href='{path}?r={k}'>&darr;</a></td>" for k, _ in RANGES) + "</tr>")
        o.append("</table><div class='m'>View: the packets (filter by satellite, status, mode; sort by any column; tap a row for its "
                 "bytes) or the console (search) in the browser. Both (zip): the packets and the console of the same time, in one file to send.</div></div>")

        other = "today" if which == "yesterday" else "yesterday"
        o.append(f"<div class='c' id='p2'><h2>{'Yesterday' if which == 'yesterday' else 'Today'}: {sum(tot.values())} packets, "
                 f"<span class='ok'>{tot['good']} good</span>, <span class='bad'>{tot['crc']} CRC errors</span>, "
                 f"{tot['filtered']} filtered, {len(sats)} satellites</h2>"
                 f"<a class='b' href='/?day={other}'>{other.capitalize()}</a>")
        o.append("<table><tr><th>Satellite</th><th>Good</th><th>CRC</th><th>Filt.</th><th>Best SNR</th><th>Max el</th><th>Last</th></tr>")
        for name, s in sorted(sats.items(), key=lambda x: (-x[1]["good"], -x[1]["crc"], x[0])):
            last = utc_to_local(s["last"])
            sat_q = "Tianqi*" if name == "Tianqi" else name
            o.append(f"<tr><td><a href='/view?r={which}&amp;sat={e(urllib.parse.quote(sat_q))}'>{e(name)}</a></td><td>{s['good']}</td><td>{s['crc'] or ''}</td><td>{s['filtered'] or ''}</td>"
                     f"<td>{'' if s['snr'] is None else format(s['snr'], '.1f')}</td>"
                     f"<td>{'' if s['el'] is None else format(s['el'], '.0f') + '&deg;'}</td>"
                     f"<td>{last.strftime('%H:%M') if last else ''}</td></tr>")
        o.append("</table></div>")

        rows = list(packet_lines(self.dir, datetime.now() - timedelta(days=2), None))
        if len(rows) > 1:
            cols = rows[0].split(",")
            o.append("<div class='c' id='p3'><h2>Last packets</h2><table><tr><th>Time</th><th>Satellite</th><th>Mode</th>"
                     "<th>RSSI</th><th>SNR</th><th>Bytes</th><th></th></tr>")
            for row in reversed(list(csv.reader(rows[-15:]))):
                r = dict(zip(cols, row))
                t = utc_to_local(r.get("time_utc", ""))
                bad = r.get("crc_error") in ("1", "true", "True")
                filt = r.get("filtered") in ("1", "true", "True")
                o.append(f"<tr><td>{t.strftime('%d.%m %H:%M:%S') if t else ''}</td><td>{e(r.get('satellite', ''))}</td>"
                         f"<td>{e(r.get('mode', ''))}</td><td>{e(r.get('rssi_dbm', ''))}</td><td>{e(r.get('snr_db', ''))}</td>"
                         f"<td>{e(r.get('raw_bytes', ''))}</td><td class='{'bad' if bad else 'ok'}'>"
                         f"{'CRC' if bad else ('filtered' if filt else 'ok')}</td></tr>")
            o.append("</table></div>")

        con = list(console_lines(self.dir, datetime.now() - timedelta(hours=6), None))[-40:]
        con = [l for l in con if "Generated OTP" not in l]
        o.append("<div class='c' id='p4'><h2>Console (last lines)</h2><pre>" + e("\n".join(con) or "nothing yet") + "</pre></div>")
        o.append(f"<div class='m' style='text-align:center' id='p5'>Updated {datetime.now():%H:%M:%S} &middot; every 5 s while the page is open</div>")
        # live update: the sections are fetched again every 5 s (not while the tab is hidden) and swapped in place
        o.append("<script>(function(){var busy=0;function up(){if(busy||document.hidden)return;busy=1;"
                 "fetch(location.href,{cache:'no-store'}).then(function(r){return r.text();}).then(function(t){"
                 "var d=new DOMParser().parseFromString(t,'text/html');['p1','p2','p3','p4','p5'].forEach(function(id){"
                 "var a=document.getElementById(id),b=d.getElementById(id);if(!a||!b)return;"
                 "var pre=a.querySelector('pre'),atEnd=pre&&pre.scrollTop+pre.clientHeight>=pre.scrollHeight-4;"
                 "a.innerHTML=b.innerHTML;var np=a.querySelector('pre');if(np&&(atEnd||!pre))np.scrollTop=np.scrollHeight;});"
                 "}).catch(function(){}).then(function(){busy=0;});}"
                 "var p=document.querySelector('#p4 pre');if(p)p.scrollTop=p.scrollHeight;"
                 "setInterval(up,5000);document.addEventListener('visibilitychange',up);})();</script></body></html>")
        b = "".join(o).encode()
        h.send_response(200)
        h.send_header("Content-Type", "text/html; charset=utf-8")
        h.send_header("Content-Length", str(len(b)))
        h.end_headers()
        h.wfile.write(b)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        CONF_PATH = sys.argv[1]
    Logger(load_conf()).run()

#!/usr/bin/env python3
"""
Apple Music -> ESP32-S3 now-playing bridge.

Polls Music.app on this Mac and pushes the current track (plus resized album
art) to the board over WiFi. Uses only the Python standard library, `osascript`
and `sips`, so there is nothing to pip install.

    python3 tools/applemusic_bridge.py                 # auto-discovers the board
    python3 tools/applemusic_bridge.py --host 10.0.0.5 # or point it explicitly
"""

import argparse
import json
import mimetypes
import os
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

ART_DIM = 160          # must match NP_ART_DIM in nowplaying.h
POLL_SECONDS = 2.0
UNIT = "|@@|"          # printable separator: a raw control char (\x1f) is a
                       # syntax error inside an AppleScript string literal

TRACK_SCRIPT = f'''
tell application "Music"
    if not running then return "notrunning"
    try
        set pstate to (player state as string)
    on error
        return "notrunning"
    end try
    if pstate is "stopped" then return "stopped"
    try
        set t to current track
    on error
        return "stopped"
    end try

    set nm to ""
    set ar to ""
    set al to ""
    set du to 0
    set pp to 0
    set tid to ""
    try
        set nm to (get name of t)
    end try
    try
        set ar to (get artist of t)
    end try
    try
        set al to (get album of t)
    end try
    try
        set du to (get duration of t)
    end try
    try
        set pp to (get player position)
    end try
    -- Streaming tracks may have no database ID; fall back to a name/album key.
    try
        set tid to ((get database ID of t) as string)
    on error
        set tid to (nm & "-" & al)
    end try

    -- Built line by line: AppleScript continuations were being mangled here.
    set out to nm
    set out to out & "{UNIT}" & ar
    set out to out & "{UNIT}" & al
    set out to out & "{UNIT}" & (du as string)
    set out to out & "{UNIT}" & (pp as string)
    set out to out & "{UNIT}" & pstate
    set out to out & "{UNIT}" & tid
    return out
end tell
'''

ART_SCRIPT_TMPL = '''
tell application "Music"
    if not running then return "notrunning"
    try
        set t to current track
        set aw to artwork 1 of t
        set d to raw data of aw
    on error
        return "noart"
    end try
end tell
set p to "%s"
try
    set f to open for access (POSIX file p) with write permission
    set eof f to 0
    write d to f
    close access f
on error errMsg
    try
        close access (POSIX file p)
    end try
    return "writefail: " & errMsg
end try
return "ok"
'''


_warned = set()


def _warn_once(key, msg):
    if key not in _warned:
        _warned.add(key)
        print(msg, file=sys.stderr)


def osascript(script: str, debug=False) -> str:
    try:
        r = subprocess.run(["osascript", "-e", script],
                           capture_output=True, text=True, timeout=15)
    except subprocess.TimeoutExpired:
        _warn_once("timeout", "[bridge] osascript timed out")
        return ""
    if r.returncode != 0:
        err = (r.stderr or "").strip()
        if "-1743" in err or "not allowed" in err.lower():
            _warn_once("perm",
                       "\n[bridge] macOS blocked control of Music.app.\n"
                       "          Grant it in System Settings -> Privacy & Security\n"
                       "          -> Automation -> (your terminal) -> Music.\n")
        else:
            _warn_once("oserr", "[bridge] osascript error: %s" % err)
        if debug and err:
            print("[bridge][debug] %s" % err, file=sys.stderr)
        return ""
    return r.stdout.strip()


def get_track(debug=False):
    """Returns a dict, or None when nothing is playing."""
    out = osascript(TRACK_SCRIPT, debug=debug)
    if not out or out in ("notrunning", "stopped"):
        return None
    parts = out.split(UNIT)
    if len(parts) < 7:
        if debug:
            print("[bridge][debug] unparsed: %r" % out, file=sys.stderr)
        return None
    name, artist, album, duration, position, state, track_id = parts[:7]

    def num(v):
        try:
            return float(v)
        except ValueError:
            return 0.0

    return {
        "title": name,
        "artist": artist,
        "album": album,
        "duration": num(duration),
        "position": num(position),
        "playing": state.lower() == "playing",
        "id": track_id,
    }


def fetch_art(dest_png: str) -> bool:
    """Pull artwork from Music.app and resize it to ART_DIM as a PNG."""
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as tf:
        raw = tf.name
    try:
        res = osascript(ART_SCRIPT_TMPL % raw)
        if res != "ok" or not os.path.exists(raw) or os.path.getsize(raw) == 0:
            return False
        # sips sniffs the real format (Music stores JPEG or PNG).
        r = subprocess.run(
            ["sips", "-s", "format", "png", "-Z", str(ART_DIM), raw, "--out", dest_png],
            capture_output=True, text=True, timeout=30)
        return r.returncode == 0 and os.path.exists(dest_png)
    finally:
        try:
            os.unlink(raw)
        except OSError:
            pass


def post_form(url: str, fields: dict, timeout=6):
    data = urllib.parse.urlencode(fields).encode()
    req = urllib.request.Request(url, data=data, method="POST")
    req.add_header("Content-Type", "application/x-www-form-urlencoded")
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.status


def post_art(url: str, png_path: str, timeout=20):
    """Multipart upload - the board streams this straight into PSRAM."""
    boundary = "----esp32art%d" % int(time.time() * 1000)
    with open(png_path, "rb") as f:
        payload = f.read()

    body = b"".join([
        ("--%s\r\n" % boundary).encode(),
        b'Content-Disposition: form-data; name="art"; filename="art.png"\r\n',
        b"Content-Type: image/png\r\n\r\n",
        payload,
        ("\r\n--%s--\r\n" % boundary).encode(),
    ])
    req = urllib.request.Request(url, data=body, method="POST")
    req.add_header("Content-Type", "multipart/form-data; boundary=%s" % boundary)
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.status


def _env_file_host():
    """Read ESP32_HOST from the repo's .env, if present."""
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    path = os.path.join(root, ".env")
    if not os.path.exists(path):
        return None
    try:
        with open(path) as f:
            for line in f:
                line = line.strip()
                if line.startswith("ESP32_HOST=") and not line.startswith("#"):
                    v = line.split("=", 1)[1].strip().strip("\"'")
                    return v or None
    except OSError:
        pass
    return None


def discover(explicit=None):
    """Find the board: --host, ESP32_HOST env, .env file, then ARP by MAC."""
    if explicit:
        return explicit
    env = os.environ.get("ESP32_HOST")
    if env:
        return env
    from_file = _env_file_host()
    if from_file:
        return from_file
    # The board's MAC is fixed; look it up in the ARP table.
    mac_prefix = "20:6e:f1"
    try:
        out = subprocess.run(["arp", "-an"], capture_output=True, text=True,
                             timeout=10).stdout
    except Exception:
        return None
    for line in out.splitlines():
        if mac_prefix in line.lower():
            start = line.find("(")
            end = line.find(")")
            if start != -1 and end != -1:
                return line[start + 1:end]
    return None


def main():
    ap = argparse.ArgumentParser(description="Apple Music -> ESP32 bridge")
    ap.add_argument("--host", help="board IP, e.g. 10.100.2.179")
    ap.add_argument("--interval", type=float, default=POLL_SECONDS)
    ap.add_argument("--debug", action="store_true",
                    help="print AppleScript errors and raw payloads")
    args = ap.parse_args()

    host = discover(args.host)
    if not host:
        sys.exit("Could not find the board. Pass --host <ip> "
                 "(the IP is shown on the board's WEB screen).")

    base = "http://%s" % host
    print("[bridge] pushing to %s" % base)

    last_track_id = None
    art_png = os.path.join(tempfile.gettempdir(), "esp32_art.png")
    misses = 0

    while True:
        try:
            t = get_track(debug=args.debug)
            if t is None:
                misses += 1
                if misses % 15 == 1:
                    print("[bridge] nothing playing (is Music.app open and "
                          "playing? see --debug)")
                time.sleep(args.interval)
                continue
            misses = 0

            post_form(base + "/api/nowplaying", {
                "title": t["title"],
                "artist": t["artist"],
                "album": t["album"],
                "playing": "1" if t["playing"] else "0",
                "position": "%.1f" % t["position"],
                "duration": "%.1f" % t["duration"],
            })

            # Art only moves when the track changes - it's the expensive part.
            if t["id"] != last_track_id:
                last_track_id = t["id"]
                print("[bridge] %s - %s" % (t["title"], t["artist"]))
                if fetch_art(art_png):
                    try:
                        post_art(base + "/api/art", art_png)
                        print("[bridge]   art pushed (%d bytes)"
                              % os.path.getsize(art_png))
                    except Exception as e:
                        print("[bridge]   art upload failed: %s" % e)
                else:
                    print("[bridge]   no artwork for this track")

        except urllib.error.URLError as e:
            print("[bridge] board unreachable: %s" % e.reason)
            time.sleep(3)
        except KeyboardInterrupt:
            print("\n[bridge] stopped")
            return
        except Exception as e:
            print("[bridge] error: %s" % e)

        time.sleep(args.interval)


if __name__ == "__main__":
    main()

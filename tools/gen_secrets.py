#!/usr/bin/env python3
"""Generate secrets.h from .env so credentials never live in tracked source.

Run directly, or via tools/build.sh which calls it before every compile.
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ENV = os.path.join(ROOT, ".env")
OUT = os.path.join(ROOT, "secrets.h")

REQUIRED = ["WIFI_SSID", "WIFI_PASSWORD"]
DEFAULTS = {
    "TIME_ZONE": "EST5EDT,M3.2.0,M11.1.0",
    "CLOCK_24_HOUR": "false",
    "OTA_PASSWORD": "",
}


def load_env(path):
    if not os.path.exists(path):
        sys.exit("Missing %s - copy .env.example to .env and fill it in." % path)
    env = {}
    with open(path) as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            v = v.strip()
            # Tolerate quoted values.
            if len(v) >= 2 and v[0] == v[-1] and v[0] in "\"'":
                v = v[1:-1]
            env[k.strip()] = v
    return env


def c_string(v):
    return '"%s"' % v.replace("\\", "\\\\").replace('"', '\\"')


def main():
    env = load_env(ENV)
    for key in REQUIRED:
        if not env.get(key):
            sys.exit("%s is empty in .env" % key)
    for key, dflt in DEFAULTS.items():
        env.setdefault(key, dflt)

    truthy = str(env["CLOCK_24_HOUR"]).lower() in ("1", "true", "yes", "on")

    with open(OUT, "w") as f:
        f.write("// GENERATED FROM .env BY tools/gen_secrets.py - DO NOT EDIT OR COMMIT.\n")
        f.write("#pragma once\n\n")
        f.write("#define WIFI_SSID     %s\n" % c_string(env["WIFI_SSID"]))
        f.write("#define WIFI_PASSWORD %s\n" % c_string(env["WIFI_PASSWORD"]))
        f.write("#define TIME_ZONE     %s\n" % c_string(env["TIME_ZONE"]))
        f.write("#define CLOCK_24_HOUR %s\n" % ("true" if truthy else "false"))
        f.write("#define OTA_PASSWORD  %s\n" % c_string(env["OTA_PASSWORD"]))
    print("wrote secrets.h (ssid=%s, tz=%s)" % (env["WIFI_SSID"], env["TIME_ZONE"]))


if __name__ == "__main__":
    main()

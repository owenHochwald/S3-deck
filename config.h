// Non-secret configuration. Credentials and timezone come from .env via the
// generated secrets.h - see .env.example and tools/build.sh.
#pragma once

#include "secrets.h"

#define NTP_SERVER_1 "pool.ntp.org"
#define NTP_SERVER_2 "time.nist.gov"

// --- Display ----------------------------------------------------------------
// 0 = portrait (172x320, USB at bottom). 1/3 = landscape (320x172).
#define SCREEN_ROTATION 0

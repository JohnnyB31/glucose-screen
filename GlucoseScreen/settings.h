#pragma once
#define DEMO 0
#define DEXCOM 1
#define NIGHTSCOUT 2
// ============================================================
//  SETTINGS - this is the only file you may need to change.
//  WiFi and the Dexcom login are not in here: you set them up on the
//  screen itself, with the gear in the top right corner.
// ============================================================

// Where the readings come from: DEMO, DEXCOM or NIGHTSCOUT.
// DEMO = made-up readings, no internet needed. The screen says DEMO.
#define SOURCE DEXCOM

// ---- For NIGHTSCOUT ----
// The address must start with https:// and have no / at the end.
#define NIGHTSCOUT_URL    "https://example.com"
// An access token with the "readable" role. Leave it as "" if the site is
// open to everyone. Do not put the site's API_SECRET here.
#define NIGHTSCOUT_TOKEN  ""

// A reading older than this many minutes is replaced by dashes.
#define OLD_AFTER_MINUTES 15

// Where updates come from: the GitHub repository that publishes them, for example
// "somebody/glucose-screen". It must be public. A board only looks where the version on it
// says, so a wrong address here means another upload by cable. "" switches updates off.
#define UPDATE_REPO "JohnnyB31/glucose-screen"

// The time zone of the clock on the screen. This is Bucharest: GMT+2, and GMT+3 from the
// last Sunday of March to the last one of October. For another place, search the internet
// for its "POSIX TZ string".
#define TIME_ZONE "EET-2EEST,M3.5.0/3,M10.5.0/4"

// ---- Only change these if the picture looks wrong ----

// Screen stays dark or shows garbage? Try 1, then 2.
// 0 = find out by itself, 1 = ILI9341, 2 = ST7789
#define SCREEN_TYPE 0

// Background white instead of black? Change 0 to 1.
#define SWAP_COLOURS 0

// Picture upside down? Change 1 to 3.
#define SCREEN_ROTATION 1

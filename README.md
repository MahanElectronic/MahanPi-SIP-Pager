# MahanPi SIP Pager 2.0

The nurse call and paging terminal with the 4.3-inch screen (480 x 272),
rebuilt for **Ubuntu 24.04** and the **6.12 kernel** on the Allwinner V3s
(64 MB RAM). The old design (Ubuntu 16, kernel 5.2, Qt 5.9) is kept in
`Old design/`.

![screens](docs/screens.png)

## What it does

- **Nurse calls.** Call, Under Pillow, WC and CPR each dial their own SIP
  extension and show a full-screen alert in their colour (call blue, pillow
  violet, WC amber, CPR red). Priority: CPR, WC, then Call and Pillow. An
  unanswered call is hung up after `ring_timeout_seconds` and dialled again
  after `redial_seconds` until a nurse answers or the call is cancelled.
  CPR waits for nothing: it ends a page or a lower call on the line, and is
  dialled again every 2 seconds until somebody answers. The call log keeps
  each result of one CPR once.
  Done cancels Call and Pillow, CPR Done cancels CPR, WC cancel cancels WC.
  For now the device tree reports only Call, CPR, Done and CPR Done: the IO
  board's three opto inputs (WC, Under Pillow, WC cancel) give a voltage that
  changes from board to board, so they are left out until the next IO board
  takes them to GPIOs (with the same key codes, 1, 28 and 103).
  The call keys (Call, CPR) have no hold action, so a long press never makes
  a wrong call; Done and CPR Done act on release, or at once when they cancel
  a call that is on.
- **Door lamp.** The lamp over the room's door is on the IO board's J6:
  T1 green (P1, PB2), T2 yellow (P2, PB5), T3 red (P3, PB3), lit when the
  line is high. Each call has a colour and a pattern: by default CPR red,
  blinking fast; WC yellow, blinking slowly; Call and Under Pillow red,
  steady. Each colour shows the pattern of the highest call on that uses it,
  so a WC call and a bed call light yellow and red together. The lamp needs
  no network: a call lights it even when SIP is down. (The old program lit
  PB3, the red lamp, during every call as an "amplifier relay"; that is
  gone.)
- **Night.** From 22:00 to 06:00 (local time) the backlight is 5 %, and only
  a key makes it bright, for 30 s; a call or a page does not, so the patient
  can sleep. While the clock is not set yet (no RTC time, no network) the
  screen behaves as by day. By day it dims after 120 s with nothing going on.
- **Pages.** An incoming SIP call from an allowed number (from the pager's own
  SIP server only, by default) is answered at once on the speaker (the
  amplifier is always on). Other callers are declined.
- **The screen.** The patient (name, room, bed, doctor) with a red badge for
  an allergy and an amber one for a blood sugar risk, the clock and the
  Jalali and Gregorian date; a red line when SIP or the network is down, so
  the pager never stops calling unseen. The extension and address are in the
  menu (SIP status, Network). Persian (right to left) or English; two themes,
  Classic and Modern, in the style of the network audio panel (IoTCPlusPlus).
- **Patient from the server.** The nurse call server sends the patient by
  MQTT; nobody types anything on the pager (see below).
- **Patient details.** Hold CPR Done for 5 s: admission date, allergies (in
  red), blood sugar (amber), fall risk (in its colour), diet and a note. Any key closes the page,
  and so do 25 s; Call and CPR still call at once. Not over a call or a page.
- **Soft keys.** The four keys under the screen have no labels: the bar at the
  bottom of the screen shows above each key what it does now. Left to right:
  Call (115), CPR (114), Done (353), CPR Done (352).
- **Menu.** Hold Done for 5 s. Done = next, CPR Done = OK, Call = back; CPR
  still calls. Speaker volume, microphone, brightness, theme, language,
  network, SIP status, call log, about, restart, shut down. It closes itself
  after 30 s without a key.
- **Web panel** on port 80 (same look, Persian): status, test calls, all
  settings, call log, the panel's password. The first password is the last 8
  characters of the board's serial number (shown in the menu under Network).
- **Call log** of the last 200 calls, pages and declined calls.

## Building

On an Ubuntu 24.04 PC (`qtbase5-dev`, `liblinphone-dev`, `libevent-dev`,
`libssl-dev`, and `linphone-common`, without which the program stops at the
first incoming call):

    make            # build/host/sippager, for trying it on the PC
    make test       # the logic tests: settings, keys, nurse calls, menu, dates
    make preview    # every screen as a PNG in build/preview/

For the board, on the cross-compiling PC that has the static Qt 5.15.16
(`/opt/qt5.15-armhf-static`) and the armhf sysroot
(`/opt/mahanpi-armhf-sysroot`) of IoTCPlusPlus `os-image/build-mahanpi.sh`:

    make CROSS=1    # build/arm/sippager

The SD card image (Ubuntu 24.04 armhf, the kernel, the program, its service):

    ./os-image/build-sippager-image.sh --iot ~/IoTCPlusPlus --boot BOOT --modules MODULES

`os-image/kernel/` holds the tested device tree and the pager's kernel patches.

## On the board

| what | where |
|---|---|
| program | `/opt/sippager/sippager` (`sippager.service`, watchdog 30 s) |
| settings | `/etc/sippager/config.json` (mode 0600; written by the web panel) |
| call log | `/var/lib/sippager/calls.json` |
| patient | `/var/lib/sippager/patient.json` (mode 0600; see below) |
| web panel, fonts | `/opt/sippager/web`, `/opt/sippager/fonts` |

A broken settings file is not overwritten: the pager starts with the defaults
and says so on the screen and in the web panel.

## Patient: MQTT from the nurse call server

The server publishes each bed's patient, **retained**, QoS 1, on

    sippager/<extension>/patient          (mqtt.topic; {extension}, {serial})

as one JSON object; an **empty message discharges** the patient:

    {
      "room": "214", "bed": "3",
      "name": "...", "doctor": "...",
      "admitted": "1405/10/08",
      "allergies": "Penicillin, latex",
      "blood_sugar": "Diabetic, insulin",
      "fall_risk": "high",
      "diet": "Low salt", "note": "..."
    }

Every field is text and may be left out; numbers are read as text.
`allergies` may also be a list of texts. They are shown on the home screen:
`allergies` as a red badge, `blood_sugar` (a text, or `true`) as an amber
one. `fall_risk` is `low`, `medium` or `high`.

**Nothing reported is not the same as unreadable.** When the server sends a
patient without an allergy or a blood sugar risk (the field left out, empty,
`false`, `[]` or `"none"`), the details page says "فاقد گزارش ریسک" (no risk
reported). With no patient it shows "—". A field that is there but cannot be
read (a wrong type) shows "خوانده نشد" in amber, on the details page and as
an amber badge on the home screen ("آلرژی: خوانده نشد"), so that no badge
never stands for "unknown"; the rest of the patient is still shown.

Limits: allergies and note 1000 bytes (about 500 Persian letters), diet and
blood sugar 256, name and doctor 128, the message 16 KB. Longer text is cut on
a letter. Long allergies wrap over four lines across the details page. Text
that is cut, or still does not fit, ends with "…", and the page adds in red
"ادامه دارد؛ پروندهٔ بیمار را ببینید" (continued: see the patient's record).

**A message the pager refuses** (not a JSON object, or over 16 KB) is not
saved. The last patient stays, and a red line says "اطلاعات تازهٔ بیمار رد
شد؛ این اطلاعات قبلی است" (with no patient: "اطلاعات بیمار از سرور رد شد"). It
is on the home screen, and is the title of the details page, until a good
message or a discharge arrives. A patient read only in part says "بخشی از
اطلاعات بیمار خوانده نشد" (part of the patient information could not be read).

**The pager tells the server**, retained on

    sippager/<extension>/error            (mqtt.error_topic)

with field names and the reason only, never patient data:

    {"accepted": false, "reason": "not valid JSON", "shown": "previous", "time": 1798722482}
    {"accepted": true, "not_read": ["allergies"], "reason": "wrong type; left out", "time": ...}
    {"accepted": true, "cut": ["allergies"], "time": ...}

`shown` is `previous` or `none`. A good message, or a discharge, clears the
topic (an empty retained message). The log names the fields the same way.

The broker is the SIP server's host (port 1883) unless `mqtt.host` names
another, so a pager that calls already finds it; TLS (8883), a user name and a
password are in the web panel, SIP tab. The pager publishes `online`
(retained) on `sippager/<extension>/status`, and the broker publishes
`offline` for it when it stops or is lost (its will, after about 45 s).

**The topic follows the SIP extension**, and the extension is the bed: when a
pager moves to another bed, give it that bed's extension (on the SIP server
and in the web panel), or it shows the old bed's patient. A server that would
rather know pagers by their board serial can use `sippager/{serial}/patient`.

When MQTT is on but the pager has not been connected for 2 minutes, the home
screen says in amber that the patient information is not being updated (the
red SIP line comes first). The last patient stays on the screen meanwhile.

On the details page the allergies are always shown in full (the row grows to
three lines); other long texts wrap, and anything that still cannot fit ends
with "…", never cut silently.

The pager keeps the last patient in `/var/lib/sippager/patient.json` (mode
0600), so it is shown after a restart before the broker answers. It writes the
file only when the patient changed (the retained message comes again at every
reconnect). For a test without a server, write the file by hand; it is read
again within 2 s:

    sudo install -m 600 os-image/patient.example.json /var/lib/sippager/patient.json

or publish it to the broker:

    mosquitto_pub -h <broker> -t sippager/312/patient -r -f os-image/patient.example.json

## Settings file

Every field is optional; a missing one keeps its default. The web panel shows
them all. Some that are only in the file:

- `keys`: what each key code does: `raise:call`, `clear:call,pillow`,
  `menu:ok`, `volume:up`, `none` ...
- `menu.open_key` (353), `menu.hold_seconds` (5), `menu.details_key` (352,
  held as long for the patient's details; 0: none), `menu.keys` (`down`,
  `up`, `ok`, `back`)
- `display.soft_keys`: the key codes under the screen, left to right
  (empty: key names in the footer instead)
- `input.debounce_ms` (50) and `input.settle_ms` (350): a key counts once
  it has been down 50 ms; a press ends after 350 ms with no key down, so a
  worn contact that opens for a moment is still one press
- `mqtt`: `enabled`, `host` (empty: the SIP server), `port` (0: 1883 or
  8883), `tls`, `ca_file`, `username`, `password`, `topic`, `status_topic`,
  `error_topic`
- `audio.mixer_init`: amixer commands run at start (DAC 63, Mic1 capture on)
- `lamp`: `enabled`, `chip` (`1c20800.pinctrl`), `green_line` (34),
  `yellow_line` (37), `red_line` (35; -1: not wired), `active_low`, and for
  each call (`call`, `pillow`, `wc`, `cpr`) `colour:pattern`: `red`,
  `yellow` or `green` with `steady`, `slow` or `fast`, or `none`
- `display.night_enabled`, `night_start` and `night_end` (`22:00`, `06:00`),
  `night_brightness` (5), `night_wake_seconds` (30)

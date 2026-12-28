---
title: Desk mode
nav_order: 1.47
---

# Desk mode

Desk turns a reader that sits on your desk into a clock and dashboard: the time, the
Gregorian and Vietnamese lunar calendar, the weather, your PC's CPU, RAM and Claude usage,
a photo frame and a Pomodoro timer. It is on the X3, X4 Pro, X4 Classic and Metalio E-INK4 Plus (scaled to
its larger screen). The original X4 has no clock chip, so it has no Desk (since 2.14.0).

Open it from the **Desk** tile on the **Apps** tab, or from the weather card on **Today**.
**Back** leaves Desk.

| Main | Month calendar |
| --- | --- |
| ![Desk main screen](screenshots/desk-main.png) | ![Desk month calendar](screenshots/desk-calendar.png) |

| PC and Claude | Pomodoro |
| --- | --- |
| ![Desk PC page](screenshots/desk-pc.png) | ![Desk Pomodoro timer](screenshots/desk-pomodoro.png) |

## Pages

- **Main**: a large clock, the date, the lunar date with its day and month names, the next
  lunar milestone, a weather card (now, low and high, rain in the next 12 hours, air quality,
  and the next 12 hours in 3-hour steps), the reading strip, and a CPU / RAM / Claude strip while
  the PC answers. The reading strip (**Reading Strip** in the settings, on by default) shows the
  book you read last with how far you are, and on the Metalio Plus the next reminder within a
  day. On the X3/X4 the page has room for it or the PC strip, so it steps aside while the PC
  answers. On the Metalio Plus with **Settings > Controls > Tilt & rotation > Auto-rotate in a book** on, the
  main page turns with the reader: on its side the clock sits on the left, the weather card on
  the right and the reading strip across the bottom (the other pages stay upright).
  **Clock Face** in the settings changes the clock: **Large digits** (the default), **Dial with hands**,
  **Flip cards**, **Segment digits** or **Calendar sheet** (the day as a large number beside the time).
- **Month calendar**: the month with lunar dates under each day, today's lunar date and the
  good hours of the day. The front buttons change the month; **Today** goes back.
- **Agenda**: today's events and open tasks, then the days ahead. It appears once there is
  something to show; see [Agenda](#agenda-tasks-and-calendars).
- **PC**: CPU and RAM gauges, disks (the fullest first, and "+N drives" for the ones the page
  has no room for), network rate, uptime, and the Claude card (5-hour session and weekly
  limits, their reset times, and when the PC last reported them).
- **Photo frame**: the photos of **Apps → Photo Slideshow**'s folder, with its
  settings, and a strip with the date, lunar date and weather. Or photos from the PC (see
  below).
- **Pomodoro**: 25 minutes of focus, short breaks, four rounds; it keeps running on the
  other pages, and after you leave Desk, and the screen jumps to it when a phase ends. On the
  Metalio Plus the voice assistant can start, pause and stop the same timer.

Each page except Main can be hidden in the settings.

## Buttons

| Button | What it does |
| --- | --- |
| Side keys, or the two right front buttons | Previous / next page |
| Select | Refresh (Main, Agenda, PC), start or pause (Pomodoro), next photo |
| Hold Select | Desk settings (also in Settings → Apps & features → Desk Settings) |
| Back | Back to Main, then out of Desk |

On touch readers (X4 Pro, Metalio Plus), Desk draws a bar of buttons to tap at the bottom, and
a sideways swipe turns the page.

## Weather

The weather comes straight from [Open-Meteo](https://open-meteo.com) over Wi-Fi, with no
account or key. Desk joins any saved Wi-Fi network in range. Set the place in
**Weather place**, or leave it empty to locate the reader by its IP address. Temperatures are
in °C or °F (**Temperature unit**), and **Air quality** adds the AQI.

On USB power the forecast refreshes every 10 minutes; on battery, as set in **Weather on
battery** (every 30 minutes, hour or 2 hours). A failed update is tried again up to three
times at once; failures in a row wait 15, then 30, then 60 minutes.

## Agenda: tasks and calendars

The Agenda page puts together, for today and the next 13 days:

- the open tasks of the **To-do & Habits** app (App Store): late ones and today's under *Today*,
  the others under their day, tasks without a day at the end. Tick them in the app;
- the events of up to five `.ics` calendar files in the folder `/calendars` on the SD card
  (export them from Google Calendar, Outlook or Apple Calendar; up to 4 MB each);
- the events of one calendar on the web, by its address (below).

The line under the date on the Main page then shows today's next event, or how many tasks are due
today; a reminder still goes first, and a day with neither keeps the lunar line. Without a list or
a calendar Desk looks as before. **Agenda (Tasks, Calendar)** in the settings turns it all off.

### A calendar by its address

Set **Calendar Address** in Desk's settings; the web manager's Settings page is the easy way, since
these addresses are long (up to 319 characters). In Google Calendar it is *Settings > (your
calendar) > Secret address in iCal format*; in Outlook, *Settings > Shared calendars > Publish a
calendar > ICS*. `webcal://` is taken as `https://`; plain `http://` is refused.

Whoever has such an address can read the calendar, so Desk treats it like a password: the settings
show only the server's name, the web page never sends it back, it is kept scrambled on the card
and never written to a log. Editing it on the reader starts from an empty line; **OK** on an empty
line removes the address. The reader sends nothing but the request for that address, to that server,
with the server's certificate checked.

Desk loads the calendar only while Wi-Fi is on for the weather anyway: at most every hour on USB
power and every 6 hours on battery, or when you press **Refresh**. It gives up after 30 seconds, and
the last events it got stay. The X3 needs enough free memory for a secure connection; when it has
too little it skips that turn.

### What a calendar file may hold

Read: timed and all-day events, also over several days; times in UTC, with a time zone (from the
file's own `VTIMEZONE`, summer time included) or without one (taken as the reader's time); daily,
weekly, monthly and yearly repeats with `INTERVAL`, `COUNT`, `UNTIL`, `BYDAY` (also *2nd Tuesday*,
*last Friday*), `BYMONTHDAY`, `BYMONTH` and `BYSETPOS`; cancelled days (`EXDATE`) and single meetings
moved or cancelled.

Not read: extra dates (`RDATE`), hourly repeats and rules by hour, week number or day of the year
(such an event shows once, at its start), "this and all following" changes (only that one meeting
changes), and alarms: Desk shows events but does not ring for them. A time zone the file does not
describe is taken as the reader's own. Times follow the reader's UTC offset (Settings > Clock); the
reader does not change it for summer time by itself. The 40 soonest events of the files and the 40
soonest of the address are kept.

## Battery saver (X3, X4 Pro, X4 Classic and Metalio Plus)

On battery, after 30 seconds without a button press on the Main page, Desk switches to its
battery saver: the clock moves every minute, the weather follows **Weather on battery**, and
the PC strip is off. The bottom line reads *Battery saver · press power to use*.

- **Press the power button** to get the full Desk back (it restarts into Desk).
- **Hold the power button** to power the reader off.
- **Plug in USB** to leave the saver.

The X3 light-sleeps between minutes; the X4 Pro and X4 Classic deep-sleep and redraw on each wake; the
Metalio Plus parks in its standby and restarts each minute to redraw (only the changed digits
move). The screen gets a clean refresh every 3 hours on the X3 and every 15 minutes on the
X4 Pro, the X4 Classic and the Plus. The X4 Classic's saver has not been tried on a unit yet.

**Quiet nights** slow the clock to every 30 minutes and stop the weather between the hours
you set.

### Sleep opens Desk

With **Sleep opens Desk (hold: off)** on, a short press of the power button, or the reader's
idle sleep, opens Desk (straight into the battery saver on battery) instead of sleeping; a
long press still powers the reader off. While it is on, it takes over the power button: the
power-button actions in Settings → Controls are hidden. A low battery still sleeps for real.

### Light on keeps Desk awake (readers with a frontlight)

The frontlight goes out whenever the reader sleeps. With this setting on and the light on,
Desk stays awake on battery instead of using the battery saver, with the light as set. Turn
the light off, or let the battery fall below 10 %, and the saver takes over again. Staying
awake uses much more battery.

### Battery log

Desk writes what its battery saver does to `/.crosspoint/desk-battery.csv` on the SD card:
each tick, draw, weather update and wake. It is there to diagnose battery life; send it along
with a bug report about the saver.

On the Metalio Plus each tick line also records the standby before it as
`tick-p<slices>-z<seconds asleep>-t<timer ends>-y<stray wakes>-d<0 light / 2 deep>-i<expander inputs at
the last stray wake, hex>`, and each
drawn line ends with `-a<ms since boot>`, how long that tick was awake, then
`-g<glass restore: 1 matched, 0 not a standby wake, 2 no card or file, 3 refused, 4 frame did not match>`,
`-c1` when that draw was a clean (a whole-screen flash) and `-k<blind>/<mismatch>` (the panel driver's
running counts of wakes that could not use the picture on the glass). A `resume-r14` line instead of a
tick means the chip reset while asleep (a power glitch), and Desk redraws with a clean. These are what
to send when the saver drains the battery too fast or the screen flashes every minute.

## Reminders and alarms (Metalio Plus)

Only the Metalio Plus has them: the X3/X4 have no speaker and lose power when asleep.
Settings > Apps & features > Desk Settings > **Reminders and alarms** (hold Select on any Desk page to get there)
lists them and adds or edits one: the time, **Repeat** (once on a day, every day, weekdays,
weekends or the days you tick), **Kind** (an **alarm** rings until you answer it, for up to a
minute; a **reminder** chimes for a few seconds), a label, and whether it is on. The voice
assistant sets, lists and cancels them too.

The next one due within a day shows in the main page's reading strip (or, with the strip off,
replaces the calendar line). When it is due,
whatever is on screen, the reader shows it full screen with **Snooze 10 min** (Select) and
**Dismiss** (Back), with a tone through the speaker (unless read aloud, an audiobook or the
assistant holds it), the vibration motor and a blinking frontlight. A one-off reminder is
removed once it has rung.

They are kept in `/.crosspoint/reminders.txt`, one per line, and the file can be edited from a
PC (the reader reads it again every few minutes):

```
07:00 weekdays alarm Wake up
18:30 2026-12-24 reminder Call mum
08:00 mon,wed,fri Pills
off 09:15 weekends alarm Gym
```

Time (24-hour), then when (`daily`, `weekdays`, `weekends`, days such as `mon,wed,fri`, or a
date for a one-off), then `alarm` or `reminder` (optional, reminder by default), then the label.
`off` in front keeps a line without it ringing.

### When the reader is asleep

- **Desk's battery saver** wakes for a reminder: it never sleeps past one, even at night, and
  leaves the saver for it as a short Power press does.
- **Standby**: the reader restarts for the next reminder as it does for Power, and does not power
  off (Standby before power off) while a reminder is due within a day.
- A reminder missed by more than five minutes (woken late, up to 12 hours back) is shown without
  ringing.
- The reader needs its clock set (Settings > System > Date & time > Sync Date/Time).

## PC page and the desk agent

The PC page is off until you turn it on in **Settings > Apps & features > Desk > PC Page** (since 2.14.0).
It reads a small agent that runs on your computer (Windows, macOS or Linux). It is a
Python script; the reader and the computer must be on the same network.

### Installing the agent

1. **Python 3.9 or newer.** On Windows, install it from [python.org](https://www.python.org/downloads/)
   and tick **Add python.exe to PATH** on the installer's first page. macOS and Linux usually have
   it already (`python3 --version`).
2. **Download the agent:**
   [xteink-desk-agent.zip](https://github.com/thebitsworld/xteink-pokemon-game/releases/latest/download/xteink-desk-agent.zip)
   from the latest release, and unzip it somewhere it can stay: it holds a `desk-agent` folder, so unzipping
   into `C:\` gives `C:\desk-agent`.
   It holds `desk_agent.py`, `desk_statusline.py`, `requirements.txt` and a README.
3. **Install what it needs:** open a terminal (Windows: PowerShell) in the unzipped
   `desk-agent` folder and run

   ```sh
   python -m pip install -r requirements.txt
   ```

   (on macOS and Linux, `python3` instead of `python`).
4. **Start it:**

   ```sh
   python desk_agent.py
   ```

   It prints the address it listens on. Windows asks once whether Python may accept connections
   on private networks: allow it, or the reader cannot reach the agent. Leave the window open.
5. **On the reader:** open Desk and go to the PC page. It finds the agent by itself within a
   minute or so.
6. **Start with the computer (Windows, optional):** so you do not have to open it by hand, run
   once in PowerShell, with your own path:

   ```bat
   schtasks /Create /SC ONLOGON /TN "Desk agent" /TR "pythonw \"C:\desk-agent\desk_agent.py\""
   ```

   `pythonw` runs it without a window. Remove it with `schtasks /Delete /TN "Desk agent"`.

To update the agent, download the ZIP again and replace the files.

The reader finds it on the local network by itself (mDNS). If it does not, type the PC's
address in **PC address** (`192.168.1.20` is enough: the agent's port 8765 is the default).
Windows asks once whether Python may accept connections on private networks: allow it.

The agent is read-only and has no login: anyone on your network can read these numbers. Run
it on a home network only.

### Claude usage

The Claude card shows your Claude subscription's 5-hour and weekly limits (Pro, Max and
Ultra). Claude Code reports them, and the agent picks them up in two ways:

- **Status line**: set `desk_statusline.py` (in the same ZIP) as Claude Code's status line
  command. Add this to `~/.claude/settings.json` (on Windows `C:\Users\<you>\.claude\settings.json`),
  with the path where you unzipped the agent:

  ```json
  "statusLine": {"type": "command", "command": "python C:/desk-agent/desk_statusline.py", "refreshInterval": 60}
  ```

  The numbers then move whenever a Claude Code session talks to Claude. If you already have a
  status line, this replaces it.
- **`--claude-ping MINUTES`**: the agent runs one tiny `claude -p` turn (Haiku, about 1,100
  tokens) when the numbers are older than MINUTES, so they stay current without a session
  open: `python desk_agent.py --claude-ping 30`. It needs Claude Code installed and signed in
  on that computer (`claude` on the PATH). Each turn uses a little of your subscription, and
  starts a 5-hour window when none is running.

A limit Claude Code has not reported shows "–". Details:
[tools/desk-agent/README.md](../tools/desk-agent/README.md).

### Photos from the PC

Start the agent with `--photos "C:/path/to/folder"` and set **Photos from** to **PC**: the
photo frame then shows that folder's photos, sent as grayscale images sized for the screen.

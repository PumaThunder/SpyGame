# SPYGAME – Mission Control

Firmware for a kids' spy party game on the **Guition ESP32-4848S040** (4" 480×480 touch screen, ESP32-S3) with a **PN532 NFC reader**.

## What you need

* Guition ESP32-4848S040 (the 4" square "86 box" panel with GT911 touch)
* PN532 NFC module (the common red "NFC Module V3" board is fine)
* NFC stickers, cards or key fobs (any ISO14443A type, like NTAG213 or MIFARE Classic). Use one per player.
* 4 jumper wires

## Test mode (no NFC reader)

`SIMULATE_NFC` in `src/config.h` is set to **0**, so the real PN532 reader is used. Set it to **1** if you ever want to test without a reader. The SPYGAME logo then becomes a **SELECT AGENT** picker:

* **Registration:** tap SELECT AGENT, then **NEW TOKEN**. This creates a fake card, then you type the agent's name as normal.
* **During the game:** tap SELECT AGENT (or the SCAN YOUR TOKEN box) and choose a name. It acts exactly like that agent tapping their card.
* **Game master console:** hold ONLINE (top-right corner) for 2 seconds.

Fake cards from test mode don't match real ones. After switching to the reader, run **New game → New setup** to register the real tokens.

## Wiring the PN532

Set the PN532 to **I2C mode**: on the red V3 board, switch 1 ON and switch 2 OFF. The firmware detects which mode the reader is in, with the same four wires either way.

Use the 8-pin H1 header on the back. The right-hand column (GND, RXD, TXD, 5V) is the board's USB serial port, so only take **5V** from it and never connect anything to RXD or TXD. The left-hand column has GND at the top and three unlabelled pins below it. On boards without relays these are the spare pins GPIO 1, 2 and 40, but check them first:

1. Power the board on and use a multimeter set to DC volts, with the black probe on a GND pin.
2. Measure each of the three unlabelled left pins. If one reads a steady **3.3V**, it's a power pin: don't use it for SDA or SCL.

| PN532 | H1 header |
|-------|-----------|
| VCC   | 5V (right column, bottom) |
| GND   | GND (left column, top) |
| SDA   | an unlabelled left pin |
| SCL   | another unlabelled left pin |

The red PN532 board has its own 3.3V regulator, so 5V is fine for VCC. It doesn't matter which unlabelled pin you use for SDA or SCL. The firmware tries every pairing of GPIO 1, 2 and 40 until it finds the reader, and the game master console then shows **NFC: OK (SDA x / SCL y)**. If you'd rather fix the pins yourself, set `NFC_SDA` / `NFC_SCL` in `src/config.h`. The reader has its own I2C bus, so it never interferes with the touch screen.

## Installing (VS Code + PlatformIO)

1. Install **VS Code**, then the **PlatformIO IDE** extension from the Extensions panel.
2. Unzip this project. In VS Code, choose **File → Open Folder** and pick the `SpyGame` folder (the one that contains `platformio.ini`).
3. Wait while PlatformIO sets everything up. The first time, it downloads the ESP32 toolchain and the libraries listed in `platformio.ini`, which can take a few minutes. The red squiggles in the editor disappear once that finishes.
4. Plug in the screen over USB-C. It uses a CH340 USB-serial chip. If no port appears, install the CH340 driver.
5. Click the **→ (Upload)** arrow in the blue status bar at the bottom, or open the PlatformIO sidebar and choose **spygame → Upload**.
6. Optional: click the **plug icon (Serial Monitor)** to watch the logs at 115200 baud.

Board settings (16 MB flash, 8 MB OPI PSRAM, partitions), library versions and the LVGL config are all pinned in `platformio.ini`, so there's nothing to set by hand. The project uses the **pioarduino** ESP32 platform (Arduino-ESP32 core 3.x), because the official PlatformIO platform is still on core 2.x.

## If the build fails
* **Keep the project in a short folder with no spaces**, such as `E:\SpyGame`. Don't use a OneDrive or Dropbox folder, because syncing locks files.
* **"The process cannot access the file because it is being used by another process"** (WinError 32): another program had a build file open, usually antivirus, a sync tool, or a second VS Code window. Close other VS Code windows and File Explorer windows showing the project folder, delete the `.pio` and `managed_components` folders, and build again. If it keeps happening, add the project folder and `C:\Users\<you>\.platformio` to your antivirus exclusions.
* **"Missing partition table file default_16MB.csv"**: make sure `default_16MB.csv` is in the same folder as `platformio.ini`. It's included in the zip.
* **Starting clean:** after unzipping a new version over an old one, delete the `.pio` and `managed_components` folders and any `sdkconfig.*` files next to `platformio.ini`, then build.
* **Last resort:** the `spygame-basic` environment skips the custom settings and uses the ready-made libraries. In the PlatformIO sidebar choose **spygame-basic → Upload**. The screen may glitch occasionally when the game saves, but everything else works.

## How the game works

### Setup (first boot, or "New game")
1. **WiFi:** pick your network and type the password, or press SKIP. WiFi is only used for the live web scoreboard. The game works without it.
2. **Mission parameters:** set the number of agents and teams. Each team needs at least 2 agents so someone can confirm missions.
3. **Mission deadline:** choose the **date and time the game ends**. Use the DAY, HOUR and MIN (15-minute steps) buttons. It starts at 24 hours from now, and the screen shows how long the game will last. Games can run for hours or several days.
4. **Registration:** each player taps their token, types their name and picks **KID** or **ADULT**.
5. **Team assignments:** teams are randomly generated and shown on screen. Press SHUFFLE for a new mix, or START GAME.

**Adults and kids:** adults are spread across the teams first, then the kids. So every team that has kids also has at least one adult, as long as there are at least as many adults as teams. Adult-only teams are fine. If there aren't enough adults, the team screen and the web setup page both warn you.

### Setting up from a phone or laptop (easier than the small keyboard)
Once the device is on WiFi, open **http://spygame.local/setup** (or `http://<device IP>/setup`; the IP is shown in the Game Master Console).
1. Type each agent's name and mark them KID or ADULT. Press Enter to add the next row.
2. Choose the number of teams and the date and time the game ends, then press **SEND TO DEVICE**.
3. The page and the device screen both show whose card to tap next. Each agent taps their card on the reader. Click a different name on the page to link that agent next instead.
4. When every card is linked, the teams appear on the page and the device. Press SHUFFLE or START GAME on either one.

**Your own cards:** open **http://spygame.local/cards** once. It lists your 12 colour cards (Royal Blue, Brown, Ice Blue, White, Dark Green, Grass Green, Orange, Yellow, Pink, Lilac, Red, Grey). Press **TAP CARD** next to each one and hold that card on the reader. They're saved on the device for good, separately from the game, so new games and resets don't touch them. You can rename them, change the colour swatch, re-tap a card or add up to 4 more. In game setup each agent then gets a card dropdown: pick their colour, or leave it on **Tap a tag** for anyone past 12, who taps a tag in after you send. The welcome screen shows the agent's card colour under their name.

**Next game:** when a game ends, the scoreboard shows **SET UP NEXT GAME** (there's also a SETUP link at the top of the scoreboard). The setup page fills in last game's agents, so you only change what's different. Agents whose names haven't changed keep their linked cards, so only new agents tap in. If nobody new joined, it goes straight to the teams.

If a game is still running, the page asks before starting a new setup, because that clears the scores. Anyone on the same WiFi can open the page, so keep the network to yourselves.

### Playing
* **Tap a token** on Mission Control. The scan line sweeps over the shield, then the welcome screen appears.
* **No mission yet?** **NEW MISSION** lets you choose Easy (50), Medium (100) or Hard (200), then shows a mission of that level.
* **Mission in progress?** Any teammate can tap to VIEW it, or choose COMPLETE, FAILED, COMPROMISE AN AGENT or EXIT.
* **COMPLETE** files a report. A **different teammate** must then tap their token and press CONFIRM before the points count. NOT YET sends the team back to work.
* **FAILED** asks "Who spotted you?" and the chosen team gets the mission's points. If nobody spotted you and you just gave up, pick GAVE UP. Giving up costs your team half the mission's points (`ABANDON_PENALTY_PCT` in `src/config.h`).
* **Compromise an agent:** if you get hold of an agent's card from another team without them knowing, tap your own card, press **COMPROMISE AN AGENT**, then tap their card. Their team loses 100 points and yours gains 100. Once compromised, an agent can't be hit again until they've scanned in themselves and pressed **ACKNOWLEDGE** on the "You've been compromised" screen, and you can't compromise your own team. The scan screen cancels itself after 15 seconds (`COMPROMISE_TIMEOUT_S`), so nobody can leave it waiting for the next agent to tap in. Change `COMPROMISE_POINTS` in `src/config.h`. Scores can go below zero.
* Missions are per team, so everyone on a team shares the same mission. Missions don't repeat until the whole list has been used.

### End of game
When the deadline is reached, the screen shows **MISSION OVER**, the winning team (highest score) and the final ranking. Ties are announced as ties.

### Game master console
**Press and hold ONLINE (or OFFLINE) in the top-right corner for 2 seconds** on any screen once the game is set up (`ADMIN_HOLD_MS` in `src/config.h`). From there you can view the scoreboard, move agents between teams (**CHANGE TEAMS**: tap an agent's team to move them to the next one), **SHUFFLE TEAMS** (scores stay with the teams), **RESET SCORES** (every team back to 0 and the log cleared), change the end time (**END TIME**), pause or resume (paused time is added back onto the deadline), end the game early, start a new game (same agents with reshuffled teams, or a full new setup), or change the WiFi. **LOG & POINTS** lists the mission log: **REMOVE** takes an entry off (for example a mission someone cheated on) and undoes its points, and **ADJUST POINTS** adds or docks 50 or 100 points for any team. Adjustments go in the log too, so a wrong tap can be removed.

**Resume a finished game:** the Mission Over screen has **RESUME GAME** next to NEW GAME. Pick a new end time (it starts an hour from now if the time ran out, or keeps the old end time if someone pressed END GAME) and the same game carries on, with teams, scores and the log kept.

**Device status:** in the game master console, **STATUS** shows everything about the device on one screen: firmware version, game state and end time, clock, WiFi network, IP address, signal strength, scoreboard address, NFC reader, update status and uptime.

## Automatic updates from GitHub

The code lives at https://github.com/PumaThunder/SpyGame. Each time Mission Control powers on and joins WiFi, it asks GitHub for the latest release. If that release is newer than the version it's running and has a `firmware.bin` attached, it shows **UPDATING** with a progress bar, installs it and restarts. With no WiFi, no internet, no newer release or any error, it just carries on. It never updates by itself while a game is running. To update mid-game, open the game master console and press **UPDATE** (it shows **UPDATE READY** in green when a newer version is waiting): **CHECK FOR UPDATE**, then **INSTALL**. Mission Control restarts for about a minute and the game carries on where it left off, with agents, teams, scores and the clock kept. WiFi settings and your saved cards are kept; a saved game may be cleared if the new version changes how games are stored.

**To publish an update:** push your changes to GitHub, then go to **Releases > Draft a new release**, create a new tag that's higher than the last one (`v1.0.1`, `v1.0.2`, ...), and press **Publish**. The included GitHub Actions workflow (`.github/workflows/release.yml`) builds the firmware with that version number and attaches `firmware.bin` to the release, which takes about 15-20 minutes the first time. You can also build it yourself and drag `.pio/build/spygame/firmware.bin` onto the release, as long as `src/version.h` has the same version as the tag.

The repository must be **public** for devices to download from it. The repository name is `UPDATE_REPO` in `src/config.h` (set it to `""` to turn updates off). The device checks GitHub's certificate before downloading. The game master console shows the version it's running.

**First time:** the device needs one normal USB flash of this version. After that, updates come from GitHub.

## Big-screen scoreboard
When WiFi is connected, open **http://spygame.local** in a browser on a laptop that's plugged into a TV or projector, then press **F11** for full screen. The game master console also shows the device's IP address, which you can use if `.local` names don't work on your network (some Android devices). The page comes straight from the device, so there's nothing else to host.

* **Before the game:** an "Awaiting deployment" screen that lists agents as they register.
* **During the game:** live team standings with scores, a countdown, and a **mission log**. The log shows who completed which mission and who confirmed it, plus who was spotted and by which team. A big pop-up announces each completed or failed mission.
* **At the end:** a **Mission Over** winner screen with confetti, the final ranking, the top agent (most missions completed) and the sharpest-eyed team (most spies caught). Click anywhere to go back to the mission log.

The page updates every 2 seconds. If it shows **SIGNAL LOST**, the laptop can't reach the device. Check that both are on the same WiFi network.

### The clock and power cuts
The device keeps UK time, including the switch to and from British Summer Time. It gets the time from the internet over WiFi.

* **Power cut or reboot mid-game:** the game resumes where it left off. Once WiFi reconnects, it checks the real time against the deadline. If the deadline passed while it was off, it goes straight to the winner screen.
* **No WiFi after a reboot:** it carries on from the last time it saved (it saves a few seconds after every action, plus a clock checkpoint every 2 minutes). The time it was switched off doesn't count until internet time comes back. The game master console shows which clock it's using.
* **No WiFi at all during setup:** before the deadline screen, it asks you to set the current date and time by hand.

## Screen troubleshooting
The default **spygame** build uses display-friendly ESP32 settings so the screen keeps refreshing while the game saves to flash. Its first build takes 10–20 minutes. If it won't compile on your machine, use **spygame-basic** (PlatformIO sidebar → spygame-basic → Upload). That build may show the glitches below now and then.

* **The picture drifts sideways, or scrolls up with the top lines showing at the bottom:** the display lost its place during a flash save. The default build and the batched saves fix this.
* **Flickering line fragments** (bits of text repeated just underneath themselves): the screen's refill buffer is running late. In `src/config.h`, try `LCD_PCLK_HZ 8000000` or `LCD_BOUNCE_LINES 40`.

## Customising
* **Missions:** edit `src/missions.h`. Add as many as you like (up to 256). Difficulty is 0 for easy, 1 for medium and 2 for hard.
* **Points, team limits, timeouts:** see `config.h`.
* **Team identities:** there are 12 (Shadow, Viper, Spectre, Falcon, Phantom, Cobra, Raven, Wolf, Eclipse, Ghost, Scorpion, Fox). Each game team gets a random one whenever teams are assigned, including SHUFFLE. Names and colours are in `src/badges.h`, and the badge art is in `src/badges_data.cpp`. The game still supports up to 6 teams at once.
* **Touch in the wrong place?** Flip `TOUCH_SWAP_XY` / `TOUCH_INVERT_X` / `TOUCH_INVERT_Y` in `src/config.h`.

## Files
| File | What it does |
|------|--------------|
| `platformio.ini` | Board, libraries and build settings |
| `include/lv_conf.h` | LVGL settings |
| `src/main.cpp` | Main setup/loop |
| `src/config.h` | Pins, game settings and the `SIMULATE_NFC` switch |
| `src/missions.h` | The mission list |
| `src/game.cpp/.h` | Rules, scoring, teams, save/resume |
| `src/ui.cpp/.h` | All screens and the scan animation (LVGL 9) |
| `src/display.cpp` | Screen + GT911 touch driver |
| `src/nfc.cpp` | PN532 reader (runs in the background) |
| `src/net.cpp` | WiFi, the scoreboard's data feed (`/api`) and the web setup API (`/api/setup`) |
| `src/web_page.h` | The big-screen scoreboard page |
| `src/setup_page.h` | The web setup page (`/setup`) |
| `src/cards.h`, `src/cards.cpp` | Your permanent card library (saved on the device) |
| `src/cards_page.h` | The card library page (`/cards`) |
| `src/ota.h`, `src/ota.cpp` | Self-update from GitHub releases |
| `src/ca_bundle.cpp` | Root certificates used to check GitHub during updates |
| `src/version.h` | Firmware version (set from the release tag by the GitHub build) |
| `.github/workflows/release.yml` | Builds firmware.bin and attaches it to each GitHub release |
| `src/badges.h`, `src/badges_data.cpp` | The 12 team identities and their badge art |
| `src/font_*.c` | Fonts (Archivo Black, JetBrains Mono, Inter; all SIL Open Font License) |

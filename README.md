# Cheap Yellow Huckleberry

> **How this project was built**
> A human maintainer guided the high-level architecture and tested the display on physical hardware. OpenAI Codex, a generative AI coding agent powered by GPT-6, generated the project code, including the ESP32 firmware, Home Assistant automation generator and automated tests.

A bedside touchscreen for logging diapers, feeding and sleep in Huckleberry through Home Assistant. It runs on a 4-inch ESP32 display. Tap to wake it, log an event, then use the top-right power button to turn off the backlight. Wi-Fi stays connected.

**Installing with an AI coding agent?** Open the [agent installation guide](AI_INSTALL.md) and copy the starter prompt. It covers first-time setup, adding a display and updating an existing one.

## Main screens

Captured from the firmware renderer using sample data. Select any screenshot to view it at the display’s native **320 × 480** resolution.

[![Diapers showing the last change and daily counts](assets/night/diapers.png)](assets/night/diapers.png) [![Feeding showing bottle controls and the nursing shortcut](assets/night/feeding.png)](assets/night/feeding.png) [![Sleep showing an active timer and sleep history shortcut](assets/night/sleep.png)](assets/night/sleep.png)

- **Diapers** shows the last change and today's wet, dirty and combined counts. Log wet, dirty, both or dry. Toggle rash care for future entries.
- **Feeding** logs bottles in half-ounce steps and controls nursing timers. Open the other feeding mode and tap the preference bar to make it primary on this display.
- **Sleep** starts, pauses, resumes and finishes sleep sessions. History shows up to four saved sessions.
- **Multiple rooms** can share one child's events. Each board keeps its own touch calibration, feeding preference, last confirmed bottle amount and OTA hostname.

The ESP32 exchanges MQTT messages with two Home Assistant automations. They call the community [Huckleberry integration](https://github.com/Woyken/huckleberry-homeassistant) and read the child's event calendar. Only Home Assistant needs a Huckleberry login. This is an independent project, with no affiliation with Huckleberry.

## Choose a board

**Buy the E32R40T if you want to use this firmware unchanged.** Check the model printed on the PCB and confirm resistive touch before ordering. Seller listings and revisions can change.

| Board | Where to look | Firmware support |
| --- | --- | --- |
| LCDWiki E32R40T, 4-inch, 320 × 480 | [Newegg listing](https://www.newegg.com/p/3C6-03VM-02TF5) · [Specifications and pinout](https://www.lcdwiki.com/4.0inch_ESP32-32E_Display) | Tested. ESP32, ST7796 family, XPT2046 resistive touch, 4 MB flash layout. Avoid the non-touch E32N40T. |
| ESP32-3248S035R, 3.5-inch, 320 × 480 | [TinyTronics listing](https://www.tinytronics.nl/en/development-boards/microcontroller-boards/with-wi-fi/jingcai-esp32-3248s035r-3.5-inch-tft-display-320%2A480-pixels-with-resistive-touchscreen-esp32) · [Board details](https://esp3d.io/esp3d-tft/version_1x/hardware/esp32/sunton-35-3248/) | Untested port candidate. Check SPI pins, touch bus, backlight, rotation and initialization. The C variant has different touch hardware. |
| ESP32-2432S028R, classic 2.8-inch CYD | [Nettigo listing](https://nettigo.eu/products/cheap-yellow-display-2-8-lcd-esp32-wroom-32-ready-to-use-module-gui-esp32-2432s028r) | Unsupported. Its 240 × 320 panel needs a different layout, artwork, driver configuration and touch mapping. |

Also bring a USB **data** cable, stable USB power, a 2.4 GHz Wi-Fi network, and a computer with Git and Python 3.11 or newer. Keep USB accessible until you have verified recovery and OTA. Use a trusted private network. The display uses plain MQTT and authenticated, unencrypted OTA. Keep these ports off the public internet.

## 1. Prepare Home Assistant

1. Use an up-to-date Home Assistant installation with administrator access. Check the time zone in **Settings → System → General**. Enable [MQTT](https://www.home-assistant.io/integrations/mqtt/). On Home Assistant OS you can install the Mosquitto broker app, start it and configure the discovered MQTT integration. An existing broker works too.
2. Create a dedicated broker login for the display. With Mosquitto you can add a login in the app configuration. Allow the display to publish commands, availability and build information and subscribe to status and acknowledgment topics listed below. Home Assistant needs the reverse permissions. Restrict access to these topics because they contain private care data and can trigger real writes.
3. Install [Woyken/huckleberry-homeassistant](https://github.com/Woyken/huckleberry-homeassistant#installation). In [HACS custom repositories](https://hacs.xyz/docs/faq/custom_repositories/), add that URL as an **Integration**, download Huckleberry and restart Home Assistant. The upstream README also covers manual installation.
4. Under **Settings → Devices & services → Add integration**, select Huckleberry and sign in there. Find the correct child's device. Confirm the event calendar and diaper, bottle, sleep and nursing sensors exist and are enabled. Check **Developer tools → Actions** for actions such as `huckleberry.log_diaper_pee`, `huckleberry.log_bottle`, `huckleberry.start_nursing` and `huckleberry.start_sleep`. You do not need to run them.
5. Under **Settings → Devices & services → Helpers**, create a **Toggle** for diaper rash. Leave it off initially. Record its entity ID.
6. Record the exact entity IDs from **Developer tools → States**. In **Developer tools → Template**, substitute the child's actual sleep sensor in `{{ device_id('sensor.example_sleep') }}`. Use the resulting 32-character Home Assistant device ID. Confirm it matches the device selected for that child in the Huckleberry actions. If the template returns nothing, open that device's page and check the last ID in its URL.

This setup assumes one child per MQTT topic set, English event descriptions and the upstream integration's current action names. Do not install another pair of automations for a second display. Duplicate automation listeners can create duplicate entries.

## 2. Generate and install the automations

Commands below use a macOS or Linux shell. On Windows use the equivalent PowerShell commands, activate the environment with `.venv\Scripts\Activate.ps1` and use your COM port for USB.

```sh
git clone https://github.com/vincemancuso/Cheap-Yellow-Huckleberry.git
cd Cheap-Yellow-Huckleberry
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
cp home_assistant/settings.example.json home_assistant/settings.json
```

Edit the local **settings.json**. Replace every example value. Keep the keys unchanged.

| Key | What to copy |
| --- | --- |
| device_id | Child's Home Assistant device ID from step 1 |
| calendar | Event calendar entity, including the calendar. prefix |
| diaper, bottle, sleep, nursing | Four distinct sensor entity IDs for that same child |
| rash | The input_boolean entity ID of the toggle |

```sh
python home_assistant/display_bridge.py
```

This command runs entirely locally. Review both files in `home_assistant/generated/`. Check the child ID, entity IDs and topics. In [Home Assistant's automation editor](https://www.home-assistant.io/docs/automation/editor/), create an empty automation, open **⋮ → Edit in YAML**, replace the entire editor contents with **diapers.yaml**, save and enable. Repeat in a second empty automation for **care.yaml**. Use the generated files. The source template in the parent directory is incomplete on its own.

If mappings change, regenerate and **replace** the two existing automations. Keep queued mode. No custom dashboard, cloud API token, shared request counter or additional helper is required.

### Verify without logging an event

In the MQTT integration's **Configure** screen listen to `huckleberry/#`. Use its publish tool with **Retain off**. Send each row once and wait for a new JSON reply.

| Publish topic | Exact payload | Expected reply |
| --- | --- | --- |
| `huckleberry/diaper/command` | `refresh` | `huckleberry/diaper/status` with count_today and source |
| `huckleberry/care/command` | `{"cmd":"refresh"}` | `huckleberry/care/status` with ts and history |

Check that the replies are fresh and agree with the app before enabling real use. Existing retained messages can appear immediately when you subscribe. **Never retain a command.** Other payloads may log real events.

## 3. Configure and flash over USB

```sh
cp include/secrets.example.h include/secrets.h
python scripts/update.py init
```

- In **include/secrets.h**, set the broker's reachable LAN hostname or IPv4 address, port (typically 1883), username and password. Replace the sample Wi-Fi setup key with a unique 12–20 character password. This protects the temporary setup network. Enter your home Wi-Fi password on the board's setup page later.
- In [display_config.h](include/display_config.h), replace `UTC0` with your POSIX time-zone rule to match Home Assistant. For example, Central European time with daylight saving uses `CET-1CEST,M3.5.0,M10.5.0/3`. Brightness defaults to 58% and screen sleep to ten minutes. Leave the topics unchanged unless you also change both automations.
- The init command creates a private OTA key in `.device/ota.key` and derives `include/ota_secret.h`. Back up the key privately. Reuse it for future builds of the same display. If moving computers, restore it **before** running init.

Connect the board and run from the repository root with the virtual environment active.

```sh
pio device list
pio run
python scripts/size.py
pio run --target upload
pio device monitor --baud 115200
```

If there are multiple serial devices, use `pio run --target upload --upload-port PORT` and `pio device monitor --port PORT --baud 115200` with the actual port. If no port appears, check the cable and USB serial driver. If the uploader stalls at Connecting, hold BOOT during connection and release once writing starts.

1. Tap the calibration targets with a stylus or fingertip. Join the **baby-care-…** network shown on the panel using its displayed key.
2. Follow the captive portal to choose your home network. If it does not open, browse to `http://192.168.4.1/` while connected to the setup network. The portal times out after three minutes and retries on reboot.
3. Wait for Wi-Fi, NTP and MQTT. Check all three tabs. A retained diaper summary alone cannot enable logging. The display requests a live refresh and blocks logging on stale data. The first tap on a sleeping display only wakes it.
4. When a real care event occurs, log it once and check the Huckleberry journal. If confirmation times out, check the journal before retrying. Diaper status is shared, so simultaneous identical submissions from different displays cannot be distinguished.

## 4. Updates, more displays and recovery

Find the board's name in the serial log or listen to `huckleberry/display/+/availability`. Record which name belongs to each room. The sibling `build` topic reports the firmware version. For the next update, replace the example hostname with that board's name or private IP.

```sh
pio run
python scripts/size.py
python scripts/update.py baby-care-123456789abc.local
```

Keep power connected and allow the display to connect back to the uploader through your LAN firewall. Check for an online message, the expected build and both fresh summaries after reboot. Startup verification checks local boot progress independently of Home Assistant.

Flash additional E32R40T boards over USB with the same application. Each board gets a unique hardware-based name. Calibrate and configure Wi-Fi separately. Avoid cloning the complete flash because it contains per-board state.

Keep the two-slot `min_spiffs` layout. Each application slot holds 1,966,080 bytes. If an update cannot boot, the rollback guard can recover the previous slot on a rollback-enabled bootloader. If OTA is unreachable, the key is lost or the layout changes, use USB with a known-good build. Keep private backups of settings and keys. Never share compiled firmware, flash dumps, build logs, generated YAML or screenshots of live data.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| No data on either tab | Broker address, credentials, topic ACLs and Wi-Fi isolation. Run both refresh checks and inspect automation traces. |
| Care data stale or missing | Verify internet time on the ESP32, the child's calendar, calendar.get_events and the Huckleberry integration. A summary older than three minutes blocks that page's writes. |
| Wrong daily totals | Compare Home Assistant's time zone with the firmware rule and inspect the event text in the calendar. A combined change counts once and contributes to both totals. Dry checks are excluded. Saved sleep sessions are separate from active timers. |
| Duplicate entries | Look for duplicate automations or retained commands. Stop sending writes until corrected. The existing bridge has no server-side deduplication. |
| OTA hostname unavailable | Use the current LAN IP and check multicast DNS, the original key and the firewall. |
| Wrong colors or touch | Verify the exact model, controller, wiring and board revision before changing calibration or driver flags. |

## Code and tests

| Path | Purpose |
| --- | --- |
| [platformio.ini](platformio.ini) | ESP32 platform, pinned libraries, SPI pins, display and touch configuration |
| [src/main.cpp](src/main.cpp) | Rendering, touch, timers, local storage, Wi-Fi and MQTT |
| [include](include/) | Configuration, feeding preferences, OTA guard, bitmap decoder and compressed artwork |
| [home_assistant](home_assistant/) | Local automation generator, diaper actions and calendar summary templates |
| [scripts](scripts/) | Firmware size checks, key initialization and targeted OTA upload |
| [assets](assets/) | Design source, example preview, artwork packer and Manrope font with its [OFL](assets/fonts/OFL-Manrope.txt) |
| [tests](tests/) | Simulated peripherals, touch flows, OTA and rendering regressions, template tests |

After the first build, use Python and a C++17 compiler on a little-endian host. The tests use fake peripherals and synthetic journal data.

```sh
python tests/bridge.py
python tests/check.py
# Optional with a compiler that supports AddressSanitizer and UBSan
SANITIZE=1 python tests/check.py
```

The host suite checks 14 RGB565 screen references and decoded artwork. It cannot verify a physical panel or the actions available in your installation. No browser tools are needed to flash. For artwork changes only, install Node.js, run `npm install --no-save playwright pngjs sharp`, then `npx playwright install chromium` and `node assets/night/render.cjs candidate.h`. Inspect the candidate before replacing the checked-in header. Browser versions and operating system emoji fonts can change the rendered result.

## License

The project code is available under the [MIT License](LICENSE). The bundled Manrope font remains under the [SIL Open Font License 1.1](assets/fonts/OFL-Manrope.txt).

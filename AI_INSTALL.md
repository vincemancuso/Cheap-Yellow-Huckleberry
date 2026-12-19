# Install Cheap Yellow Huckleberry with an AI coding agent

## For the person installing the display

Open a coding agent on a computer that can reach your Home Assistant server and connect to the display by USB. A cloud-only agent can prepare files, but needs access to a local runner to flash hardware. Have the display, a USB data cable, a phone and your Home Assistant administrator sign-in available.

**Copy this prompt into your agent.**

> Install Cheap Yellow Huckleberry from https://github.com/vincemancuso/Cheap-Yellow-Huckleberry using AI_INSTALL.md in that repository. Inspect my setup first. Do the configuration, build, tests and installation you can perform with my authorized tools. Ask me for missing decisions and guide me through physical steps one at a time. Keep credentials out of chat. Confirm the child profile and display before making live changes. Use only read-only care checks. Tell me what actually passed and what remains unverified.

You can pause and resume. If the agent asks for a password, enter it directly in the relevant sign-in page, protected input or private local file. Never paste credentials or a child's care history into the conversation.

---

## Instructions for the coding agent

Follow this guide through verification. **Ask the human** blocks are suggested prompts. Ask only for information you cannot establish safely. Group related questions, carry answers forward and resume work after each handoff. Use the [README](README.md) for hardware links, screenshots, troubleshooting and manual installation.

### 1. Identify the installation

Inspect the OS, repository, local changes, attached serial devices and available Home Assistant and MQTT connections. Discover existing installations before creating anything. Determine whether you can administer Home Assistant, reach the broker and access USB or OTA. A connector that can read states may lack permission to edit automations.

> **Ask the human** — “Is this a first installation, another display for the same child, or an update? What model is printed on the board? Which display or room are we setting up? If Home Assistant isn't connected here, can you open it locally or connect an authorized integration?”

| Situation | Path |
| --- | --- |
| First E32R40T | Configure Home Assistant once, build and flash over USB. |
| Additional E32R40T for the same child | Verify and reuse the existing automations, helper and topics. Flash the new board by USB and calibrate separately. |
| Existing installation | Preserve local settings, original OTA key and recovery image. Compare current mappings before changing anything. Use targeted OTA only with a known compatible partition layout. |
| Different PCB, uncertain touch controller or different child on the same topics | Pause the affected deployment. Confirm hardware or design separate topic mappings first. The shipped configuration supports one child per topic set. |

The tested board is the **E32R40T**, 4-inch 320 × 480, ESP32 with ST7796-family display and XPT2046 resistive touch. Confirm the model even if the serial adapter is recognized. A generic “CYD” listing is insufficient.

### 2. Prepare a private working copy

Use an existing checkout if present. Otherwise run these commands in a new location.

```sh
git clone https://github.com/vincemancuso/Cheap-Yellow-Huckleberry.git
cd Cheap-Yellow-Huckleberry
```

Read [platformio.ini](platformio.ini), [display_config.h](include/display_config.h), [the settings example](home_assistant/settings.example.json) and [the generator](home_assistant/display_bridge.py). Check for local modifications. Preserve them. Use Python 3.11+ and Git. Run the following from the project root, reusing a suitable virtual environment if available.

```sh
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
pio device list
git check-ignore include/secrets.h include/ota_secret.h .device/ota.key home_assistant/settings.json home_assistant/generated/care.yaml home_assistant/generated/diapers.yaml
```

On Windows use `py -3 -m venv .venv` with a suitable interpreter and `.venv\Scripts\Activate.ps1` in PowerShell. Alternatively invoke the environment's Python and PlatformIO executables by full path. Check all six paths are ignored and none are tracked before writing private data. Keep local configuration, generated YAML, build artifacts and backups private. Do not commit or push installation changes.

### 3. Connect Home Assistant and identify the child

Use an authorized Home Assistant connector or a signed-in local browser. If a step requires human access, open the relevant page when possible, give the exact next action, then verify the result. Continue independent local work while waiting.

1. Check the Home Assistant time zone and existing [MQTT integration](https://www.home-assistant.io/integrations/mqtt/). Reuse a working broker. For a new Home Assistant OS installation, set up the Mosquitto broker app, start it, enable automatic startup and configure the discovered MQTT integration. For other installations, use an accessible broker. Choose a LAN endpoint the ESP32 can resolve, not an internal container name.
2. Provide a dedicated display broker account. Allow publish to `huckleberry/diaper/command`, `huckleberry/care/command`, and the board's `huckleberry/display/<hostname>/availability` and `/build` topics. Allow subscribe to `huckleberry/diaper/status`, `huckleberry/care/status` and `huckleberry/care/ack`. Home Assistant subscribes to commands and publishes summaries and acknowledgments. Use a trusted private LAN. MQTT and OTA traffic are unencrypted.
3. Check for [Woyken's Huckleberry integration](https://github.com/Woyken/huckleberry-homeassistant#installation). If absent, follow its installation instructions. With HACS, add the upstream URL as an Integration under custom repositories, download Huckleberry and restart Home Assistant at an agreed time. If HACS is absent, offer the upstream manual installation option. Preserve a backup before changing an existing integration.

> **Ask the human** — “I need you to sign in directly under Settings → Devices & services → Add integration → Huckleberry. Let me know when the child devices appear. Which profile should this display use? You can select it locally without sharing a name.”

4. Find the selected child's calendar and four sensors under **Settings → Devices & services** or **Developer tools → States**. Confirm the calendar is enabled and available. Check that the Huckleberry actions referenced by the generator and [diaper template](home_assistant/diapers.yaml) exist under **Developer tools → Actions** without executing them.
5. Find or create a dedicated diaper rash toggle under **Settings → Devices & services → Helpers → Create helper → Toggle**. Start a new helper off. Preserve the state of an existing helper.
6. Populate the following fields in `home_assistant/settings.json`. Copy the example only if the destination is absent. Do not derive IDs from a person's name.

| Field | Required value |
| --- | --- |
| `device_id` | The child's 32-character lowercase hexadecimal Home Assistant device ID. In Developer tools → Template evaluate `{{ device_id('sensor.example_sleep') }}` using the actual sleep entity. Cross-check against the child's device page. |
| `calendar` | The child's event entity beginning with `calendar.` |
| `diaper`, `bottle`, `sleep`, `nursing` | Four distinct `sensor.` entity IDs belonging to the same child |
| `rash` | The dedicated `input_boolean.` helper entity ID |

> **Ask the human if discovery is incomplete** — “Please open the selected child's device page and fill the missing fields in the local settings.json. I'll point out which fields are missing and validate them without printing their values.”

### 4. Install both automations exactly once

```sh
python tests/bridge.py
python home_assistant/display_bridge.py
```

The test uses synthetic data. The generator only writes local files. Inspect both outputs privately. Verify the device and entity mappings, queued mode, command topics and absence of unresolved placeholders. The source `home_assistant/diapers.yaml` alone lacks the generated summary payload.

Before enabling listeners, check for existing automations consuming either command topic, including disabled copies, and any retained command messages. If a retained command exists, pause installation and resolve it with the broker owner before enabling listeners. Never replay a command. Back up any automation you plan to replace. Show a short, redacted plan identifying changes and confirm the selected profile with the human.

- Use an authorized automation editor to install `home_assistant/generated/diapers.yaml` and `home_assistant/generated/care.yaml` as **two separate automations**. Update matching automations in place. Skip unchanged ones. Preserve unrelated configuration.
- If the human must do this, cue them with “Open Settings → Automations & scenes → Create automation → Create new automation → ⋮ → Edit in YAML. Replace the editor contents with the first generated file, save and enable. Repeat in a separate automation for the second file. If the automations already exist, edit those instead.”
- Confirm one active listener per command workflow. Check traces for template, calendar or service errors. A second display needs no additional automations.

**Read-only care check.** Subscribe to the two reply topics first. Distinguish retained snapshots from new deliveries. Using the MQTT connector or the MQTT integration's Configure page, publish only these requests with **Retain off**.

| Topic | Exact payload | Require a new reply |
| --- | --- | --- |
| `huckleberry/diaper/command` | `refresh` | `huckleberry/diaper/status` with count_today and source |
| `huckleberry/care/command` | `{"cmd":"refresh"}` | `huckleberry/care/status` with a recent Unix ts and a history array |

Report pass or failure without showing payloads. Resolve missing replies before commissioning. Never test with dummy logs, timer changes or rash toggles. A timeout on a real entry means check the journal before trying again.

### 5. Configure firmware and run checks

> **Ask the human** — “Can you confirm the board can join a 2.4 GHz network and reach the broker? I'll match the Home Assistant time zone. Would you like the default 58% brightness and ten-minute screen timeout?”

Copy [secrets.example.h](include/secrets.example.h) to `include/secrets.h` only if absent. Populate the broker host, TCP port (normally 1883) and dedicated username. Use a protected local secret mechanism or have the human edit the private file directly.

> **Private entry cue** — “Set MQTT_PASSWORD to the display account password and WIFI_SETUP_PASSWORD to a unique 12–20 character temporary network password in include/secrets.h. Save locally and tell me when ready. Keep your home Wi-Fi password for the device setup page.”

Validate required fields without printing secrets. Ensure no sample values remain. Escape quotes and backslashes correctly in C++ strings. Do not put Huckleberry credentials or a Home Assistant token on the board.

In `include/display_config.h`, set `kTimezone` to the equivalent POSIX rule for the confirmed location. Account for daylight saving. Use UTC0 only for UTC. Apply chosen brightness and sleep duration in milliseconds. Leave the shipped topics paired with the automations.

For an existing installation, locate or restore the original `.device/ota.key` **before** running init. If missing, explain that OTA cannot authenticate and arrange a USB recovery. Never silently rotate a key. For a new installation, init creates the key and derives the ignored header. Ask the human to save a private backup.

```sh
python scripts/update.py init
pio run
python scripts/size.py
python tests/bridge.py
python tests/check.py
```

The firmware build installs the ArduinoJson headers used by the host tests. Use a C++17 compiler on a little-endian host for the latter. If necessary run them on an appropriate local Unix-like environment. Check the two 1,966,080-byte slots, image size, bridge tests, feeding, artwork, OTA, display tests and all 14 reference frames. Investigate failures. Do not change expected hashes to bypass a failure or label skipped checks as passing.

### 6. Flash the confirmed target

> **Ask the human** — “Please connect only the intended display using a USB data cable, or identify its existing OTA hostname. Is it safe to replace its firmware now? Does it contain anything you need to preserve?”

Match the port by comparing `pio device list` before and after connection. Confirm ambiguous targets. Preserve a known-good image and settings when available. Do not erase flash or clone another board's settings. Close any serial monitor holding the port. Use **one** route below, substituting the verified target.

**First installation or recovery over USB**

```sh
pio run --target upload --upload-port PORT
pio device monitor --port PORT --baud 115200
```

If connection stalls, check the cable and serial driver. Ask the human to hold BOOT during connection and release when writing starts. Stop the monitor once startup has been checked.

**Existing compatible installation over Wi-Fi**

```sh
python scripts/update.py TARGET_HOSTNAME_OR_PRIVATE_IP
```

Use the specific board's known address, original key and matching partition layout. Keep power connected. Wait for reboot and validation. If the upload outcome is unclear, inspect build and availability before considering another attempt.

### 7. Guide first boot and verify

Give only the next applicable cue. Wait for the person to finish before continuing.

> **Calibration** — “Tap the four calibration targets if they appear. Tell me when you see the Wi-Fi setup screen or main display.”

> **Wi-Fi** — “On your phone, join the baby-care network whose name matches this display. Use the setup key shown on the panel. Choose your home 2.4 GHz network and enter its password there. If the portal doesn't open, visit http://192.168.4.1/ while connected to the display. Tell me when it reconnects.”

> **Physical check** — “Do the time and summaries look right? Tap only the bottom tabs to check Diapers, Feeding and Sleep. Tap the top power button, then tap once to wake. Did each screen respond as expected?”

Watch startup through serial or MQTT. Verify the intended board reports online and the expected build on `huckleberry/display/<hostname>/availability` and `huckleberry/display/<hostname>/build`. Confirm live refreshes again. A retained build string alone cannot prove a successful boot. Allow time for clock synchronization and a second diaper summary. Diagnose stale data, time-zone issues and automation errors with the [troubleshooting table](README.md#troubleshooting).

If a change breaks an existing installation, disable only the newly introduced conflicting listeners, restore backed-up versions as needed and verify refreshes. Use the previous compatible application or USB recovery if firmware recovery is necessary. Tell the human what changed before a disruptive recovery step.

### 8. Hand off

Provide a short private report with the installed build, room or device alias, checks passed, checks not performed, any recovery steps and the next action. Tell the person where the local settings and OTA key are stored without displaying their contents. Explain how to target this display for future updates. Leave other displays and automations unchanged.

If blocked, record the last successful step and ask one concrete question that will unblock the next step. Do not claim physical verification without observing the hardware or receiving confirmation. Real write validation can wait until the person logs their next genuine event.

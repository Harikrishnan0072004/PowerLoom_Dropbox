# OTA Portal Crash on ESP32-S3 — Root Cause and Fix

**Date:** 2026-10-31
**Board:** ESP32-S3-WROOM-1, 16 MB flash
**Core:** Arduino-ESP32 3.3.12
**Feature set:** `DROPBOX_FEATURE_WIFI=1`, `DROPBOX_FEATURE_OTA=1`

| | |
|---|---|
| Symptom | Device resets when starting the OTA portal (menu `3` → `A`) |
| Root cause | PSRAM enabled in the build on a board/config where PSRAM use is not reliable |
| Fix | Build with `PSRAM=disabled` |
| Status | Portal starts and stays up with PSRAM disabled; OTA upload still requires an end-to-end hardware test |

## 1. Trigger path

Keypad menu → `3` (OTA update) → `A` (confirm) → `wifi_portal_start()` creates
`portal_task` pinned to Core 0 (`src/features/connectivity/wifi_portal.cpp:527`).
Crash occurred inside that task while bringing up WiFi, at a different line on
each run.

## 2. Observed failure signatures (serial excerpts)

The same trigger produced three different failures during debugging, all before
the portal web page was ever reachable.

**(a) Heap corruption — first observed**

```
assert failed: block_trim_free tlsf_control_functions.h:548
```

TLSF assertion means the heap metadata itself was damaged; this is not an
ordinary out-of-memory error.

**(b) Interrupt watchdog on Core 0**

```
Guru Meditation Error: Core 0 panic'ed (Interrupt wdt timeout on CPU0)
[WiFi] heap free: 205996, psram free: ... (after MDNS)
```

**(c) Task watchdog reset — the most frequent signature**

```
rst:0x8 (TG1WDT_SYS_RST)
```

`TG1WDT_SYS_RST` means the IDLE task on CPU0 was starved for the 5 s task
watchdog period (`CONFIG_ESP_TASK_WDT_TIMEOUT_S=5`,
`CONFIG_ESP_TASK_WDT_PANIC=y`) — a task on Core 0 stopped yielding.

**(d) Unrelated, fixed separately**

```
[EEPROM] run-state save FAILED (I2C error)
```

Hundreds of consecutive I2C failures from the run-state EEPROM. Fixed by adding
a 5-attempt retry cap in `src/features/storage/eeprom_storage.c`; the EEPROM
self-test then passed. This was not the cause of the resets.

Note that the crash point moved between runs (task start, after AP start, after
captive portal start, at `server.begin()`), which ruled out a single bad line of
code as the cause.

## 3. Hypotheses tested and rejected

| Hypothesis | Test | Result |
|---|---|---|
| Portal task stack too small | 8192 → 16384 → 32768 bytes | No change |
| Wrong core / core contention | Moved portal task Core 0 ↔ Core 1, added 3 s delay on Core 1 | Crash moved earlier, no fix |
| mDNS task starving CPU0 | Disabled `MDNS.begin()` | No change |
| WiFi transmit power / supply sag | `WIFI_POWER_19_5dBm` → `WIFI_POWER_8_5dBm`, moved before AP start | No change |
| Portal implementation bug | Compared against the working panel project | Code identical (empty diff) |
| Wrong platform config | Compared sdkconfig with the working project | Key values identical |
| Flash/PSRAM mode config (QIO vs DIO, QUAD vs OCT menu) | Compared with working project build | Identical in both builds |
| **PSRAM in use** | **Built with `PSRAM=disabled`** | **Portal starts, no reset** |

Comparison with the known-working project
(`jacquard_product/ESP32S3_WIFI_MODBUS/ESP32_S3_FRONT`):

- `reference/wifi_portal.cpp` and that project's `wifi_portal.cpp` are
  byte-identical, and that is the same logic as
  `src/features/connectivity/wifi_portal.cpp`.
- Both use Arduino-ESP32 3.3.12.
- Both sdkconfigs agree on `CONFIG_SPIRAM_MODE_QUAD`,
  `CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP=y`, `CONFIG_ARDUINO_RUNNING_CORE=1`,
  `CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0=y`.

So the portal logic, core affinity, watchdog configuration and the WiFi/PSRAM
sdkconfig flags are not what differs. The remaining difference was the PSRAM
menu option actually used by this board's build.

## 4. Root cause

Enabling PSRAM made WiFi the first and only consumer of external RAM, and that
path is not reliable on this configuration:

- `CONFIG_SPIRAM_USE_MALLOC=y` — `malloc()` may return PSRAM.
- `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096` — allocations below 4 KB always
  stay in internal RAM.
- `CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP=y` — the WiFi/lwIP driver is explicitly
  allowed to allocate from PSRAM.

Normal machine operation only makes small, short-lived allocations, so it stays
entirely in internal RAM and never touches PSRAM. The portal is the first code
path that starts WiFi; the WiFi driver then places its larger buffers in PSRAM.
When those accesses return corrupt data, the failure surfaces either as TLSF
heap-metadata corruption (signature *a*) or as a WiFi task spinning on Core 0
until the watchdog fires (signatures *b* and *c*). This also explains why the
fault appeared at a different point on each run: it depends on which allocation
happened to be damaged first.

The exact reason PSRAM is unreliable here (module/option mismatch, or marginal
PSRAM timing on this board) has not been separated yet; see §6 for how to test
it if PSRAM is ever required.

## 5. Fix

Build the ESP32-S3 target without PSRAM:

```bash
# before
--fqbn "esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc"

# after
--fqbn "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc"
```

In `Tools/multi_board_gui.py`, `ESP32-S3-WROOM-1`:

```python
"fqbn_base": "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB",
```

Result: the portal AP starts, the web server runs, and the device stays up.

After changing this board option, build the firmware and flash it once over
USB/serial. OTA is handled by the currently running image, so changing the
build setting alone does not affect an image that is already rebooting during
an upload. Once the PSRAM-disabled image is running, retry OTA and confirm the
portal reports that the image was written and verified.

## 6. If PSRAM is needed later

1. Read the marking on the module shield:
   - `N16R8` → 8 MB **octal** PSRAM → requires `PSRAM=opi`
   - `N16R2` → 2 MB **quad** PSRAM → requires `PSRAM=enabled`
2. Board menu mapping (`boards.txt` of core 3.3.12):

   | Menu option | `psram_type` | Precompiled libs | Mode |
   |---|---|---|---|
   | `PSRAM=disabled` | `qspi` | `qio_qspi` / `dio_qspi` | none |
   | `PSRAM=enabled` | `qspi` | `qio_qspi` / `dio_qspi` | QUAD |
   | `PSRAM=opi` | `opi` | `qio_opi` / `dio_opi` / `opi_opi` | OCT |

3. Soak test: boot log must report the expected PSRAM size, `/info` must show
   a non-zero `freePsram`, then leave the portal running for at least 10 minutes
   while loading `/`, `/scan`, `/info` and `/running`.
4. Fail criteria: any reset, `rst:0x8`, TLSF assertion, or `freePsram` reported
   but the portal not staying up.

## 7. Why disabling PSRAM is safe for this firmware

- No code uses external RAM directly: no `ps_malloc`, `ps_calloc`,
  `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`.
- `ESP.getFreePsram()` appears only in log lines and the `/info` JSON
  (`wifi_portal.cpp:206, 392, 414, 432, 437, 455`).
- Design storage is LittleFS on the `littlefs` partition plus I2C EEPROM
  (`src/platform/platform_arduino.cpp:169-236`,
  `src/features/storage/eeprom_storage.c`) — internal RAM only.
- The largest static buffer in the sketch is 256 bytes
  (`platform_arduino.cpp:33`).
- Internal heap has ample headroom; the portal previously started with
  ~205–264 KB free internal RAM. With PSRAM off, WiFi buffers come from
  internal RAM instead, which is the same regime the working panel project uses.

## 8. Verification checklist

```bash
grep -o '"fqbn": "[^"]*"' build/esp32.esp32.esp32s3/build.options.json   # no PSRAM=opi
grep -c 'BOARD_HAS_PSRAM' build.log                                      # expect 0
```

- [ ] Portal starts from the keypad menu and the AP appears
- [ ] `/`, `/info`, `/running`, `/link` load; scan returns networks
- [ ] `/info` shows `"freePsram":0`
- [ ] Portal left running 10+ minutes with no reset
- [ ] Exit portal (`*`) and run the machine normally
- [ ] No `rst:0x8`, no TLSF assertion, heap not falling monotonically

## 9. Remaining work

1. Upload `build/dropbox.ino.bin` through the portal and confirm flash, reboot
   and `ota_confirm_boot()` (60 s rollback-protection window).
2. Restore, one change at a time, each followed by a portal soak test:
   mDNS, TX power `19.5 dBm`, portal task stack back to 8 KB.
3. Remove debugging leftovers: the 3 s delay in the OTA menu branch, the
   `[DEBUG] ... core` prints, the heap `printf` lines around AP/mDNS/server.
4. Correct the LCD line that still shows `http://tilt-loom.local` while mDNS is
   disabled — show the AP IP instead.
5. Confirm whether `ESP32-S3-WROVER` / `ESP32-S3-DevKitC` presets in
   `Tools/multi_board_gui.py` need the same PSRAM correction for their boards.

# CMake build

The default CMake target builds the feature modules as a C static library.
It uses the `basic_dropbox` product profile:

```powershell
cmake -S . -B build
cmake --build build
```

Select a different product profile with `DROPBOX_MODEL`:

```powershell
cmake -S . -B build-advanced -DDROPBOX_MODEL=advanced_dropbox
cmake --build build-advanced
```

Choose the board architecture with `DROPBOX_ARCH` (`RP2040`, `ESP32`, or
`ESP32-S3`):

```powershell
cmake -S . -B build-esp32 -DDROPBOX_ARCH=ESP32
cmake --build build-esp32
```

For ESP32-S3-WROOM-1:

```powershell
cmake -S . -B build-esp32s3 -DDROPBOX_ARCH=ESP32-S3
cmake --build build-esp32s3
```

The ESP32-S3-WROOM-1 target selects its pin map from
`include/board_esp32_s3_wroom1.h`. When using the Espressif Arduino core,
`board_config.h` selects it automatically from the ESP32-S3 target macro.

Model profiles request features, while the selected board header supplies
chipset capabilities. `feature_macros.h` disables requested Wi-Fi, BLE, OTA,
USB mass-storage, warp-sense, and weft-sense features when the board does not
provide the corresponding supported backend. For example, RP2040 disables
Wi-Fi, BLE, and OTA even when a product profile requests them. BLE, USB
mass-storage, warp-sense, and weft-sense are currently disabled on all boards
because their board backends are not implemented.

The basic profile is the currently tested model configuration. Board
capability gating keeps unsupported optional backends disabled in the
effective feature set for all profiles.

The startup LCD banner defaults to `TilT Pvt Ltd` and is shown for two seconds.
Change `DROPBOX_BOOTUP_BANNER` in `include/boot_banner.h` to customize it.

## Build with Arduino CLI

Install Arduino CLI and the board cores first. The core installation commands
are in [`README.txt`](../README.txt). From
the project root, compile each board with its own command:

```sh
arduino-cli compile --fqbn rp2040:rp2040:rpipico .
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli compile --fqbn esp32:esp32:esp32s3 .
```

These commands build the Raspberry Pi Pico (RP2040), ESP32-WROOM, and
ESP32-S3-WROOM-1 respectively, using the default `basic_dropbox` profile.
Arduino CLI compiles for one board per command; run all three commands to
build all supported boards. These commands compile only and do not upload
firmware. For upload commands, see the same `README.txt` flashing instructions.

To select a product profile explicitly, pass its model macro to both the C and
C++ compilers. For example, this command explicitly selects the currently
supported `basic_dropbox` profile:

```sh
arduino-cli compile --fqbn rp2040:rp2040:rpipico \
  --build-property "compiler.c.extra_flags=-DDROPBOX_MODEL=DROPBOX_MODEL_BASIC_DROPBOX" \
  --build-property "compiler.cpp.extra_flags=-DDROPBOX_MODEL=DROPBOX_MODEL_BASIC_DROPBOX" \
  .
```

Replace `BASIC_DROPBOX` in both flags to select a different profile. The
`advanced_dropbox` and `latest_dropbox` profiles currently fail to compile
because their enabled optional backends are not implemented.

## Arduino firmware library

To compile the sketch and Arduino platform adapter, configure with an Arduino
toolchain file and provide the include directories for the selected Arduino
core and its required libraries:

```powershell
cmake -S . -B build-rp2040 `
  -DCMAKE_TOOLCHAIN_FILE=path/to/arduino-toolchain.cmake `
  -DDROPBOX_BUILD_ARDUINO_FIRMWARE=ON `
  -DDROPBOX_ARCH=RP2040 `
  "-DDROPBOX_ARDUINO_INCLUDE_DIRS=path/to/core;path/to/variant"
cmake --build build-rp2040
```

Set `DROPBOX_ARCH` to `ESP32` for ESP32-WROOM or `ESP32-S3` for
ESP32-S3-WROOM-1. Both use the Espressif ESP32 Arduino core. The optional
`DROPBOX_ARDUINO_LIBRARIES` cache variable can name CMake targets or libraries
needed by the final firmware consumer. `dropbox_firmware` is a static library;
the board-specific toolchain/application remains responsible for the final
executable, upload, and device-specific link settings.

## Flashable Arduino images

For complete firmware images using the installed Arduino cores, enable the
Arduino CLI targets:

```powershell
cmake -S . -B build/arduino `
  -DDROPBOX_ENABLE_ARDUINO_CLI_TARGETS=ON `
  -DDROPBOX_MODEL=basic_dropbox
cmake --build build/arduino --target firmware_all --parallel 1
```

This provides individual targets `firmware_rp2040`, `firmware_esp32_wroom`,
and `firmware_esp32_s3`, plus `firmware_all`. If Arduino CLI is not on `PATH`,
pass its executable with `-DDROPBOX_ARDUINO_CLI=<path-to-arduino-cli>`.

Images are written under `build/arduino/flash/`: RP2040 produces `.uf2` and
`.bin` files; the ESP32 targets produce application `.bin` files alongside
bootloader and partition binaries. The Arduino CLI upload commands in
`README.txt` can be used to flash connected boards.

## ESP32 OTA images

OTA is opt-in and only supported on ESP32-WROOM and ESP32-S3-WROOM-1. Copy
`include/ota_config.example.h` to the ignored local file
`include/ota_config.h`, then set the device Wi-Fi credentials, HTTPS manifest
URL, server CA certificate, and ECDSA P-256 public key. Set
`DROPBOX_FIRMWARE_VERSION` to the release's major.minor.patch value when
configuring the build. The same version is embedded in the firmware, shown at
startup, and checked by the OTA updater. The default comes from
`include/firmware_version.h`, which is used directly by non-CMake Arduino
builds. Do not put the signing private key in the firmware repository.

Configure and build the ESP32 OTA images:

```powershell
cmake -S . -B build/ota `
  -DDROPBOX_ENABLE_ARDUINO_CLI_TARGETS=ON `
  -DDROPBOX_ENABLE_OTA=ON `
  "-DDROPBOX_FIRMWARE_VERSION=1.2.3" `
  -DDROPBOX_MODEL=basic_dropbox
cmake --build build/ota --target firmware_esp32_wroom firmware_esp32_s3
```

This firmware requires operator confirmation in the keypad menu and rejects
updates if the encoder moves during a ten-second idle check or while the
image is being downloaded. The manifest is signed over the exact bytes:

```text
version=<major.minor.patch>
url=<https HTTPS image URL>
size=<image size in bytes>
sha256=<64 lowercase hex characters>
```

Include a newline after the `sha256` line when signing. The manifest adds
`signature=<base64 DER ECDSA signature>` on a separate line. The signature
is ECDSA P-256 over SHA-256 of the four canonical lines above, including
their trailing newlines. The updater checks the signature and downloaded
image hash before selecting the new OTA slot. The new application confirms
itself on startup; the ESP32 Arduino cores enable rollback for these targets.

The root `partitions.csv` is a 4 MB layout with two 1.625 MB OTA slots, a
512 KB LittleFS partition, NVS, OTA metadata, and a coredump partition. Use
only with 4 MB flash modules; do not select a larger flash size without
adjusting the partition table.


 grep -o "DROPBOX_FEATURE_[A-Z_]*=[01]" build.log | sort -u

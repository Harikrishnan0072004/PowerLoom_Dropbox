DROPBOX FIRMWARE PROJECT
========================

PROJECT FOLDERS
---------------

compile_stubs/
    Local stub files used for compile-time checks when Arduino board
    toolchains or libraries are unavailable.

docs/
    Project documentation, including CMake build instructions.

include/
    Shared project headers and configuration headers.
    board_esp32_wroom.h, board_esp32_s3_wroom1.h, and board_rp2040.h
    contain board-specific GPIO assignments and feature capabilities.
    boot_banner.h contains the configurable LCD startup banner.
    firmware_version.h provides the default firmware semantic version.

include/features/
    Public headers grouped by feature:
      connectivity/  BLE and Wi-Fi
      display/       LCD
      indicators/    LED and BCD display handling
      sensors/       Encoder, warp, and weft sensors
      storage/       EEPROM, LittleFS, and USB mass storage

models/
    Product feature profiles. Each profile describes the feature macros
    requested for a product, for example basic_dropbox.h. Unsupported
    chipset-dependent features are disabled by the selected board header.
    Firmware version reporting is enabled in all product profiles.

src/features/
    C implementation files grouped by feature:
      connectivity/  BLE and Wi-Fi
      display/       LCD
      indicators/    LED and BCD display handling
      sensors/       Encoder, warp, and weft sensors
      storage/       EEPROM and USB mass storage

src/platform/
    Arduino-specific C++ adapter that connects the C application modules
    to Arduino APIs. It is under src/ so Arduino CLI/IDE includes it when
    compiling the sketch.

test/
    Utility scripts and test-related files. list_features.ps1 lists product
    models and their enabled features.

ROOT FILES
----------

CMakeLists.txt
    CMake project definition.

dropbox.ino
    Arduino application sketch and main machine behavior.

.clang-format
    Source formatting configuration.


BUILDING WITH CMAKE
-------------------

Requirements:
    CMake 3.20 or newer.
    A C compiler and C++ compiler.
    For flashable board images: Arduino CLI and the board cores listed below.

WINDOWS
-------

  cmake -S . -B build/firmware-mingw64 -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DDROPBOX_ENABLE_ARDUINO_CLI_TARGETS=ON -DDROPBOX_MODEL=advanced_dropbox
  cmake --build build/firmware-mingw64 --target firmware_rp2040
  cmake --build build/firmware-mingw64 --target firmware_esp32_wroom
  cmake --build build/firmware-mingw64 --target firmware_esp32_s3
  

  cmake -S . -B build/firmware-mingw64 -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DDROPBOX_ENABLE_ARDUINO_CLI_TARGETS=ON -DDROPBOX_MODEL=basic_dropbox
  cmake --build build/firmware-mingw64 --target firmware_rp2040
  cmake --build build/firmware-mingw64 --target firmware_esp32_wroom
  cmake --build build/firmware-mingw64 --target firmware_esp32_s3
  
  cmake -S . -B build/firmware-mingw64 -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DDROPBOX_ENABLE_ARDUINO_CLI_TARGETS=ON -DDROPBOX_MODEL=latest_dropbox
  cmake --build build/firmware-mingw64 --target firmware_rp2040
  cmake --build build/firmware-mingw64 --target firmware_esp32_wroom
  cmake --build build/firmware-mingw64 --target firmware_esp32_s3

LINUX (UBUNTU)
--------------

Install CMake and a native C/C++ toolchain:

    sudo apt update
    sudo apt install cmake build-essential

Install Arduino CLI using the official Arduino CLI installation instructions
and ensure `arduino-cli` is available in the shell. From the project root,
configure and build the C feature library:

    cmake -S . -B build/ubuntu -DDROPBOX_ARCH=RP2040 \
      -DDROPBOX_MODEL=basic_dropbox
    cmake --build build/ubuntu --parallel

Configure and build flashable images for all three boards:

    cmake -S . -B build/ubuntu-firmware \
      -DDROPBOX_ENABLE_ARDUINO_CLI_TARGETS=ON \
      -DDROPBOX_MODEL=basic_dropbox
    cmake --build build/ubuntu-firmware \
      --target firmware_all --parallel 1

To build only one board image, use `firmware_rp2040`,
`firmware_esp32_wroom`, or `firmware_esp32_s3` instead of `firmware_all`.
If Arduino CLI is not on PATH, add
`-DDROPBOX_ARDUINO_CLI=/path/to/arduino-cli` to the configure command.

Product profiles are selected with `DROPBOX_MODEL` (for example,
`-DDROPBOX_MODEL=basic_dropbox`) and board architecture with `DROPBOX_ARCH`
(`RP2040`, `ESP32`, or `ESP32-S3`). Board capability declarations disable
profile features that do not have a supported backend for the selected
chipset; see `docs/cmake-build.md` for the current capability list.


FLASHING TO BOARDS
------------------

The project uses Arduino CLI for board core installation and direct
compilation/upload. Install the relevant cores once; the CMake firmware
targets use these same installed cores. The default product profile is
basic_dropbox.

RASPBERRY PI PICO / RP2040
--------------------------

Add and install the Earle Philhower RP2040 Arduino core:

    arduino-cli config add board_manager.additional_urls https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
    arduino-cli core update-index
    arduino-cli core install rp2040:rp2040

Compile for the Raspberry Pi Pico:

    arduino-cli compile --fqbn rp2040:rp2040:rpipico .

To upload, connect the Pico over USB. If automatic upload does not detect it,
hold BOOTSEL while connecting the USB cable to enter the UF2 bootloader, then
run:

    arduino-cli upload --fqbn rp2040:rp2040:rpipico .

If the core or CLI asks for a port, first run `arduino-cli board list` and pass
the Pico's listed port with `-p <port>`.

ESP32-WROOM AND ESP32-S3-WROOM-1
---------------------------------

Install the Espressif Arduino core:

    arduino-cli core update-index
    arduino-cli core install esp32:esp32

Connect the board over USB and find its serial port:

    arduino-cli board list

For an ESP32-WROOM development board, compile with:

    arduino-cli compile --fqbn esp32:esp32:esp32 .

For an ESP32-S3-WROOM-1 module on an ESP32-S3 development/carrier board,
select the ESP32-S3 Dev Module board definition:

    arduino-cli compile --fqbn esp32:esp32:esp32s3 .

Upload the firmware, replacing COM5 with the port reported by `board list`
(for example, COM5 on Windows or /dev/ttyUSB0 on Linux):

    arduino-cli upload --fqbn esp32:esp32:esp32 -p COM5 .

For ESP32-S3-WROOM-1, use its matching FQBN:

    arduino-cli upload --fqbn esp32:esp32:esp32s3 -p COM5 .

If upload fails to connect, hold the board's BOOT button while the upload
starts; some ESP32 development boards require this to enter download mode.
Release BOOT after the uploader connects.

ESP32-S3-WROOM-1 uses the Espressif ESP32 Arduino core and its GPIO assignments
are maintained separately in include/board_esp32_s3_wroom1.h.

GENERATED BUILD IMAGES
----------------------

The CMake Arduino CLI targets save image files under the selected CMake
build directory, for example build/ubuntu-firmware/flash/ or
build\win11-firmware\flash\:

    <build-dir>/flash/rp2040/dropbox.ino.uf2
    <build-dir>/flash/rp2040/dropbox.ino.bin
    <build-dir>/flash/esp32-wroom/dropbox.ino.bin
    <build-dir>/flash/esp32-s3/dropbox.ino.bin

The ESP32 output folders also contain their bootloader and partition-table
binary files. Use the matching `arduino-cli upload` command above to flash
the ESP32 board so the uploader writes each image at the correct address.
For the Pico, copy the UF2 file to the RPI-RP2 drive while the board is in
BOOTSEL mode, or use the Arduino CLI upload command.

The default product profile has Wi-Fi, BLE, USB mass storage, warp sensing,
and weft sensing disabled. The advanced and latest profiles currently fail
compilation because their enabled optional backends have no implementation.

FILESYSTEM AND FIRMWARE VERSION
------------------------------

All supported boards mount a LittleFS filesystem at startup. On RP2040 it
uses the board core's reserved flash area; on ESP32-WROOM and ESP32-S3 it
uses the `littlefs` partition (512 KB in the supplied partition table).
The shared `platform_api.h` API provides mount, existence, whole-file read,
whole-file overwrite, and remove operations. Reads fail rather than truncate
when the supplied buffer is too small. A mount failure is reported on the
serial console; existing data is not automatically formatted.

For each release, set `DROPBOX_FIRMWARE_VERSION` to its semantic version when
configuring the CMake build (for example, `"-DDROPBOX_FIRMWARE_VERSION=1.2.3"`).
That version is embedded in every board image, printed at startup, and used by
OTA to reject updates that are not newer. CMake validates the major.minor.patch
format. The value in `include/firmware_version.h` is the default and is used
when building directly with Arduino CLI or the IDE.

The LCD displays `TilT Pvt Ltd` during startup for two seconds. Change
`DROPBOX_BOOTUP_BANNER` in `include/boot_banner.h` to customize the text.

ESP32 OTA UPDATES
------------------

OTA is opt-in and supported on ESP32-WROOM and ESP32-S3-WROOM-1. It uses
the dual-slot table in partitions.csv; the table is sized for 4 MB flash.
It reserves two 1.625 MB application slots and a 512 KB LittleFS partition.

Prepare local device configuration:

    Copy-Item .\include\ota_config.example.h .\include\ota_config.h

Edit include/ota_config.h and set the Wi-Fi SSID/password, HTTPS manifest
URL, server root CA certificate, and ECDSA P-256 public key.
The OTA image targets are provided only for the Wi-Fi-capable ESP32 boards.
This config file is ignored by Git. Keep the
matching signing private key offline and never add it to the repository.

Configure and build OTA-enabled ESP32 images with CMake:

    cmake -S . -B build\ota -G "Visual Studio 17 2022" -A x64 `
      -DDROPBOX_ENABLE_ARDUINO_CLI_TARGETS=ON `
      -DDROPBOX_ENABLE_OTA=ON `
      "-DDROPBOX_FIRMWARE_VERSION=1.2.3" `
      -DDROPBOX_MODEL=basic_dropbox
    cmake --build build\ota --target firmware_esp32_wroom `
      --config Release
    cmake --build build\ota --target firmware_esp32_s3 `
      --config Release

Ubuntu:

    cmake -S . -B build/ota \
      -DDROPBOX_ENABLE_ARDUINO_CLI_TARGETS=ON \
      -DDROPBOX_ENABLE_OTA=ON \
      "-DDROPBOX_FIRMWARE_VERSION=1.2.3" \
      -DDROPBOX_MODEL=basic_dropbox
    cmake --build build/ota --target firmware_esp32_wroom
    cmake --build build/ota --target firmware_esp32_s3

Firmware updates are started manually from the keypad menu and require
operator confirmation. The updater checks that the encoder stays still for
ten seconds before connecting and throughout the download; it also rejects
an active safety sensor. HTTPS certificates, manifest ECDSA P-256 signature,
monotonic semantic version, image size, and downloaded SHA-256 are checked
before the inactive slot is activated. A failed download or verification
leaves the current firmware active. The new image marks itself valid during
startup to complete ESP32 rollback handling.

The signed manifest consists of these exact UTF-8 lines, including a final
newline after the SHA-256 line:

    version=1.0.1
    url=https://updates.example.com/dropbox/dropbox.ino.bin
    size=<image size in bytes>
    sha256=<64 lowercase hexadecimal characters>

Sign those four lines with the offline ECDSA P-256 private key using SHA-256.
Add the resulting DER signature, base64-encoded, as a fifth line:

    signature=<base64 DER ECDSA signature>

The device verifies the signature over the first four lines only. The manifest
image URL must use HTTPS and the image size must fit in one OTA slot. The
ESP32-S3 and ESP32-WROOM images use the same 4 MB partition layout; verify the
module flash size before flashing.


OPTIONAL CMAKE ARDUINO LIBRARY
------------------------------

The optional `dropbox_firmware` CMake target compiles the sketch and Arduino
adapter as a static library. It requires an Arduino toolchain file and include
directories for the selected Arduino core and required libraries; it does not
perform the final board link or upload.

Example for RP2040 from PowerShell (replace the paths with local Arduino
installation paths):

    cmake -S . -B build-rp2040 `
      -DCMAKE_TOOLCHAIN_FILE=path/to/arduino-toolchain.cmake `
      -DDROPBOX_BUILD_ARDUINO_FIRMWARE=ON `
      -DDROPBOX_ARCH=RP2040 `
      "-DDROPBOX_ARDUINO_INCLUDE_DIRS=path/to/core;path/to/variant"
    cmake --build build-rp2040

For Linux shells, use backslashes for line continuation:

    cmake -S . -B build-rp2040 \
      -DCMAKE_TOOLCHAIN_FILE=path/to/arduino-toolchain.cmake \
      -DDROPBOX_BUILD_ARDUINO_FIRMWARE=ON \
      -DDROPBOX_ARCH=RP2040 \
      "-DDROPBOX_ARDUINO_INCLUDE_DIRS=path/to/core;path/to/variant"
    cmake --build build-rp2040

Use -DDROPBOX_ARCH=ESP32, or -DDROPBOX_ARCH=ESP32-S3 for an ESP32-S3-WROOM-1
target. Both use the Espressif ESP32 Arduino core. The optional
DROPBOX_ARDUINO_LIBRARIES CMake variable can specify required CMake targets
or libraries. This target produces a static firmware library; the board
toolchain/application is responsible for the final executable, linking, and
upload.


LISTING MODELS AND FEATURES
---------------------------

From PowerShell at the project root, list available models:

    .\test\list_features.ps1 -ListModels

List features for the model selected by the default in
include/feature_macros.h:

    .\test\list_features.ps1

List enabled and disabled features for a selected model:

    .\test\list_features.ps1 -Model advanced_dropbox -ShowDisabled

Override a feature for the listing:

    .\test\list_features.ps1 -Model latest_dropbox -Overrides @{ WIFI = 0 }

Display command help:

    .\test\list_features.ps1 -Help

The script discovers models from DROPBOX_MODEL_* identifiers in
include/feature_macros.h and matching profile headers in models/.


Region,Size (KB),Size (MB)
Bootloader + Partition Table (0x0000–0x8FFF),36 KB,0.0352 MB
nvs (0x9000–0xDFFF),20 KB,0.0195 MB
otadata (0xE000–0xFFFF),8 KB,0.0078 MB
app0 + app1,"12,288 KB",12.0000 MB
littlefs,"3,904 KB",3.8125 MB
coredump,128 KB,0.1250 MB
Total,"16,384 KB",16.0000 MB



4 KB (0.0625 MB): Bootloader (32 KB) + Partition Table (4 KB) + nvs (20 KB) + otadata (8 KB) — everything before app0 at 0x10000.


128 KB (0.1250 MB): Your coredump partition at the very end
Rounding (0.0025 MB): littlefs is actually 3.8125 MB, not 3.81 MB

0.0625 +6 +6  3.8125 = 0.125 = 16.00MB
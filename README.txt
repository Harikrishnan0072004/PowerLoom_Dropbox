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
    contain board-specific GPIO assignments.

include/features/
    Public headers grouped by feature:
      connectivity/  BLE and Wi-Fi
      display/       LCD
      indicators/    LED and BCD display handling
      sensors/       Encoder, warp, and weft sensors
      storage/       EEPROM and USB mass storage

models/
    Product feature profiles. Each profile describes the feature macros
    enabled for a product, for example basic_dropbox.h.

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

WINDOWS
-------

Install CMake and a C/C++ toolchain such as Visual Studio Build Tools
(Desktop development with C++) or MSYS2/MinGW. Run the commands below from
PowerShell or a Visual Studio Developer PowerShell in the project root.

Configure and build the default basic_dropbox profile for RP2040:

    cmake -B build -DDROPBOX_ARCH="RP2040" -DDROPBOX_MODEL="basic_dropbox"
    cmake --build build --config Release

The default target builds the feature modules as a C static library named
dropbox_features. The default product is basic_dropbox and the default
architecture is RP2040.

Select another product model:

    cmake -B build -DDROPBOX_ARCH="RP2040" -DDROPBOX_MODEL="advanced_dropbox"
    cmake --build build-advanced --config Release

Select the ESP32 architecture:

    cmake -S . -B build-esp32 -G "Visual Studio 17 2022" `
      -DDROPBOX_ARCH=ESP32
    cmake --build build-esp32 --config Release

Select ESP32-S3:

    cmake -S . -B build-esp32s3 -G "Visual Studio 17 2022" `
      -DDROPBOX_ARCH=ESP32-S3
    cmake --build build-esp32s3 --config Release

For an installed Ninja and GCC/Clang toolchain, use:

    cmake -S . -B build-ninja -G Ninja
    cmake --build build-ninja

Supported model names are discovered from profiles in models/. Model
identifiers must also be defined in include/feature_macros.h.

LINUX
-----

Install CMake and a C/C++ compiler. For example, on Debian or Ubuntu:

    sudo apt update
    sudo apt install cmake build-essential

Configure and build the default model from the project root:

    cmake -S . -B build
    cmake --build build --parallel

Select another product or architecture with CMake cache options:

    cmake -S . -B build-advanced -DDROPBOX_MODEL=advanced_dropbox
    cmake --build build-advanced --parallel

    cmake -S . -B build-esp32 -DDROPBOX_ARCH=ESP32
    cmake --build build-esp32 --parallel

    cmake -S . -B build-esp32s3 -DDROPBOX_ARCH=ESP32-S3
    cmake --build build-esp32s3 --parallel

Advanced and latest profiles currently enable optional backends that report
compile-time errors until their platform implementations are provided. The
basic profile is the currently buildable model configuration.


FLASHING TO BOARDS
------------------

The project uses Arduino CLI for board compilation and upload. Install
Arduino CLI and run the commands from the project root. The default product
profile is basic_dropbox; advanced_dropbox and latest_dropbox currently enable
optional backends that are not implemented.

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

ESP32-S3-WROOM-1 uses the Espressif ESP32 Arduino core and the project reuses
the existing ESP32 GPIO assignments in include/board_esp32_wroom.h, as
verified for the target carrier board.

The default product profile has Wi-Fi, BLE, USB mass storage, warp sensing,
and weft sensing disabled. The advanced and latest profiles currently fail
compilation because their enabled optional backends have no implementation.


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

cmake_minimum_required(VERSION 3.20)

project(dropbox LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/firmware_version.h"
	DROPBOX_FIRMWARE_VERSION_DEFAULT
	REGEX "^#define DROPBOX_FIRMWARE_VERSION \"[0-9]+\\.[0-9]+\\.[0-9]+\"$")
if(NOT DROPBOX_FIRMWARE_VERSION_DEFAULT)
	message(FATAL_ERROR
		"include/firmware_version.h must define DROPBOX_FIRMWARE_VERSION "
		"as a major.minor.patch version.")
endif()
string(REGEX REPLACE
	"^#define DROPBOX_FIRMWARE_VERSION \"([^\"]+)\"$" "\\1"
	DROPBOX_FIRMWARE_VERSION_DEFAULT "${DROPBOX_FIRMWARE_VERSION_DEFAULT}")
set(DROPBOX_FIRMWARE_VERSION "${DROPBOX_FIRMWARE_VERSION_DEFAULT}" CACHE STRING
	"Semantic version to embed in this firmware release (major.minor.patch)")
if(NOT DROPBOX_FIRMWARE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
	message(FATAL_ERROR
		"DROPBOX_FIRMWARE_VERSION must use major.minor.patch format.")
endif()

set(DROPBOX_ARCH "RP2040" CACHE STRING
	"Target architecture (RP2040, ESP32, or ESP32-S3)")
set_property(CACHE DROPBOX_ARCH PROPERTY STRINGS RP2040 ESP32 ESP32-S3)
if(NOT DROPBOX_ARCH STREQUAL "RP2040"
	AND NOT DROPBOX_ARCH STREQUAL "ESP32"
	AND NOT DROPBOX_ARCH STREQUAL "ESP32-S3")
	message(FATAL_ERROR "DROPBOX_ARCH must be RP2040, ESP32, or ESP32-S3.")
endif()

if(DROPBOX_ARCH STREQUAL "RP2040")
	set(DROPBOX_ARDUINO_ARCH_MACRO ARDUINO_ARCH_RP2040)
	set(DROPBOX_BOARD_DEFINITION)
elseif(DROPBOX_ARCH STREQUAL "ESP32-S3")
	set(DROPBOX_ARDUINO_ARCH_MACRO ARDUINO_ARCH_ESP32)
	set(DROPBOX_BOARD_DEFINITION DROPBOX_BOARD_ESP32_S3)
else()
	set(DROPBOX_ARDUINO_ARCH_MACRO ARDUINO_ARCH_ESP32)
	set(DROPBOX_BOARD_DEFINITION)
endif()

file(GLOB DROPBOX_MODEL_PROFILES CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/models/*.h")
set(DROPBOX_MODEL_NAMES)
foreach(DROPBOX_MODEL_PROFILE IN LISTS DROPBOX_MODEL_PROFILES)
	get_filename_component(DROPBOX_MODEL_NAME
		"${DROPBOX_MODEL_PROFILE}" NAME_WE)
	list(APPEND DROPBOX_MODEL_NAMES "${DROPBOX_MODEL_NAME}")
endforeach()
if(NOT DROPBOX_MODEL_NAMES)
	message(FATAL_ERROR "No product profiles found under models/.")
endif()

set(DROPBOX_MODEL "basic_dropbox" CACHE STRING "Dropbox product model")
set_property(CACHE DROPBOX_MODEL PROPERTY STRINGS ${DROPBOX_MODEL_NAMES})

set(DROPBOX_MODEL_PROFILE
	"${CMAKE_CURRENT_SOURCE_DIR}/models/${DROPBOX_MODEL}.h")
if(NOT EXISTS "${DROPBOX_MODEL_PROFILE}")
	message(FATAL_ERROR
		"Unknown Dropbox model '${DROPBOX_MODEL}'. "
		"Available profiles: ${DROPBOX_MODEL_NAMES}")
endif()

string(TOUPPER "${DROPBOX_MODEL}" DROPBOX_MODEL_UPPER)
set(DROPBOX_MODEL_MACRO "DROPBOX_MODEL_${DROPBOX_MODEL_UPPER}")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/include/feature_macros.h"
	DROPBOX_FEATURE_MACROS)
string(REGEX MATCH
	"(^|\n)#define[ \t]+${DROPBOX_MODEL_MACRO}[ \t]+[0-9]+"
	DROPBOX_MODEL_DEFINITION
	"${DROPBOX_FEATURE_MACROS}")
if(NOT DROPBOX_MODEL_DEFINITION)
	message(FATAL_ERROR
		"Model '${DROPBOX_MODEL}' has a profile but no "
		"${DROPBOX_MODEL_MACRO} identifier in include/feature_macros.h.")
endif()

file(GLOB_RECURSE DROPBOX_FEATURE_SOURCES CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/src/features/*.c")
if(NOT DROPBOX_FEATURE_SOURCES)
	message(FATAL_ERROR "No feature source files found under src/features/.")
endif()

add_library(dropbox_features STATIC ${DROPBOX_FEATURE_SOURCES})
target_include_directories(dropbox_features
	PUBLIC
		"${CMAKE_CURRENT_SOURCE_DIR}/include"
		"${CMAKE_CURRENT_SOURCE_DIR}/models")
target_compile_definitions(dropbox_features
	PUBLIC
		"${DROPBOX_ARDUINO_ARCH_MACRO}"
		"${DROPBOX_BOARD_DEFINITION}"
		"DROPBOX_MODEL=${DROPBOX_MODEL_MACRO}")

option(DROPBOX_ENABLE_ARDUINO_CLI_TARGETS
	"Add Arduino CLI targets that build flashable images for supported boards"
	OFF)
option(DROPBOX_ENABLE_OTA
	"Enable signed HTTPS OTA builds for ESP32 boards" OFF)
if(DROPBOX_ENABLE_ARDUINO_CLI_TARGETS)
	if(NOT DROPBOX_ARDUINO_CLI)
		find_program(DROPBOX_ARDUINO_CLI
			NAMES arduino-cli
			DOC "Path to the Arduino CLI executable")
	elseif(NOT EXISTS "${DROPBOX_ARDUINO_CLI}")
		message(FATAL_ERROR
			"Arduino CLI executable not found: ${DROPBOX_ARDUINO_CLI}")
	endif()
	if(NOT DROPBOX_ARDUINO_CLI)
		message(FATAL_ERROR
			"Arduino CLI was not found. Install it or set "
			"DROPBOX_ARDUINO_CLI to its executable path.")
	endif()
	if(DROPBOX_ENABLE_OTA AND
	   NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/include/ota_config.h")
		message(FATAL_ERROR
			"OTA is enabled, but include/ota_config.h is missing. "
			"Copy include/ota_config.example.h and configure its values.")
	endif()

	set(DROPBOX_FLASH_OUTPUT_DIR "${CMAKE_BINARY_DIR}/flash")
	set(DROPBOX_ARDUINO_MODEL_FLAGS
		"-DDROPBOX_MODEL=${DROPBOX_MODEL_MACRO}")
	string(APPEND DROPBOX_ARDUINO_MODEL_FLAGS
		" -DDROPBOX_FIRMWARE_VERSION=\\\"${DROPBOX_FIRMWARE_VERSION}\\\"")

	function(dropbox_add_arduino_image target_name fqbn output_name)
		set(output_dir "${DROPBOX_FLASH_OUTPUT_DIR}/${output_name}")
		file(MAKE_DIRECTORY "${output_dir}")
		set(arduino_flags "${DROPBOX_ARDUINO_MODEL_FLAGS}")
		if(ARGC GREATER 3 AND ARGV3)
			string(APPEND arduino_flags " -D${ARGV3}")
		endif()
		if(DROPBOX_ENABLE_OTA AND NOT output_name STREQUAL "rp2040")
			string(APPEND arduino_flags
				" -DDROPBOX_FEATURE_OTA=1 -DDROPBOX_FEATURE_WIFI=1")
		endif()

		add_custom_target(${target_name}
			COMMAND "${DROPBOX_ARDUINO_CLI}" compile
				--fqbn "${fqbn}"
				--output-dir "${output_dir}"
				--build-property
				"compiler.c.extra_flags=${arduino_flags}"
				--build-property
				"compiler.cpp.extra_flags=${arduino_flags}"
				"${CMAKE_CURRENT_SOURCE_DIR}"
			WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
			COMMENT "Building ${output_name} firmware image"
			USES_TERMINAL
			VERBATIM)
	endfunction()

	dropbox_add_arduino_image(firmware_rp2040
		"rp2040:rp2040:rpipico" rp2040)
	dropbox_add_arduino_image(firmware_esp32_wroom
		"esp32:esp32:esp32" esp32-wroom)
	dropbox_add_arduino_image(firmware_esp32_s3
		"esp32:esp32:esp32s3" esp32-s3 DROPBOX_BOARD_ESP32_S3)
	add_custom_target(firmware_all)
	add_dependencies(firmware_all
		firmware_rp2040
		firmware_esp32_wroom
		firmware_esp32_s3)
endif()

option(DROPBOX_BUILD_ARDUINO_FIRMWARE
	"Build the Arduino sketch and platform adapter" OFF)
if(DROPBOX_BUILD_ARDUINO_FIRMWARE)
	set(DROPBOX_ARDUINO_INCLUDE_DIRS "" CACHE STRING
		"Semicolon-separated Arduino core and library include directories")
	set(DROPBOX_ARDUINO_LIBRARIES "" CACHE STRING
		"Semicolon-separated Arduino core and library targets/libraries")
	if(DROPBOX_ENABLE_OTA AND
	   NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/include/ota_config.h")
		message(FATAL_ERROR
			"OTA is enabled, but include/ota_config.h is missing. "
			"Copy include/ota_config.example.h and configure its values.")
	endif()

	if(NOT DROPBOX_ARDUINO_INCLUDE_DIRS)
		message(FATAL_ERROR
			"Set DROPBOX_ARDUINO_INCLUDE_DIRS to the Arduino core "
			"and required library include directories.")
	endif()

	set(DROPBOX_SKETCH_SOURCE
		"${CMAKE_CURRENT_BINARY_DIR}/dropbox_sketch.cpp")
	configure_file(dropbox.ino "${DROPBOX_SKETCH_SOURCE}" COPYONLY)

	add_library(dropbox_firmware STATIC
		"${DROPBOX_SKETCH_SOURCE}"
		src/platform/platform_arduino.cpp
		src/features/connectivity/ota_esp32.cpp)
	target_include_directories(dropbox_firmware
		PUBLIC
			"${CMAKE_CURRENT_SOURCE_DIR}"
			"${CMAKE_CURRENT_SOURCE_DIR}/include"
			"${CMAKE_CURRENT_SOURCE_DIR}/models"
			${DROPBOX_ARDUINO_INCLUDE_DIRS})
	target_compile_definitions(dropbox_firmware
		PUBLIC
			"${DROPBOX_ARDUINO_ARCH_MACRO}"
			"${DROPBOX_BOARD_DEFINITION}"
			"DROPBOX_MODEL=${DROPBOX_MODEL_MACRO}"
			"DROPBOX_FIRMWARE_VERSION=\"${DROPBOX_FIRMWARE_VERSION}\"")
	if(DROPBOX_ENABLE_OTA)
		if(DROPBOX_ARCH STREQUAL "RP2040")
			message(FATAL_ERROR "OTA is supported only on ESP32 targets.")
		endif()
		target_compile_definitions(dropbox_firmware PUBLIC
			DROPBOX_FEATURE_OTA=1
			DROPBOX_FEATURE_WIFI=1)
	endif()
	target_compile_features(dropbox_firmware PUBLIC cxx_std_11)
	target_link_libraries(dropbox_firmware
		PUBLIC dropbox_features ${DROPBOX_ARDUINO_LIBRARIES})
endif()

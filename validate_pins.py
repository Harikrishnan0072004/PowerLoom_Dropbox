import re
import sys
from pathlib import Path

def validate_pins():
    pins_h_path = Path("pins.h")
    if not pins_h_path.exists():
        print("[ERROR] pins.h not found!")
        sys.exit(1)

    content = pins_h_path.read_text(encoding="utf-8")
    
    # Extract all #define macros that map to pin numbers
    # e.g., #define COIL_CONTROL_SENSOR 18
    define_pattern = re.compile(r'#define\s+([A-Z0-9_]+)\s+([0-9]+)\b')
    matches = define_pattern.findall(content)

    pin_map = {}
    gpio_assignments = {}

    for name, val_str in matches:
        # Ignore things like baud rates, addresses, or counts if any slip in
        if any(kw in name for kw in ["ADDR", "HZ", "BYTES", "VERSION", "MAGIC", "ENABLED", "TIMEOUT", "DELAY", "RATE", "ROWS", "COLS", "BLANK"]):
            continue
        pin = int(val_str)
        pin_map[name] = pin
        if pin not in gpio_assignments:
            gpio_assignments[pin] = []
        gpio_assignments[pin].append(name)

    print(f"[INFO] Discovered {len(pin_map)} pin definitions in pins.h.")

    # Raspberry Pi Pico GPIO validation (GP0 to GP28 are general purpose GPIOs)
    invalid_pins = []
    for name, pin in pin_map.items():
        if pin < 0 or pin > 28:
            invalid_pins.append((name, pin))

    duplicates = {pin: names for pin, names in gpio_assignments.items() if len(names) > 1}

    has_errors = False

    if invalid_pins:
        has_errors = True
        print("[ERROR] Pins assigned outside valid Raspberry Pi Pico range (GP0 - GP28):")
        for name, pin in invalid_pins:
            print(f"  - {name} = {pin}")

    if duplicates:
        has_errors = True
        print("[ERROR] Duplicate GPIO pin assignments detected:")
        for pin, names in duplicates.items():
            print(f"  - GPIO {pin} is used by multiple macros: {', '.join(names)}")

    if has_errors:
        print("[VALIDATION FAILED] Pin mapping validation errors found.")
        sys.exit(1)
    else:
        print("[SUCCESS] All pin mappings are within valid Raspberry Pi Pico ranges and have no GPIO conflicts!")
        
        # Calculate and display unused pins (GP0 to GP28)
        used_pins = set(pin_map.values())
        all_pico_gpios = set(range(0, 29)) # GP0 through GP28
        unused_pins = sorted(list(all_pico_gpios - used_pins))
        
        print(f"\n[INFO] Unused Pico GPIO pins ({len(unused_pins)}/29):")
        unused_str = ", ".join([f"GP{p}" for p in unused_pins])
        print(f"  {unused_str}")
        sys.exit(0)

if __name__ == "__main__":
    validate_pins()

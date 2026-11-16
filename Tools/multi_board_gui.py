import os
import queue
import subprocess
import threading
import time
import tkinter as tk
from tkinter import filedialog, ttk
from tkinter.scrolledtext import ScrolledText

import serial
import serial.tools.list_ports

# ---------------------------------------------------------------- configs
BOARD_CONFIGS = {
    "esp32": {
        "ESP32-WROOM": {"fqbn": "esp32:esp32:esp32", "build_dir": "build_esp32", "log_name": "build_esp32.log"},
        "ESP32-WROVER": {"fqbn": "esp32:esp32:esp32", "build_dir": "build_esp32_wrover", "log_name": "build_esp32_wrover.log"},
        "ESP32-C3": {"fqbn": "esp32:esp32:esp32c3", "build_dir": "build_esp32c3", "log_name": "build_esp32c3.log"},
    },
    "esp32s3": {
        "ESP32-S3-WROOM-1": {
            "fqbn_base": "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB",
            "build_dir": "build", "log_name": "build.log"},
        "ESP32-S3-WROVER": {
            "fqbn_base": "esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB",
            "build_dir": "build_s3_wrover", "log_name": "build_s3_wrover.log"},
        "ESP32-S3-DevKitC": {
            "fqbn_base": "esp32:esp32:esp32s3:PSRAM=disabled,FlashSize=8M,PartitionScheme=app3M_fat3M_8MB",
            "build_dir": "build_s3_devkitc", "log_name": "build_s3_devkitc.log"},
    },
    "rp2040": {
        "Raspberry-Pi-Pico": {"fqbn": "rp2040:rp2040:rpipico", "build_dir": "build_rp2040", "log_name": "build_rp2040.log"},
        "Adafruit-Feather-RP2040": {"fqbn": "rp2040:rp2040:adafruit_feather", "build_dir": "build_rp2040_feather", "log_name": "build_rp2040_feather.log"},
        "Arduino-Nano-RP2040": {"fqbn": "rp2040:rp2040:nanorp2040connect", "build_dir": "build_rp2040_nano", "log_name": "build_rp2040_nano.log"},
    },
}

DROPBOX_FEATURES = [
    "DROPBOX_FEATURE_LCD", "DROPBOX_FEATURE_KEYPAD", "DROPBOX_FEATURE_KEYPAD_TTP229",
    "DROPBOX_FEATURE_HEARTBEAT",
    "DROPBOX_FEATURE_BCD_DISPLAY", "DROPBOX_FEATURE_ENCODER_SENSOR", "DROPBOX_FEATURE_SAFETY_SENSOR",
    "DROPBOX_FEATURE_COILS", "DROPBOX_FEATURE_DESIGN_STORAGE", "DROPBOX_FEATURE_RUNSTATE_EEPROM",
    "DROPBOX_FEATURE_RUNSTATE_RTC",
    "DROPBOX_FEATURE_AUTO_SIMULATION", "DROPBOX_FEATURE_USB_MASS_STORAGE", "DROPBOX_FEATURE_WIFI",
    "DROPBOX_FEATURE_BLE", "DROPBOX_FEATURE_WARP_SENSE", "DROPBOX_FEATURE_WEFT_SENSE",
    "DROPBOX_FEATURE_OTA", "DROPBOX_FEATURE_FIRMWARE_VERSION", "DROPBOX_FEATURE_LCD_VERBOSE_LOG",
]

_BASIC_ON = {"LCD", "KEYPAD", "HEARTBEAT", "BCD_DISPLAY", "ENCODER_SENSOR", "COILS",
             "DESIGN_STORAGE", "RUNSTATE_EEPROM", "FIRMWARE_VERSION"}
# Warp/weft sense share the S3 I2C pins, so they stay opt-in: the presets
# leave them off and the checkbox turns them on for a test build.
# RUNSTATE_RTC is a per-board build choice too, so no preset enables it.
_OFF_BY_DEFAULT = {"DROPBOX_FEATURE_LCD_VERBOSE_LOG", "DROPBOX_FEATURE_WARP_SENSE",
                   "DROPBOX_FEATURE_WEFT_SENSE", "DROPBOX_FEATURE_RUNSTATE_RTC",
                   "DROPBOX_FEATURE_KEYPAD_TTP229"}
MODEL_PRESETS = {
    "basic": {f: int(f.replace("DROPBOX_FEATURE_", "") in _BASIC_ON) for f in DROPBOX_FEATURES},
    "advanced": {f: int(f not in _OFF_BY_DEFAULT) for f in DROPBOX_FEATURES},
    "latest": {f: int(f not in _OFF_BY_DEFAULT) for f in DROPBOX_FEATURES},
}

BOARDS = ["esp32", "esp32s3", "rp2040"]
STATUS_COLORS = {"Idle": "#777777", "Compiling...": "#d98200", "OK": "#1b8a2f",
                 "FAILED": "#c62828", "Flashing...": "#d98200", "Flashed": "#1b8a2f"}


class App:
    def __init__(self, root):
        self.root = root
        root.title("Multi-Board Builder")
        root.geometry("900x780")

        self.log_queue = queue.Queue()
        self.procs = {}                # board -> running Popen
        self.serial_port = None
        self.monitor_port = None
        self.monitor_id = None
        self.is_monitoring = False
        self.pending = 0

        self.sketch_var = tk.StringVar(value=os.getcwd())
        self.preset_var = tk.StringVar(value="basic")
        self.baud_var = tk.StringVar(value="230400")
        self.host_mode_var = tk.BooleanVar(value=True)
        self.lcd16x2_var = tk.BooleanVar(value=False)

        self.enabled = {b: tk.BooleanVar(value=True) for b in BOARDS}
        self.model = {b: tk.StringVar(value=list(BOARD_CONFIGS[b])[0]) for b in BOARDS}
        self.status = {b: tk.StringVar(value="Idle") for b in BOARDS}
        self.status_lbl = {}
        self.feature_vars = {}

        self.build_ui()
        self.apply_preset()
        self.poll_log_queue()

    # ---------------------------------------------------------------- UI
    def build_ui(self):
        pad = {"padx": 10, "pady": 4}
        main = ttk.Frame(self.root)
        main.pack(fill="both", expand=True)

        # --- project + port
        top = ttk.LabelFrame(main, text="Project")
        top.pack(fill="x", **pad)
        top.columnconfigure(1, weight=1)

        ttk.Label(top, text="Sketch").grid(row=0, column=0, padx=6, pady=4, sticky="w")
        ttk.Entry(top, textvariable=self.sketch_var).grid(row=0, column=1, padx=6, sticky="ew")
        ttk.Button(top, text="Browse", command=self.browse_sketch).grid(row=0, column=2, padx=6)

        ttk.Label(top, text="Port").grid(row=1, column=0, padx=6, pady=4, sticky="w")
        pf = ttk.Frame(top)
        pf.grid(row=1, column=1, columnspan=2, sticky="w", padx=6)
        self.port_combo = ttk.Combobox(pf, width=14, state="readonly")
        self.port_combo.pack(side="left")
        ttk.Button(pf, text="Refresh", command=self.refresh_ports).pack(side="left", padx=6)
        ttk.Label(pf, text="Baud").pack(side="left", padx=(16, 4))
        ttk.Combobox(pf, textvariable=self.baud_var, width=8, state="readonly",
                     values=["9600", "115200", "230400", "460800", "921600"]).pack(side="left")
        self.monitor_btn = ttk.Button(pf, text="Serial Monitor", command=self.toggle_serial_monitor)
        self.monitor_btn.pack(side="left", padx=(16, 0))
        self.refresh_ports()

        # --- boards
        bf = ttk.LabelFrame(main, text="Boards")
        bf.pack(fill="x", **pad)
        for r, b in enumerate(BOARDS):
            ttk.Checkbutton(bf, text=b, variable=self.enabled[b], width=10).grid(row=r, column=0, padx=6, pady=3, sticky="w")
            cb = ttk.Combobox(bf, textvariable=self.model[b], values=list(BOARD_CONFIGS[b]),
                              state="readonly", width=26)
            cb.grid(row=r, column=1, padx=6)
            lbl = tk.Label(bf, textvariable=self.status[b], width=12, anchor="w", fg=STATUS_COLORS["Idle"])
            lbl.grid(row=r, column=2, padx=6)
            self.status_lbl[b] = lbl
            ttk.Button(bf, text="Compile", width=8,
                       command=lambda x=b: self.compile_all([x])).grid(row=r, column=3, padx=6)
            ttk.Button(bf, text="Flash", width=8,
                       command=lambda x=b: self.start_flash(x)).grid(row=r, column=4, padx=6)
            if b == "esp32s3":
                ttk.Checkbutton(bf, text="USB host mode", variable=self.host_mode_var).grid(row=r, column=5, padx=6)

        # --- features
        ff = ttk.LabelFrame(main, text="Features")
        ff.pack(fill="x", **pad)
        top_row = ttk.Frame(ff)
        top_row.pack(fill="x", padx=6, pady=2)
        ttk.Label(top_row, text="Preset").pack(side="left")
        pc = ttk.Combobox(top_row, textvariable=self.preset_var, values=list(MODEL_PRESETS),
                          state="readonly", width=10)
        pc.pack(side="left", padx=6)
        pc.bind("<<ComboboxSelected>>", lambda e: self.apply_preset())
        ttk.Checkbutton(top_row, text="16x2 LCD (parallel)",
                        variable=self.lcd16x2_var).pack(side="left", padx=(20, 0))

        grid = ttk.Frame(ff)
        grid.pack(fill="x", padx=6, pady=4)
        for i, f in enumerate(DROPBOX_FEATURES):
            v = tk.BooleanVar()
            self.feature_vars[f] = v
            ttk.Checkbutton(grid, text=f.replace("DROPBOX_FEATURE_", ""), variable=v).grid(
                row=i // 4, column=i % 4, sticky="w", padx=6, pady=1)

        # Run-state storage is the external EEPROM or the RTC SRAM, never both;
        # the firmware rejects the pair at compile time, so ticking one clears
        # the other instead of letting a build fail.
        eeprom_v = self.feature_vars["DROPBOX_FEATURE_RUNSTATE_EEPROM"]
        rtc_v = self.feature_vars["DROPBOX_FEATURE_RUNSTATE_RTC"]
        eeprom_v.trace_add("write", lambda *_: rtc_v.set(False) if eeprom_v.get() else None)
        rtc_v.trace_add("write", lambda *_: eeprom_v.set(False) if rtc_v.get() else None)

        # --- actions
        act = ttk.Frame(main)
        act.pack(fill="x", **pad)
        self.compile_btn = ttk.Button(act, text="Compile All Selected", command=self.compile_all)
        self.compile_btn.pack(side="left")
        ttk.Button(act, text="Stop All", command=self.stop_all).pack(side="left", padx=6)
        ttk.Button(act, text="Clear Tab", command=self.clear_tab).pack(side="right")

        # --- console tabs (one per board + serial)
        self.nb = ttk.Notebook(main)
        self.nb.pack(fill="both", expand=True, **pad)
        self.consoles = {}
        for name in BOARDS + ["serial"]:
            t = ScrolledText(self.nb, wrap="word", font=("Consolas", 9), bg="#1e1e1e", fg="#d4d4d4",
                             insertbackground="white")
            self.nb.add(t, text=name)
            self.consoles[name] = t

    # ---------------------------------------------------------------- helpers
    def apply_preset(self):
        vals = MODEL_PRESETS[self.preset_var.get()]
        for f, v in self.feature_vars.items():
            v.set(bool(vals.get(f, 0)))

    def browse_sketch(self):
        d = filedialog.askdirectory()
        if d:
            self.sketch_var.set(d)

    def refresh_ports(self):
        ports = [p.device for p in serial.tools.list_ports.comports()]
        self.port_combo["values"] = ports
        if ports:
            self.port_combo.current(0)
        else:
            self.port_combo.set("")

    def get_fqbn(self, board):
        cfg = BOARD_CONFIGS[board][self.model[board].get()]
        if board == "esp32s3":
            usb = "USBMode=default,CDCOnBoot=default" if self.host_mode_var.get() \
                else "USBMode=hwcdc,CDCOnBoot=cdc"
            return f"{cfg['fqbn_base']},{usb}"
        return cfg["fqbn"]

    def macro_str(self):
        flags = ["-DLV_CONF_INCLUDE_SIMPLE"]
        # Ticking "16x2 LCD (parallel)" selects the JHD 16x2A build; its pins
        # share BCD/heartbeat and the I2C run-state storage (EEPROM or RTC),
        # so untick those. DESIGN_STORAGE stays usable (designs live in flash).
        if self.lcd16x2_var.get():
            flags.append("-DDROPBOX_LCD_16X2=1")
        for f, v in self.feature_vars.items():
            flags.append(f"-D{f}={1 if v.get() else 0}")
        return " ".join(flags)

    def set_status(self, board, text):
        def _do():
            self.status[board].set(text)
            self.status_lbl[board].config(fg=STATUS_COLORS.get(text, "#777777"))
        self.root.after(0, _do)

    # ---------------------------------------------------------------- logging
    def log(self, tab, msg):
        self.log_queue.put((tab, msg))

    def poll_log_queue(self):
        batches = {}
        while True:
            try:
                tab, msg = self.log_queue.get_nowait()
            except queue.Empty:
                break
            batches.setdefault(tab, []).append(msg)
        for tab, lines in batches.items():
            w = self.consoles[tab]
            at_bottom = w.yview()[1] >= 0.999      # only follow output if user is at the bottom
            w.insert(tk.END, "\n".join(lines) + "\n")
            if at_bottom:
                w.see(tk.END)
        self.root.after(100, self.poll_log_queue)

    def clear_tab(self):
        name = self.nb.tab(self.nb.select(), "text")
        self.consoles[name].delete("1.0", tk.END)

    # ---------------------------------------------------------------- process
    def run_command(self, board, cmd, sketch_dir, log_name):
        with open(os.path.join(sketch_dir, log_name), "w", encoding="utf-8") as lf:
            p = subprocess.Popen(cmd, shell=True, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, text=True)
            self.procs[board] = p
            for line in p.stdout:
                s = line.rstrip()
                self.log(board, s)
                lf.write(s + "\n")
                lf.flush()
            p.wait()
            self.procs.pop(board, None)
            return p.returncode

    def stop_all(self):
        for b, p in list(self.procs.items()):
            subprocess.run(f"taskkill /F /T /PID {p.pid}", shell=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.log(b, "[INFO] Stopped by user")
            self.set_status(b, "Idle")

    def to_wsl_path(self, sketch):
        try:
            r = subprocess.run(["wsl.exe", "wslpath", "-u", sketch], capture_output=True, text=True)
            p = r.stdout.strip()
            if p:
                return p
        except Exception:
            pass
        return sketch.replace("\\", "/")

    # ---------------------------------------------------------------- compile
    def compile_all(self, only=None):
        boards = only if only else BOARDS
        selected = [b for b in boards if (only or self.enabled[b].get()) and b not in self.procs]
        if not selected:
            return
        if only:
            self.nb.select(self.consoles[only[0]])   # jump to that board's tab

        sketch = self.sketch_var.get()
        wsl_path = self.to_wsl_path(sketch)
        macros = self.macro_str()
        self.compile_btn.config(state="disabled")
        self.pending += len(selected)
        for b in selected:
            threading.Thread(target=self._compile, args=(b, sketch, wsl_path, macros),
                             daemon=True).start()

    def _compile(self, board, sketch, wsl_path, macros):
        try:
            name = os.path.basename(sketch)
            model = self.model[board].get()
            cfg = BOARD_CONFIGS[board][model]
            fqbn = self.get_fqbn(board)
            cache = f"{name}_{board}_{model}"

            self.set_status(board, "Compiling...")
            self.log(board, f"[INFO] Compiling {model}\n[INFO] FQBN: {fqbn}\n[INFO] Macros: {macros}")

            cmd = (
                f'wsl.exe bash -c "export PATH=\\$PATH:\\$HOME/bin:\\$HOME/.local/bin:/usr/local/bin; '
                f'cd \\"{wsl_path}\\" && '
                f'mkdir -p ~/.cache/arduino-build/{cache} && '
                f'arduino-cli compile --build-property \\"compiler.cpp.extra_flags={macros}\\" '
                f'--build-property \\"compiler.c.extra_flags={macros}\\" '
                f'-v --jobs 0 --warnings none '
                f'--build-path ~/.cache/arduino-build/{cache} '
                f'--output-dir ./{cfg["build_dir"]} --fqbn \\"{fqbn}\\" ."'
            )
            code = self.run_command(board, cmd, sketch, cfg["log_name"])
            if code == 0:
                self.log(board, f"[SUCCESS] {model} compiled -> {cfg['build_dir']}")
                self.set_status(board, "OK")
            else:
                self.log(board, f"[ERROR] {model} compile failed")
                self.set_status(board, "FAILED")
        finally:
            self.root.after(0, self._compile_done)

    def _compile_done(self):
        self.pending -= 1
        if self.pending <= 0:
            self.pending = 0
            self.compile_btn.config(state="normal")

    # ---------------------------------------------------------------- flash
    def start_flash(self, board):
        if board in self.procs:
            return
        self.nb.select(self.consoles[board])
        threading.Thread(target=self._flash, args=(board,), daemon=True).start()

    def _flash(self, board):
        sketch = self.sketch_var.get()
        name = os.path.basename(sketch)
        model = self.model[board].get()
        cfg = BOARD_CONFIGS[board][model]
        build_dir = cfg["build_dir"]
        port = self.port_combo.get()
        baud = self.baud_var.get()
        fqbn = self.get_fqbn(board)

        if not port:
            self.log(board, "[ERROR] Select a COM port first")
            return
        merged = os.path.join(sketch, build_dir, f"{name}.ino.merged.bin")
        if board == "esp32" and not os.path.exists(merged):
            self.log(board, f"[ERROR] {merged} not found. Compile first.")
            return

        if self.is_monitoring:
            self.root.after(0, self.toggle_serial_monitor)

        self.set_status(board, "Flashing...")
        self.log(board, f"[INFO] Flashing {model} on {port}")

        if board == "esp32":
            cmd = f'python -m esptool --chip esp32 --port {port} --baud {baud} write-flash 0x0 "{merged}"'
        else:
            cmd = (f'arduino-cli upload -p "{port}" --fqbn "{fqbn}" '
                   f'--input-dir "{os.path.join(sketch, build_dir)}" "{sketch}"')

        code = self.run_command(board, cmd, sketch, cfg["log_name"].replace(".log", "_flash.log"))
        if code == 0:
            self.log(board, "[SUCCESS] Flashed")
            self.set_status(board, "Flashed")
        else:
            self.log(board, "[ERROR] Flash failed")
            self.set_status(board, "FAILED")

    # ---------------------------------------------------------------- serial
    def _remember_port_identity(self, port):
        self.monitor_port = port
        self.monitor_id = None
        for p in serial.tools.list_ports.comports():
            if p.device == port:
                if p.vid is not None:
                    self.monitor_id = (p.vid, p.pid, p.serial_number)
                break

    def _resolve_port(self):
        ports = list(serial.tools.list_ports.comports())
        if self.monitor_port in [p.device for p in ports]:
            return self.monitor_port
        if self.monitor_id:
            vid, pid, serial_number = self.monitor_id
            matches = [p.device for p in ports
                       if p.vid == vid and p.pid == pid
                       and (not serial_number or p.serial_number == serial_number)]
            if len(matches) == 1:
                return matches[0]
        return None

    def toggle_serial_monitor(self):
        if not self.is_monitoring:
            port = self.port_combo.get()
            if not port:
                self.log("serial", "[ERROR] Select a COM port first")
                return
            try:
                self.serial_port = serial.Serial(port, int(self.baud_var.get()), timeout=1)
            except Exception as e:
                self.log("serial", f"[ERROR] Cannot open {port}: {e}")
                return
            self._remember_port_identity(port)
            self.is_monitoring = True
            self.monitor_btn.config(text="Stop Monitor")
            self.nb.select(self.consoles["serial"])
            self.log("serial", f"[INFO] Monitor started on {port}")
            threading.Thread(target=self.read_serial_loop, daemon=True).start()
        else:
            self.is_monitoring = False
            try:
                if self.serial_port and self.serial_port.is_open:
                    self.serial_port.close()
            except Exception:
                pass
            self.serial_port = None
            self.monitor_btn.config(text="Serial Monitor")
            self.log("serial", "[INFO] Monitor stopped")

    def read_serial_loop(self):
        baud = int(self.baud_var.get())
        lost = False
        seen = None            # (port, monotonic time it first appeared)
        pending_since = None   # monotonic time the current auto-reconnect handle was opened
        silent_opens = 0
        proof_timeout = 10.0
        settle_time = 1.0
        max_silent_opens = 3

        while self.is_monitoring:
            if self.serial_port is None:
                pending_since = None
                port = self._resolve_port()
                now = time.monotonic()
                if port is None:
                    seen = None
                    if not lost:
                        self.log("serial", f"[WARN] {self.monitor_port} lost (board reset?) - waiting for it to come back")
                        lost = True
                    time.sleep(0.5)
                    continue
                if seen is None or seen[0] != port:
                    seen = (port, now)
                    time.sleep(0.5)
                    continue
                if now - seen[1] < settle_time:
                    # The S3 USB CDC re-enumerates after an OTA reset. Opening
                    # inside that window can yield a handle that never delivers
                    # data, so let enumeration settle first.
                    time.sleep(0.5)
                    continue
                try:
                    self.serial_port = serial.Serial(port, baud, timeout=1)
                except Exception:
                    if not lost:
                        self.log("serial", f"[WARN] {self.monitor_port} lost (board reset?) - waiting for it to come back")
                        lost = True
                    time.sleep(0.5)
                    continue
                self.monitor_port = port
                pending_since = time.monotonic()
                lost = False
                self.log("serial", f"[INFO] reconnected on {port}")
                continue
            try:
                line = self.serial_port.readline()
            except Exception:
                try:
                    self.serial_port.close()
                except Exception:
                    pass
                self.serial_port = None
                seen = None
                continue
            if line:
                silent_opens = 0
                pending_since = None
                s = line.decode("utf-8", errors="ignore").strip()
                if s:
                    self.log("serial", s)
            elif pending_since is not None and \
                    time.monotonic() - pending_since >= proof_timeout:
                # A fresh handle that stays silent is usually a dead handle, not
                # a quiet board: the board always prints its boot banner. Only
                # reopen a bounded number of times so a genuinely idle board is
                # not reset repeatedly by the port-open DTR toggle.
                pending_since = None
                if silent_opens >= max_silent_opens:
                    self.log("serial", f"[WARN] {self.monitor_port} connected but silent - keeping port open")
                    continue
                silent_opens += 1
                try:
                    self.serial_port.close()
                except Exception:
                    pass
                self.serial_port = None
                seen = None
                self.log("serial", f"[WARN] {self.monitor_port} connected but silent - reopening ({silent_opens}/{max_silent_opens})")


if __name__ == "__main__":
    root = tk.Tk()
    App(root)
    root.mainloop()
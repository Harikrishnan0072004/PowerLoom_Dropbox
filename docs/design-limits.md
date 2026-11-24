# Design limits, RAM budget and partition table

Limits and storage numbers: 2026-11-15 code, after the move to 500 blocks and
the compact NVS design record. RAM maps: 2026-11-06 links, which still used
999 blocks (`build/dropbox.ino.map` S3 16:40, `build_esp32/dropbox.ino.map`
16:29, `build_rp2040/dropbox.ino.map` 16:28); section 4 adjusts them by hand.

## 1. Operator-facing limits

All set in `include/feature_macros.h:136-159`.

| Limit | S3 / RP2040 | Classic ESP32 |
|---|---:|---:|
| `MAX_PICKS_PER_BLOCK` | 9,999 | 9,999 |
| `MAX_PICKS_TOTAL` | 9,999 | 6,000 |
| `MAX_BLOCKS` | 500 | 500 |
| `DESIGN_STORAGE_VERSION` | 4 | 4 |

- `MAX_PICKS_PER_BLOCK` is also capped by the 4-digit keypad/web entry field
  (`char field[4]`), so 9,999 is the real maximum everywhere.
- 16x2 display: the widest entry line is `"S500 BOX1[9999]"` (15 of 16 columns)
  and the widest design-page line is `"S500 BOX1 X 9999"` (exactly 16).
  `MAX_BLOCKS` could still be 999 on the display alone; the 500 cap is a
  storage decision (section 3).
- 20x4 display has 20 columns, so it is not a constraint.
- `DESIGN_STORAGE_VERSION` 4 only applies to the fixed record kept on boards
  without NVS (RP2040). ESP32 targets store the compact `design_record.h`
  format, which carries its own version field. The NVS codec reads and writes
  fixed-size v8 records only; v5/v6/v7 blobs are not migrated and must be
  erased or replaced with fresh NVS before using saved designs.

## 2. What one pick and one block cost in RAM

`PatternBlock` is `uint8_t box` + `uint16_t picks`, padded to 4 bytes. It
remains the interchange type for portal and EEPROM operations. The active
design, pending design, editor backup and loop copy use `PackedBlock`, the
2-byte bitfield shared with the v8 storage format (`box - 1`: 2 bits;
`picks - 1`: 14 bits).

The runtime keeps one box byte per pick. Set position and block length are
derived from the block-start table instead of stored per pick.

| Array | Type | Bytes/pick |
|---|---|---:|
| `shuttle_pattern[MAX_PICKS_TOTAL]` | uint8 | 1 |

Per block, 8 static bytes: four arrays of `PackedBlock[MAX_BLOCKS]`

| Array | Where |
|---|---|
| `design_spec` | `dropbox.ino` |
| `previous_spec` | static in `program_design()` |
| `designPendingBlocks` | `dropbox.ino` |
| `blocks` | static in `design_service_pending()` |

`shuttle_block_start[MAX_BLOCKS + 1]` stores cumulative block boundaries as
`uint16_t` values (1,002 B at 500 blocks). `design_pick_info()` uses binary
search on these boundaries to derive a pick's box, position, and block length.

Storage formats:

- Fixed v8 (`include/features/storage/design_record.h`, ESP32 NVS):
  `[name 16][version 7 bits + count 9 bits][reserved 2]`
  `[box - 1: 2 bits, picks - 1: 14 bits] x 500 [reserved 2][crc16 2]` =
  **1,024 bytes** per record, regardless of block count or name length.
  Short names and unused block slots are zero-filled. The reader accepts v8
  only; v5/v6/v7 records are rejected, not migrated.
- Fixed record (`DesignStorage`, RP2040 only): magic 4 + version 2 + count 2 +
  4N + checksum 4 = **4N + 12 bytes**. At N = 500 that is **2,012 B**; the
  12-byte `ServiceSettings` record sits directly after it.

Totals at 500 blocks:

| Item | S3 (9,999 picks) | Classic (6,000 picks) | RP2040 (9,999 picks) |
|---|---:|---:|---:|
| `shuttle_pattern` (+1 pad) | 10,000 | 6,000 | 10,000 |
| 4 block arrays x 500 x 2 | 4,000 | 4,000 | 4,000 |
| block-start table | 1,002 | 1,002 | 1,002 |
| design record buffers | 2,048 (NVS: loop + portal) | 2,048 (NVS: loop + portal) | 2,012 (EEPROM) |
| `spec_count` | 4 | 4 | 4 |
| **Design + pattern data** | **17,054** | **13,054** | **17,018** |

The design record is a shared static buffer, not a stack local
(`src/features/storage/design_store.c`, `eeprom_storage.c`). On the NVS boards
there are two: `loop_buf` for save/load on the machine loop and `portal_buf`
for the web handlers, so the two tasks do not overwrite each other's record.
Each is 1,024 B. Packed NVS unpacking decodes blocks directly from `loop_buf`,
so it no longer allocates a 1,024-byte temporary record on the caller's stack.
Packing still uses a 1,024-byte temporary record while saving. RP2040 keeps its
separate fixed EEPROM record. A 2 KB record does not fit on the RP2040's 2 KB
main stack.

## 3. Storage media

| Board | Backing store | Capacity used |
|---|---|---|
| ESP32 / S3 | one NVS blob per design, namespace `dbx`, keys `d0`..`d15` | 1,024 B per design, fixed, in the 20 KB partition |
| ESP32 / S3 | Arduino `EEPROM` emulation over NVS (settings only) | 12 B |
| RP2040 | `EEPROM` emulation, one flash sector | 2,024 of 4,096 B (2,072 B spare) |

- NVS keeps blobs in 32-byte entries inside 4 KB pages; a single blob chunk
  holds at most about 1,984 B of payload, which is roughly 65 entries. The
  fixed 1,024 B v8 record stays in one chunk. The packed count field can encode
  at most 511 blocks; the product limit remains 500.
- `DESIGN_STORE_SLOTS` is 16. Slot 0 (`d0`) is the design the editor saves and
  the machine boots with; slots 1..15 (`d1`..`d15`) are named designs created
  from the web. The design source byte doubles as the slot id:
  `DESIGN_SOURCE_USER` 0 -> slot 0, `DESIGN_SOURCE_FACTORY` 1 -> the built-in
  pattern, `DESIGN_SOURCE_SLOT_FIRST` 2..`DESIGN_SOURCE_MAX` 16 -> slots
  1..15. Switching designs only writes that one settings byte, so the record
  is never copied. Every v8 blob uses 33 NVS entries including its index; the
  20 KB partition has 514 entries beyond the firmware's compaction reserve,
  shared with Wi-Fi credentials, settings and other NVS data. Thus, 16 design
  records need 528 entries and cannot fit after the reserve.
- Saves are guarded by free space, not by the slot count:
  `design_store_save()` reads `nvs_get_stats()` and refuses when
  `available_entries` (not `free_entries`, which also counts reserved entries)
  is below the record's `1 + ceil(len / 32)` entries plus one page
  (`DESIGN_STORE_RESERVE_ENTRIES` = 126). The page of slack is what lets NVS
  copy live records out before erasing a page; without it a save can fail with
  space still shown as free. A refusal logs
  `[DESIGN] NVS full: need N design, F free` and leaves the stored design
  intact; the running design stays in RAM.
- The web Firmware page shows the same numbers as `NVS store x / y KB`
  (`/info` fields `nvsUsed`, `nvsTotal`, in 32-byte entry bytes).
- The web Designs page uses five routes: `GET /designs` (list plus
  `next_slot`, and `available`/`reserve` entries so the page can show the space
  a save may really use), `POST /designs/add` (copy the running design into the
  lowest free slot), `POST /designs/rename`, `POST /designs/delete` (refused
  while that slot is the running source) and `GET /designs/download?slot=N`
  (`text/csv`, `box,picks` lines). "Use this design" posts to
  `/design/source`, which queues the switch for the machine loop exactly like
  the Stored/Factory toggle; the web never writes the design arrays.
- RP2040 hard ceiling for the fixed record: 4N + 12 (design) + 12 (settings)
  <= 4,096, so **1,018 blocks**; the 500 cap is the binding limit.
  `EEPROM.begin()` clamps requests above 4,096 and rounds up to the sector
  size.
- `board_storage_init()` is called with `service_settings_addr() +
  service_settings_bytes`, so on ESP32 the EEPROM image is the 12-byte settings
  record only (design storage moved to NVS).

## 4. Measured static RAM

These historical maps are from the build after the 500-block v7 change and the
Designs page (S3 WROOM-1, PSRAM, GUI default macro set), not the v8 format:
sketch 353,790 B (11% of 3,145,728) and globals 86,136 B (26% of
the 327,680 B DRAM window), against 98,063 B (`.data` 14,871 + `.bss` 83,192)
before, so the static footprint fell by about 11.6 KB. The region breakdown
below is still the 999-block one. The v8 fixed record adds 6 bytes to the two
static NVS buffers and uses a 1,024-byte temporary record on the calling task's
stack, so these static totals do not include v8.

### ESP32-S3 (16 MB, PSRAM build, 999-block build)

| Region | Bytes | Share of window |
|---|---:|---:|
| `dram0_0_seg` window | 341,760 | 100% |
| `.dram0.dummy` (IRAM code in shared SRAM) | 53,760 | 15.7% |
| `.dram0.data` | 14,871 | 4.4% |
| `.dram0.bss` | 83,192 | 24.3% |
| Free heap at link time | 189,936 | 55.6% |

`.bss` detail: pattern arrays 49,996, block arrays 15,984, `design_record`
4,008, `spec_count` 4, other firmware statics 13,200.

Runtime heap consumers: loop task stack 8,192, portal task stack 32,768
(`WP_TASK_STACK`), EEPROM settings image 12, WiFi/lwIP/HTTP roughly 40-50 KB
when active -> about 105-115 KB headroom worst case. NVS allocates the design
blob (1,024 B) from the heap during a save/load and frees it again. The 2 MB
flash-log ring lives in the 8 MB PSRAM, not here.

### Classic ESP32 (4 MB, 500-block build)

| Region | Bytes |
|---|---:|
| Static data (`.data` 16,988 + `.bss` 46,736) | 63,724 |
| Free heap at link time | 60,856 |

This 61 KB link-time heap is why classic stops at 6,000 picks / 500 blocks;
9,999 picks alone would add 19,995 B. The move from the 2,012 B EEPROM record
to the NVS blob returns about 0.5 KB.

### RP2040 (999-block build)

| Region | Bytes |
|---|---:|
| Static data (`.data` + `.bss`) | 79,520 |
| Heap (`__bss_end__` 0x200136A0 to stack bottom 0x20041800) | 188,768 |
| Core-0 stack | 2,048 |

Fresh RP2040 link at 500 blocks: static data 67,596 B (was 79,520 with 999
blocks; sketch 98,052 B).

## 5. The partition table

Root `partitions.csv` is a **16 MB** layout:

| Name | Type | Offset | Size |
|---|---|---|---|
| nvs | data/nvs | 0x9000 | 20 KB |
| otadata | data/ota | 0xE000 | 8 KB |
| app0 | app/ota_0 | 0x10000 | 6 MB |
| app1 | app/ota_1 | 0x610000 | 6 MB |
| littlefs | data/littlefs | 0xC10000 | ~3.9 MB |
| coredump | data/coredump | 0xFE0000 | 128 KB |

Important: with ESP32 core 3.3.12 on this machine, a `partitions.csv` in the
sketch folder is copied into the build **unconditionally** and overrides the
FQBN's `PartitionScheme`:

- `~/.arduino15/packages/esp32/hardware/esp32/3.3.12/platform.txt:121` and
  `:125` (prebuild hook 3) copy `<sketch>/partitions.csv` over the scheme file.
- `platform.txt:169` generates `dropbox.ino.partitions.bin` from that copy.

Confirmed in both GUI build-cache folders and both IDE folders: the copied file
is the 16 MB table, and the generated `partitions.bin` decodes to
`nvs / otadata / app0 / app1 / littlefs / coredump`.

Consequences:

- **S3 16 MB**: table matches the chip, OTA needs this dual-slot layout -> OK.
- **Classic ESP32 built at 4 MB** (GUI default, `--flash-size 4MB`): app0 at
  0x10000 still boots because the app is ~330 KB, and NVS at 0x9000 works, so
  design storage is safe. But app1 (0x610000), littlefs (0xC10000) and coredump
  (0xFE0000) are beyond the 4 MB chip: OTA, LittleFS-backed features
  (USB mass storage, web assets) and core dumps cannot work there.
- **RP2040**: no partition table concept; unaffected.
- `README.txt:242` and `docs/cmake-build.md:169` still describe an older 4 MB
  table (two 1.625 MB slots, 512 KB LittleFS). Those lines are stale.
- The GUI itself never passes `PartitionScheme=custom`
  (`Tools/multi_board_gui.py:16-34`); the sketch file wins anyway.

Open decision: keep the 16 MB dual-OTA table S3-only, or restore a 4 MB table
for the classic board.

## 6. On-device checks still pending

- S3 first boot after the design-store change (expect built-in design, PIN
  1234, source Stored), then save a design and reboot to confirm the NVS blob
  round-trips.
- S3 "Picks woven" row on the web Current design page.
- S3 `NVS store x / y KB` row on the Firmware page, and that a design save is
  refused with `[DESIGN] NVS full` once the page of slack is reached.
- Source switch from the web (queued, no restart) while the loom is idle, and
  the 409 when it is still moving.
- Designs page: list loads, "Add running design" lands in the lowest free slot,
  Use switches (queued) and the ACTIVE tag follows, Rename survives a reboot,
  Download returns `box,picks` CSV, Delete is refused for the running design.
- A named design selected from the web is still the boot source after a reboot
  (settings `source` 2..16 must survive `service_settings_load()`).
- RP2040 design save/load with the 500-block fixed record.
- 16x2 entry and design pages at S500 / 9,999.
- Classic boot with the current partition table, if OTA/LittleFS are ever
  enabled there.

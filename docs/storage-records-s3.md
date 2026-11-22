# ESP32-S3 Storage Records — Bit & Byte Layouts

Covers the three persistent records used on the ESP32-S3 build:

1. RTC run-state — DS1307 SRAM (`src/features/storage/rtc_runstate.c`)
2. EEPROM run-state — 24C32 at 0x50 (`src/features/storage/eeprom_storage.c`)
3. Design storage — NVS blobs `d0..d15` (`src/features/storage/design_record.c`)

Conventions:

- **bit 0 = LSB** of byte 0; bit n is inside byte n/8 at position n%8.
- Multi-byte values are **little-endian**: the byte with bits [0..7] holds the
  least significant 8 bits.
- `MAX_PICKS_TOTAL = 9999`, `MAX_PICKS_PER_BLOCK = 9999`, `MAX_BLOCKS = 500`,
  `DESIGN_RECORD_NAME_MAX = 16` on S3.
- Two integrity schemes are in use: **CRC-16/CCITT** (poly 0x1021, init 0xFFFF)
  in the RTC and design records, 

  and **FNV-1a 32-bit** (offset 2166136261,
  prime 16777619) in the EEPROM run-state record.

---

## 1. RTC run-state (DS1307) — 10 B / 80 bits

Layout version 2. One record is written whole in a single I2C transaction;
two ping-pong slots live at SRAM 0x08 and 0x12.

### Bitfield schematic

```
 bit 0                                         47 48   55 56 60 63 64          79
┌──────────────────┬────────────────────────────┬───────┬──────┬────┬────┬─────────┐
│ pick_index u16   │       picks_woven u32      │ box_  │prev_ │pend│seq │   ver   │
│     [0..15]      │          [16..47]          │ set   │box   │[56]│[57 │ [61..63]│
│  bytes 0-1 (LE)  │       bytes 2-5 (LE)       │[48..51│[52..55]    ..60]│        │
└──────────────────┴────────────────────────────┴───────┴──────┴────┬────┴─────────┘
                                                                    │ CRC-16 [64..79]
                                                                    │ bytes 8-9 (LE)
```

### Bit range table

| Bit range | Width | Field | Notes |
| --- | --- | --- | --- |
| 0–15 | 16 | `pick_index` u16 | LE, 0-based position; rejects `>= MAX_PICKS_TOTAL` |
| 16–47 | 32 | `picks_woven` u32 | LE, cumulative production counter, can exceed 65,535 |
| 48–51 | 4 | `box_set` | low nibble of byte 6; 1–4, 0 = unknown |
| 52–55 | 4 | `prev_box` | high nibble of byte 6; 1–4, 0 = unknown |
| 56 | 1 | `pending` | box-change pending flag (byte 7 bit 0) |
| 57–60 | 4 | `seq` | rolling 0–15 (byte 7 bits 1–4) |
| 61–63 | 3 | `layout_version` | = 2 (byte 7 bits 5–7) |
| 64–79 | 16 | CRC-16/CCITT | over bits 0–63 (bytes 8–9, LE) |

### Byte table

| Byte | Bits | Field | Encoding |
| --- | --- | --- | --- |
| 0 | 0–7 | `pick_index` low | LE byte 0 |
| 1 | 8–15 | `pick_index` high | LE byte 1 |
| 2 | 16–23 | `picks_woven` b0 | LE byte 2 |
| 3 | 24–31 | `picks_woven` b1 | LE byte 3 |
| 4 | 32–39 | `picks_woven` b2 | LE byte 4 |
| 5 | 40–47 | `picks_woven` b3 | LE byte 5 |
| 6 | 48–55 | `box_set` \| `prev_box` | bits 0–3 = box_set, bits 4–7 = prev_box |
| 7 | 56–63 | pending \| seq \| version | bit 0 pending, bits 1–4 seq, bits 5–7 version |
| 8 | 64–71 | CRC low | LE byte 8 |
| 9 | 72–79 | CRC high | LE byte 9 |

### Storage footprint

| Item | Bytes | Bits |
| --- | --- | --- |
| One record | 10 | 80 |
| Two slots (0x08, 0x12) | 20 | 160 |
| Self-test pattern (0x30) | 8 | 64 |
| **DS1307 SRAM used** | **28** | **224** |
| DS1307 SRAM available (0x08–0x3F) | 56 | 448 |

---

## 2. EEPROM run-state (24C32 @ 0x50) — 24 B / 192 bits

`RunStateRecord` (v2 magic `0x54524E32` = "TRN2"), one record per 32-byte
EEPROM page; the last page is the self-test page.

### Bitfield schematic

```
 byte:   0    1    2    3  │  4    5    6    7  │  8    9   10   11  │ 12   13   14   15  │ 16 17 18 19 │ 20   21   22   23
       ┌────────────────────┬────────────────────┬────────────────────┬────────────────────┬─────────────┬──────────────────┐
 field:│    magic u32 LE    │     seq u32 LE     │  pick_index i32 LE │  picks_woven u32   │st│fl│bs│pb  │  checksum u32 LE │
 bits: │     [0..31]        │      [32..63]      │      [64..95]      │     [96..127]      │128│136│144│152│    [160..191]    │
       └────────────────────┴────────────────────┴────────────────────┴────────────────────┴─────────────┴──────────────────┘
```

### Bit range table

| Bit range | Width | Field | Notes |
| --- | --- | --- | --- |
| 0–31 | 32 | `magic` u32 | `0x54524E32` ("TRN2"), rejects blank/wrong records |
| 32–63 | 32 | `seq` u32 | monotonically increasing; newest wins |
| 64–95 | 32 | `pick_index` i32 | signed; 0-based position |
| 96–127 | 32 | `picks_woven` | `long`, 32-bit on S3 (ILP32) |
| 128–135 | 8 | `state` | `MachineState` (ST_RUN / ST_JAM) |
| 136–143 | 8 | `flags` | bit 0 = `RUN_STATE_FLAG_BOX_PENDING` |
| 144–151 | 8 | `box_set` | 1–4, 0 = unknown |
| 152–159 | 8 | `prev_box` | 1–4, 0 = unknown |
| 160–191 | 32 | `checksum` u32 | FNV-1a over bytes 0–19 |

### Byte table

| Byte | Bits | Field | Encoding |
| --- | --- | --- | --- |
| 0–3 | 0–31 | `magic` | u32 LE |
| 4–7 | 32–63 | `seq` | u32 LE |
| 8–11 | 64–95 | `pick_index` | i32 LE |
| 12–15 | 96–127 | `picks_woven` | u32 LE (`long`) |
| 16 | 128–135 | `state` | u8 |
| 17 | 136–143 | `flags` | u8, bit 0 = box pending |
| 18 | 144–151 | `box_set` | u8 |
| 19 | 152–159 | `prev_box` | u8 |
| 20–23 | 160–191 | `checksum` | u32 LE, FNV-1a of bytes 0–19 |

### Ring footprint (24C32 = 4,096 B, 32 B pages)

| Item | Bytes | Bits |
| --- | --- | --- |
| One record | 24 | 192 |
| Ring slots (`4096/32 − 1`) = 127 slots | 3,048 used | 24,384 |
| Padding per page (32 − 24) = 8 B × 127 | 1,016 | 8,128 |
| Self-test page (last, 8 B pattern in 32 B) | 32 | 256 |
| **EEPROM total** | **4,096** | **32,768** |

---

## 3. Design storage (ESP32-S3, NVS) — v7 record, 7–1,021 B

One NVS blob per slot, key `d0..d15`, namespace `dbx`. Slot 0 is the boot
design; slots 1–15 are web-named designs.

The reader and writer support **v7 only**. Existing v5/v6 blobs are rejected
and are not migrated; erase old saved designs or start with fresh NVS before
relying on saved designs with this firmware.

At boot, an ESP32/NVS build prints:

```text
Design record format: v7 only
```

When slot 0 is selected as the active user design, its load result is also
logged:

```text
[DESIGN] loaded v7 record (N blocks)
[DESIGN] no saved v7 record found
[DESIGN] saved record invalid/unsupported; v7 is required
```

### Record layout

```
┌─────────────────────┬──────────┬────────────────┬────────────────┬──────────┐
│ packed version/block│ name_len │ name (0..16 B) │ block[] (2 B  )│ CRC-16   │
│ count.bytes 0..1    │ byte 2   │ from byte 3    │ after name     │ last 2 B │
└─────────────────────┴──────────┴────────────────┴────────────────┴──────────┘
```

The two-byte little-endian header packs the 9-bit block count in bits 0–8 and
the 7-bit version in bits 9–15. The count range is 1–500 in this product.

| Header bits | Width | Field | Notes |
| --- | --- | --- | --- |
| 0–8 | 9 | `count` | blocks, 1–500 |
| 9–15 | 7 | `version` | = 7 |

After the packed header, byte 2 stores `name_len` (0–16), followed by a
printable-ASCII name. The CRC-16/CCITT covers all bytes before its two-byte
little-endian checksum.

### One block — 16-bit bitfield

```
 bits 0..1     bits 2..15
┌────────────┬───────────────────┐
│ box - 1    │ picks - 1         │
│ 2 bits     │ 14 bits           │
└────────────┴───────────────────┘
```

| Bits in block | Width | Field | Notes |
| --- | --- | --- | --- |
| 0–1 | 2 | `box - 1` | encodes box 1–4 |
| 2–15 | 14 | `picks - 1` | encodes picks 1–9999 |

### Byte table (L = name length, n = block count)

| Bytes | Bits | Field |
| --- | --- | --- |
| 0–1 | header | packed count (bits 0–8) and version (bits 9–15), LE |
| 2 | 16–23 | `name_len` |
| 3 … 3+L−1 | name | printable ASCII |
| 3+L+2i … 4+L+2i | per block | packed `box - 1` and `picks - 1`, LE |
| end−2, end−1 | last 16 | CRC-16/CCITT |

### Size table

The design name is variable length: for an entered name of `L` characters
(`0 <= L <= 16`), it occupies `8L` bits. The record size is
`2n + 5 + L` bytes; 128 name bits is only the 16-character maximum.

| Case | Header | Name bits (`8L`) | Blocks | CRC | Total bits | Total bytes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 block, no name | 24 | 0 | 16 | 16 | 56 | **7** |
| 50 blocks, no name | 24 | 0 | 800 | 16 | 840 | **105** |
| 500 blocks, no name | 24 | 0 | 8,000 | 16 | 8,040 | **1,005** |
| 500 blocks, 16-char name (maximum) | 24 | 128 (maximum) | 8,000 | 16 | 8,168 | **1,021 (max)** |

### NVS entry accounting (1 entry = 32 B = 256 bits)

Entries per record = `1 (index) + ceil(bytes / 32)`.

| Case | Record B | Payload entries | Index | Total entries | Total bits |
| --- | --- | --- | --- | --- | --- |
| 1 block, no name | 7 | 1 | 1 | 2 | 512 |
| 50 blocks, no name | 105 | 4 | 1 | 5 | 1,280 |
| 500 blocks + 16-char name | 1,021 | 32 | 1 | 33 | 8,448 |

### Partition budget

| Item | Bytes | Bits |
| --- | --- | --- |
| NVS partition (`nvs`, 0x5000) | 20,480 | 163,840 |
| Entries at 32 B | 640 | 163,840 |
| Compaction reserve (126 entries) | 4,032 | 32,256 |
| Usable for data (~514 entries) | ~16,448 | ~131,584 |

Consequence: 16 full 500-block designs need 528 entries and do **not** fit
within the 514 entries left after the compaction reserve, even before other
NVS users are counted. The actual number of max-size designs is lower because
Wi-Fi credentials and settings use the same partition.

---

## Which backend runs on the S3

| Record | Active when | Notes |
| --- | --- | --- |
| RTC run-state | `DROPBOX_FEATURE_RUNSTATE_RTC = 1` | GUI-only build option; no model preset enables it |
| EEPROM run-state | `DROPBOX_FEATURE_RUNSTATE_EEPROM = 1` | default in `models/*.h` |
| Design storage | `DROPBOX_FEATURE_DESIGN_STORAGE = 1` and `ARDUINO_ARCH_ESP32` | always NVS on S3 |

The two run-state backends are mutually exclusive at compile time
(`include/feature_macros.h` rejects both being set), so an S3 build carries
exactly one of the two layouts above.

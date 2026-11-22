/* Compact design record (v7): 2 bytes per block plus an optional name.
 *   [version 7 bits + count 9 bits, LE][name_len 1][name 0..16]
 *   [box - 1: 2 bits, picks - 1: 14 bits] x n
 *   [crc16 2 LE]
 * No magic: the version field rejects erased flash and the CRC rejects
 * damaged data. The name lives inside the CRC so a rename cannot leave a
 * record whose label belongs to another design. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../../dropbox_state.h"

#if MAX_BLOCKS > 511
#error "Packed design records support at most 511 blocks"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define DESIGN_RECORD_VERSION 7
#define DESIGN_RECORD_NAME_MAX 16
/* packed version/count + name length + CRC */
#define DESIGN_RECORD_FIXED 5

/** Bytes a record with `count` blocks and a `name_len` name occupies. */
size_t design_record_bytes(int count, size_t name_len);
/** Size of the largest possible record (MAX_BLOCKS, longest name). */
size_t design_record_max_bytes(void);
/** True for a 0..16 character printable ASCII name. */
bool design_record_name_valid(const char *name);
/** Serialize a validated design. `name` may be NULL or empty. Returns bytes
 *  written, 0 when the name or size is invalid. */
size_t design_record_pack(uint8_t *out, size_t max, const char *name,
			  const PatternBlock *blocks, int count);
/** Validate and deserialize. `name`/`name_cap` may be NULL; it then receives
 *  nothing. On failure it returns false and `count` is left unchanged. */
bool design_record_unpack(const uint8_t *in, size_t len, char *name,
			  size_t name_cap, PatternBlock *blocks, int max_blocks,
			  int *count);

#ifdef __cplusplus
}
#endif

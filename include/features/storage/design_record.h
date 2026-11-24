/* Fixed design record (v8): [name 16][header 2][reserved 2]
 * [packed blocks 2 x MAX_BLOCKS][reserved 2][CRC-16 2].
 * Unused name and block bytes plus both reserved fields are zero-filled. */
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

#define DESIGN_RECORD_VERSION 8
#define DESIGN_RECORD_NAME_MAX 16

/** Packed record header: version (7 bits) + block count (9 bits), LE. */
typedef struct __attribute__((packed)) {
	uint16_t count   : 9;  /* bits [8:0]  — 0..511 blocks      */
	uint16_t version : 7;  /* bits [15:9] — record format ver   */
} PackedRecordHeader;

typedef struct __attribute__((packed)) {
	uint8_t name[DESIGN_RECORD_NAME_MAX];
	PackedRecordHeader header;
	uint16_t reserved1;
	PackedBlock blocks[MAX_BLOCKS];
	uint16_t reserved2;
	uint16_t crc;
} PackedDesignRecord;

#if defined(__cplusplus)
static_assert(sizeof(PackedRecordHeader) == 2,
	"PackedRecordHeader must be exactly 2 bytes");
static_assert(sizeof(PackedDesignRecord) ==
	2 * MAX_BLOCKS + DESIGN_RECORD_NAME_MAX + 8,
	"PackedDesignRecord layout must match the v8 storage format");
static_assert(offsetof(PackedDesignRecord, header) ==
	DESIGN_RECORD_NAME_MAX,
	"PackedDesignRecord header offset must match v8");
static_assert(offsetof(PackedDesignRecord, blocks) ==
	DESIGN_RECORD_NAME_MAX + 4,
	"PackedDesignRecord block offset must match v8");
static_assert(offsetof(PackedDesignRecord, reserved2) ==
	DESIGN_RECORD_NAME_MAX + 4 + 2 * MAX_BLOCKS,
	"PackedDesignRecord reserved2 offset must match v8");
static_assert(offsetof(PackedDesignRecord, crc) ==
	sizeof(PackedDesignRecord) - sizeof(uint16_t),
	"PackedDesignRecord CRC must be the final field");
#else
_Static_assert(sizeof(PackedRecordHeader) == 2,
	"PackedRecordHeader must be exactly 2 bytes");
_Static_assert(sizeof(PackedDesignRecord) ==
	2 * MAX_BLOCKS + DESIGN_RECORD_NAME_MAX + 8,
	"PackedDesignRecord layout must match the v8 storage format");
_Static_assert(offsetof(PackedDesignRecord, header) ==
	DESIGN_RECORD_NAME_MAX,
	"PackedDesignRecord header offset must match v8");
_Static_assert(offsetof(PackedDesignRecord, blocks) ==
	DESIGN_RECORD_NAME_MAX + 4,
	"PackedDesignRecord block offset must match v8");
_Static_assert(offsetof(PackedDesignRecord, reserved2) ==
	DESIGN_RECORD_NAME_MAX + 4 + 2 * MAX_BLOCKS,
	"PackedDesignRecord reserved2 offset must match v8");
_Static_assert(offsetof(PackedDesignRecord, crc) ==
	sizeof(PackedDesignRecord) - sizeof(uint16_t),
	"PackedDesignRecord CRC must be the final field");
#endif

/** Fixed bytes in a v8 design record. */
#define DESIGN_RECORD_BYTES (sizeof(PackedDesignRecord))

/** Fixed record size for valid count and name-length inputs; 0 if invalid. */
size_t design_record_bytes(int count, size_t name_len);
/** Size of a design record (same as design_record_bytes(MAX_BLOCKS, 16)). */
size_t design_record_max_bytes(void);
/** True for a 0..16 character printable ASCII name. */
bool design_record_name_valid(const char *name);
/** Serialize a validated design. `name` may be NULL or empty. Returns bytes
 *  written, 0 when the name or size is invalid. */
size_t design_record_pack(uint8_t *out, size_t max, const char *name,
			  const PatternBlock *blocks, int count);
/** Serialize already-packed blocks without expanding them to PatternBlock. */
size_t design_record_pack_packed(uint8_t *out, size_t max, const char *name,
				 const PackedBlock *blocks, int count);
/** Validate and deserialize. `name`/`name_cap` may be NULL; it then receives
 *  nothing. On failure it returns false and `count` is left unchanged. */
bool design_record_unpack(const uint8_t *in, size_t len, char *name,
			  size_t name_cap, PatternBlock *blocks, int max_blocks,
			  int *count);
/** Validate and deserialize directly into 2-byte packed blocks. */
bool design_record_unpack_packed(const uint8_t *in, size_t len, char *name,
				 size_t name_cap, PackedBlock *blocks,
				 int max_blocks, int *count);

#ifdef __cplusplus
}
#endif

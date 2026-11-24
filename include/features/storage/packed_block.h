#pragma once

#include <stdint.h>

/** Two-byte runtime/storage block: box-1 (2 bits) + picks-1 (14 bits). */
typedef struct __attribute__((packed)) {
	uint16_t box_m1 : 2;   /* bits [1:0] */
	uint16_t picks_m1 : 14; /* bits [15:2] */
} PackedBlock;

#if defined(__cplusplus)
static_assert(sizeof(PackedBlock) == 2,
	      "PackedBlock must remain exactly 2 bytes");
#else
_Static_assert(sizeof(PackedBlock) == 2,
	       "PackedBlock must remain exactly 2 bytes");
#endif

static inline uint8_t packed_block_box(const PackedBlock *block)
{
	return (uint8_t)(block->box_m1 + 1u);
}

static inline uint16_t packed_block_picks(const PackedBlock *block)
{
	return (uint16_t)(block->picks_m1 + 1u);
}

static inline void packed_block_set_box(PackedBlock *block, uint8_t box)
{
	block->box_m1 = (uint16_t)(box - 1u);
}

static inline void packed_block_set_picks(PackedBlock *block,
					  uint16_t picks)
{
	block->picks_m1 = (uint16_t)(picks - 1u);
}

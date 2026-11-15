/* One NVS blob per saved design (ESP32 targets). Slot 0 holds the design the
 * editor saves and the machine boots with; slots 1..15 are named designs
 * managed from the web. Other boards keep the fixed EEPROM record in
 * eeprom_storage.c and have slot 0 only.
 *
 * Threading: save() and load() use one buffer and must run on the machine
 * loop; add(), info() and rename() use a second buffer and run on the portal
 * task. Splitting the buffers is why the two paths cannot corrupt each
 * other's record. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "design_record.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DESIGN_STORE_SLOTS 16
#define DESIGN_STORE_ACTIVE_SLOT 0
/* One NVS page worth of entries stays free so NVS can copy live records out
 * of a page before erasing it. Without that slack a save can fail even when
 * the partition still reports free entries. */
#define DESIGN_STORE_RESERVE_ENTRIES 126

/** NVS usage as entry bytes: 32 B per entry, page headers excluded.
 *  `valid` is false on boards without an NVS design store or when the
 *  statistics are unavailable, in which case the other fields stay 0. */
typedef struct DesignStoreSpace {
	bool valid;
	uint32_t used_bytes;
	uint32_t total_bytes;
	/* NVS keeps some entries reserved for its own bookkeeping; this is what
	 * is actually usable for data. `free_entries` would overstate it. */
	uint32_t available_entries;
} DesignStoreSpace;

/** One slot as the web list needs it. */
typedef struct DesignStoreInfo {
	bool exists;
	uint16_t blocks;
	uint32_t picks;
	char name[DESIGN_RECORD_NAME_MAX + 1];
} DesignStoreInfo;

/** True when this build stores designs as NVS blobs. */
bool design_store_available(void);
/** Read partition usage; returns false when there is no NVS design store. */
bool design_store_space(DesignStoreSpace *out);
/** Entry count a record of `bytes` needs: one index plus 32-byte payloads. */
uint32_t design_store_entries_for(size_t bytes);

/** Write the active design (machine loop only). */
bool design_store_save(uint8_t slot, const char *name, const PatternBlock *blocks,
		       int count);
/** Write any slot from the web (portal task only). */
bool design_store_add(uint8_t slot, const char *name, const PatternBlock *blocks,
		      int count);
/** Read and validate one design (machine loop only). `name` may be NULL. */
bool design_store_load(uint8_t slot, char *name, size_t name_cap,
		       PatternBlock *blocks, int max_blocks, int *count);
/** Same read for the web handlers (portal task only). */
bool design_store_read(uint8_t slot, PatternBlock *blocks, int max_blocks,
		       int *count);
/** Name and size of one slot (portal task only). */
bool design_store_info(uint8_t slot, DesignStoreInfo *out);
/** Rewrite one record with a new name (portal task only). */
bool design_store_rename(uint8_t slot, const char *name);
/** Lowest free slot above the active one, or -1 when all are taken. */
int design_store_free_slot(void);
/** True when the slot holds a record. */
bool design_store_exists(uint8_t slot);
/** Remove a record; returns false on an NVS error. */
bool design_store_erase(uint8_t slot);

#ifdef __cplusplus
}
#endif

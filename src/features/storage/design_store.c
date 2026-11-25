#include "../../../include/features/storage/design_store.h"
#include "../../../include/features/storage/storage_api.h"
#include "../../../include/platform_api.h"

#include <stdio.h>
#include <string.h>

#define NVS_ENTRY_BYTES 32

uint32_t design_store_entries_for(size_t bytes)
{
	return 1u +
	       (uint32_t)((bytes + NVS_ENTRY_BYTES - 1u) / NVS_ENTRY_BYTES);
}

#if DROPBOX_DESIGN_STORE_NVS

#include <nvs.h>

#define DESIGN_STORE_NS "dbx"
#define STORE_BUF_BYTES DESIGN_RECORD_BYTES

/* machine-loop record buffer (save/load) */
static uint8_t loop_buf[STORE_BUF_BYTES];
/* portal-task record buffer (add/info/rename) */
static uint8_t portal_buf[STORE_BUF_BYTES];

static uint16_t record_word(const uint8_t *buf, size_t offset)
{
	return (uint16_t)(buf[offset] | ((uint16_t)buf[offset + 1] << 8));
}

static void log_bitfield_samples(const char *operation, const uint8_t *buf,
				 int count)
{
	const uint16_t header = record_word(buf, 16);
	platform_log("[DESIGN] bitfield %s: header=0x%04X bytes=%02X %02X "
		     "version=%u count=%u\n",
		     operation, (unsigned)header, (unsigned)buf[16],
		     (unsigned)buf[17], (unsigned)(header >> 9),
		     (unsigned)(header & 0x01FFu));

	const int samples = count < 3 ? count : 3;
	for (int i = 0; i < samples; i++) {
		const size_t offset = 20u + (size_t)i * 2u;
		const uint16_t raw = record_word(buf, offset);
		platform_log("[DESIGN] bitfield %s block[%d]: raw=0x%04X "
			     "bytes=%02X %02X "
			     "box=%u box_m1=%u picks=%u picks_m1=%u\n",
			     operation, i, (unsigned)raw, (unsigned)buf[offset],
			     (unsigned)buf[offset + 1],
			     (unsigned)((raw & 0x0003u) + 1u),
			     (unsigned)(raw & 0x0003u),
			     (unsigned)((raw >> 2) + 1u), (unsigned)(raw >> 2));
	}

	if (count > samples) {
		const int i = count - 1;
		const size_t offset = 20u + (size_t)i * 2u;
		const uint16_t raw = record_word(buf, offset);
		platform_log("[DESIGN] bitfield %s block[%d]: raw=0x%04X "
			     "bytes=%02X %02X "
			     "box=%u box_m1=%u picks=%u picks_m1=%u\n",
			     operation, i, (unsigned)raw, (unsigned)buf[offset],
			     (unsigned)buf[offset + 1],
			     (unsigned)((raw & 0x0003u) + 1u),
			     (unsigned)(raw & 0x0003u),
			     (unsigned)((raw >> 2) + 1u), (unsigned)(raw >> 2));
	}
}

static bool store_open(uint8_t slot, nvs_open_mode_t mode, nvs_handle_t *handle,
		       char *key)
{
	if (slot >= DESIGN_STORE_SLOTS)
		return false;
	snprintf(key, 4, "d%u", slot);
	return nvs_open(DESIGN_STORE_NS, mode, handle) == ESP_OK;
}

static bool store_read_blob(uint8_t slot, uint8_t *buf, size_t cap,
			    size_t *len_out)
{
	nvs_handle_t handle;
	char key[4];
	if (!store_open(slot, NVS_READONLY, &handle, key))
		return false;

	size_t len = 0;
	esp_err_t err = nvs_get_blob(handle, key, NULL, &len);
	if (err == ESP_OK && len > cap)
		err = ESP_ERR_INVALID_SIZE;
	if (err == ESP_OK)
		err = nvs_get_blob(handle, key, buf, &len);
	nvs_close(handle);
	if (err != ESP_OK)
		return false;

	*len_out = len;
	return true;
}

static bool store_read(uint8_t slot, uint8_t *buf, size_t cap, char *name,
		       size_t name_cap, PatternBlock *blocks, int max_blocks,
		       int *count)
{
	size_t len = 0;
	if (!store_read_blob(slot, buf, cap, &len))
		return false;
	if (!design_record_unpack(buf, len, name, name_cap, blocks, max_blocks,
				  count))
		return false;

	log_bitfield_samples("read", buf, *count);
	return true;
}

static bool store_read_packed(uint8_t slot, uint8_t *buf, size_t cap,
			      char *name, size_t name_cap, PackedBlock *blocks,
			      int max_blocks, int *count)
{
	size_t len = 0;
	if (!store_read_blob(slot, buf, cap, &len))
		return false;
	if (!design_record_unpack_packed(buf, len, name, name_cap, blocks,
					 max_blocks, count))
		return false;

	log_bitfield_samples("read", buf, *count);
	return true;
}

static bool store_commit_blob(uint8_t slot, uint8_t *buf, size_t len, int count)
{
	const uint32_t needed = design_store_entries_for(len);
	DesignStoreSpace space;
	/* An overwrite is checked as if it needed the full record, because the
	 * old entries are only freed after the new blob is written. */
	if (design_store_space(&space) &&
	    space.available_entries < needed + DESIGN_STORE_RESERVE_ENTRIES) {
		platform_log(
		    "[DESIGN] NVS full: need %u entries, %u available\n",
		    (unsigned)needed, (unsigned)space.available_entries);
		return false;
	}

	nvs_handle_t handle;
	char key[4];
	if (!store_open(slot, NVS_READWRITE, &handle, key))
		return false;

	esp_err_t err = nvs_set_blob(handle, key, buf,
				     len); // write 1024 bytes to key "d0 "
	if (err == ESP_OK)
		err = nvs_commit(handle); // flush to flash
	nvs_close(handle);
	if (err != ESP_OK)
		return false;

	log_bitfield_samples("write", buf, count);
	return true;
}

static bool store_write(uint8_t slot, const char *name,
			const PatternBlock *blocks, int count, uint8_t *buf,
			size_t cap)
{
	const size_t len = design_record_pack(buf, cap, name, blocks, count);
	return len != 0 && store_commit_blob(slot, buf, len, count);
}

static bool store_write_packed(uint8_t slot, const char *name,
			       const PackedBlock *blocks, int count,
			       uint8_t *buf, size_t cap)
{
	const size_t len =
	    design_record_pack_packed(buf, cap, name, blocks, count);
	return len != 0 && store_commit_blob(slot, buf, len, count);
}

bool design_store_available(void)
{
	return true;
}

bool design_store_space(DesignStoreSpace *out)
{
	if (!out)
		return false;
	out->valid = false;
	out->used_bytes = 0;
	out->total_bytes = 0;
	out->available_entries = 0;

	nvs_stats_t stats;
	if (nvs_get_stats(NULL, &stats) != ESP_OK || stats.total_entries == 0)
		return false;

	out->used_bytes = (uint32_t)stats.used_entries * NVS_ENTRY_BYTES;
	out->total_bytes = (uint32_t)stats.total_entries * NVS_ENTRY_BYTES;
	out->available_entries = (uint32_t)stats.available_entries;
	out->valid = true;
	return true;
}

bool design_store_save(uint8_t slot, const char *name,
		       const PackedBlock *blocks, int count)
{
	return store_write_packed(slot, name, blocks, count, loop_buf,
				  sizeof loop_buf);
}

bool design_store_add(uint8_t slot, const char *name,
		      const PatternBlock *blocks, int count)
{
	return store_write(slot, name, blocks, count, portal_buf,
			   sizeof portal_buf);
}

bool design_store_load(uint8_t slot, char *name, size_t name_cap,
		       PackedBlock *blocks, int max_blocks, int *count)
{
	return store_read_packed(slot, loop_buf, sizeof loop_buf, name,
				 name_cap, blocks, max_blocks, count);
}

bool design_store_read(uint8_t slot, PatternBlock *blocks, int max_blocks,
		       int *count)
{
	return store_read(slot, portal_buf, sizeof portal_buf, NULL, 0, blocks,
			  max_blocks, count);
}

bool design_store_info(uint8_t slot, DesignStoreInfo *out)
{
	if (!out)
		return false;
	memset(out, 0, sizeof(*out));

	PackedBlock blocks[MAX_BLOCKS];
	int count = 0;
	if (!store_read_packed(slot, portal_buf, sizeof portal_buf, out->name,
			       sizeof out->name, blocks, MAX_BLOCKS, &count))
		return false;

	out->exists = true;
	out->blocks = (uint16_t)count;
	for (int i = 0; i < count; i++)
		out->picks += packed_block_picks(&blocks[i]);
	return true;
}

bool design_store_rename(uint8_t slot, const char *name)
{
	if (!design_record_name_valid(name))
		return false;

	PackedBlock blocks[MAX_BLOCKS];
	int count = 0;
	if (!store_read_packed(slot, portal_buf, sizeof portal_buf, NULL, 0,
			       blocks, MAX_BLOCKS, &count))
		return false;

	return store_write_packed(slot, name, blocks, count, portal_buf,
				  sizeof portal_buf);
}

int design_store_free_slot(void)
{
	for (uint8_t slot = DESIGN_STORE_ACTIVE_SLOT + 1;
	     slot < DESIGN_STORE_SLOTS; slot++) {
		if (!design_store_exists(slot))
			return (int)slot;
	}
	return -1;
}

bool design_store_exists(uint8_t slot)
{
	nvs_handle_t handle;
	char key[4];
	if (!store_open(slot, NVS_READONLY, &handle, key))
		return false;

	size_t len = 0;
	const bool found =
	    nvs_get_blob(handle, key, NULL, &len) == ESP_OK && len > 0;
	nvs_close(handle);
	return found;
}

bool design_store_erase(uint8_t slot)
{
	nvs_handle_t handle;
	char key[4];
	if (!store_open(slot, NVS_READWRITE, &handle, key))
		return false;

	esp_err_t err = nvs_erase_key(handle, key);
	if (err == ESP_ERR_NVS_NOT_FOUND)
		err = ESP_OK;
	if (err == ESP_OK)
		err = nvs_commit(handle);
	nvs_close(handle);
	return err == ESP_OK;
}

#else

/* RP2040 and other targets keep the fixed record in eeprom_storage.c. */
bool design_store_available(void)
{
	return false;
}

bool design_store_space(DesignStoreSpace *out)
{
	if (out) {
		out->valid = false;
		out->used_bytes = 0;
		out->total_bytes = 0;
		out->available_entries = 0;
	}
	return false;
}

bool design_store_save(uint8_t slot, const char *name,
		       const PackedBlock *blocks, int count)
{
	(void)slot;
	(void)name;
	(void)blocks;
	(void)count;
	return false;
}

bool design_store_add(uint8_t slot, const char *name,
		      const PatternBlock *blocks, int count)
{
	(void)slot;
	(void)name;
	(void)blocks;
	(void)count;
	return false;
}

bool design_store_load(uint8_t slot, char *name, size_t name_cap,
		       PackedBlock *blocks, int max_blocks, int *count)
{
	(void)slot;
	(void)name;
	(void)name_cap;
	(void)blocks;
	(void)max_blocks;
	(void)count;
	return false;
}

bool design_store_info(uint8_t slot, DesignStoreInfo *out)
{
	(void)slot;
	(void)out;
	return false;
}

bool design_store_read(uint8_t slot, PatternBlock *blocks, int max_blocks,
		       int *count)
{
	(void)slot;
	(void)blocks;
	(void)max_blocks;
	(void)count;
	return false;
}

bool design_store_rename(uint8_t slot, const char *name)
{
	(void)slot;
	(void)name;
	return false;
}

int design_store_free_slot(void)
{
	return -1;
}

bool design_store_exists(uint8_t slot)
{
	(void)slot;
	return false;
}

bool design_store_erase(uint8_t slot)
{
	(void)slot;
	return false;
}

#endif

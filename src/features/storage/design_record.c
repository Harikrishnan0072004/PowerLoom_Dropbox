#include "../../../include/features/storage/design_record.h"

#include <string.h>

/* CRC-16/CCITT (poly 0x1021, init 0xFFFF), same variant as the RTC record. */
static uint16_t crc16_ccitt(const uint8_t *data, size_t length)
{
	uint16_t crc = 0xFFFF;
	for (size_t i = 0; i < length; i++) {
		crc ^= (uint16_t)data[i] << 8;
		for (int bit = 0; bit < 8; bit++)
			crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021)
					     : (uint16_t)(crc << 1);
	}
	return crc;
}

size_t design_record_bytes(int count, size_t name_len)
{
	if (count < 1 || count > MAX_BLOCKS ||
	    name_len > DESIGN_RECORD_NAME_MAX)
		return 0;
	return sizeof(PackedDesignRecord);
}

size_t design_record_max_bytes(void)
{
	return sizeof(PackedDesignRecord);
}

bool design_record_name_valid(const char *name)
{
	if (!name)
		return false;
	const size_t length = strlen(name);
	if (length > DESIGN_RECORD_NAME_MAX)
		return false;
	for (size_t i = 0; i < length; i++) {
		const unsigned char c = (unsigned char)name[i];
		if (c < 0x20 || c > 0x7E)
			return false;
	}
	return true;
}

size_t design_record_pack(uint8_t *out, size_t max, const char *name,
			  const PatternBlock *blocks, int count)
{
	if (!out || !blocks || count < 1 || count > MAX_BLOCKS)
		return 0;

	const size_t name_len = name ? strlen(name) : 0;
	if (name_len > DESIGN_RECORD_NAME_MAX ||
	    (name_len && !design_record_name_valid(name)))
		return 0;

	int total = 0;
	for (int i = 0; i < count; i++) {
		if (blocks[i].box < 1 || blocks[i].box > 4 ||
		    blocks[i].picks < 1 ||
		    blocks[i].picks > MAX_PICKS_PER_BLOCK)
			return 0;
		total += blocks[i].picks;
		if (total > MAX_PICKS_TOTAL)
			return 0;
	}

	if (max < sizeof(PackedDesignRecord))
		return 0;

	PackedDesignRecord record;
	memset(&record, 0, sizeof record);
	record.header.version = DESIGN_RECORD_VERSION;
	record.header.count = (uint16_t)count;
	if (name_len)
		memcpy(record.name, name, name_len);
	for (int i = 0; i < count; i++) {
		record.blocks[i].box_m1 = (uint16_t)(blocks[i].box - 1u);
		record.blocks[i].picks_m1 = (uint16_t)(blocks[i].picks - 1u);
	}
	record.crc = crc16_ccitt((const uint8_t *)&record,
				 offsetof(PackedDesignRecord, crc));
	memcpy(out, &record, sizeof record);
	return sizeof record;
}
//(packs 1024 B + CRC)
size_t design_record_pack_packed(uint8_t *out, size_t max, const char *name,
				 const PackedBlock *blocks, int count)
{
	if (!out || !blocks || count < 1 || count > MAX_BLOCKS)
		return 0;

	const size_t name_len = name ? strlen(name) : 0;
	if (name_len > DESIGN_RECORD_NAME_MAX ||
	    (name_len && !design_record_name_valid(name)))
		return 0;

	int total = 0;
	for (int i = 0; i < count; i++) {
		const uint16_t picks = packed_block_picks(&blocks[i]);
		if (picks > MAX_PICKS_PER_BLOCK)
			return 0;
		total += picks;
		if (total > MAX_PICKS_TOTAL)
			return 0;
	}

	if (max < sizeof(PackedDesignRecord))
		return 0;

	PackedDesignRecord record;
	memset(&record, 0, sizeof record);
	record.header.version = DESIGN_RECORD_VERSION;
	record.header.count = (uint16_t)count;
	if (name_len)
		memcpy(record.name, name, name_len);
	for (int i = 0; i < count; i++)
		record.blocks[i] = blocks[i];
	record.crc = crc16_ccitt((const uint8_t *)&record,
				 offsetof(PackedDesignRecord, crc));
	memcpy(out, &record, sizeof record);
	return sizeof record;
}

static uint16_t read_le16(const uint8_t *bytes)
{
	return (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static bool unpack_record(const uint8_t *in, size_t len, char *name,
			  size_t name_cap, PatternBlock *plain_blocks,
			  PackedBlock *packed_blocks, int max_blocks,
			  int *count)
{
	if (!in || (!plain_blocks && !packed_blocks) || !count ||
	    len != sizeof(PackedDesignRecord))
		return false;

	PackedRecordHeader header;
	memcpy(&header, in + offsetof(PackedDesignRecord, header),
	       sizeof header);
	const int stored_count = (int)header.count;
	if (header.version != DESIGN_RECORD_VERSION || stored_count < 1 ||
	    stored_count > MAX_BLOCKS || stored_count > max_blocks ||
	    read_le16(in + offsetof(PackedDesignRecord, reserved1)) != 0 ||
	    read_le16(in + offsetof(PackedDesignRecord, reserved2)) != 0 ||
	    read_le16(in + offsetof(PackedDesignRecord, crc)) !=
		crc16_ccitt(in, offsetof(PackedDesignRecord, crc)))
		return false;

	size_t name_len = 0;
	while (name_len < DESIGN_RECORD_NAME_MAX && in[name_len] != 0) {
		if (in[name_len] < 0x20 || in[name_len] > 0x7E)
			return false;
		name_len++;
	}

	for (size_t i = name_len; i < DESIGN_RECORD_NAME_MAX; i++) {
		if (in[i] != 0)
			return false;
	}

	int total = 0;
	for (int i = 0; i < stored_count; i++) {
		PackedBlock block;
		memcpy(&block,
		       in + offsetof(PackedDesignRecord, blocks) +
			   (size_t)i * sizeof block,
		       sizeof block);
		const uint16_t picks = packed_block_picks(&block);
		if (picks > MAX_PICKS_PER_BLOCK)
			return false;
		total += picks;
		if (total > MAX_PICKS_TOTAL)
			return false;
		if (packed_blocks)
			packed_blocks[i] = block;
		else
			pattern_block_from_packed(&plain_blocks[i], &block);
	}

	for (int i = stored_count; i < MAX_BLOCKS; i++) {
		PackedBlock block;
		memcpy(&block,
		       in + offsetof(PackedDesignRecord, blocks) +
			   (size_t)i * sizeof block,
		       sizeof block);
		if (block.box_m1 != 0 || block.picks_m1 != 0)
			return false;
	}

	if (name && name_cap) {
		const size_t copy =
		    name_len < name_cap - 1 ? name_len : name_cap - 1;
		for (size_t i = 0; i < copy; i++)
			name[i] = (char)in[i];
		name[copy] = '\0';
	}

	*count = stored_count;
	return true;
}

bool design_record_unpack(const uint8_t *in, size_t len, char *name,
			  size_t name_cap, PatternBlock *blocks, int max_blocks,
			  int *count)
{
	return unpack_record(in, len, name, name_cap, blocks, NULL, max_blocks,
			     count);
}

bool design_record_unpack_packed(const uint8_t *in, size_t len, char *name,
				 size_t name_cap, PackedBlock *blocks,
				 int max_blocks, int *count)
{
	return unpack_record(in, len, name, name_cap, NULL, blocks, max_blocks,
			     count);
}

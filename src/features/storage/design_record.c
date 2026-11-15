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
	if (count < 0 || name_len > DESIGN_RECORD_NAME_MAX)
		return 0;
	return (size_t)count * 3u + DESIGN_RECORD_FIXED + name_len;
}

size_t design_record_max_bytes(void)
{
	return design_record_bytes(MAX_BLOCKS, DESIGN_RECORD_NAME_MAX);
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

	const size_t need = design_record_bytes(count, name_len);
	if (need == 0 || need > max)
		return 0;

	size_t pos = 0;
	out[pos++] = DESIGN_RECORD_VERSION;
	out[pos++] = (uint8_t)(count & 0xFF);
	out[pos++] = (uint8_t)((count >> 8) & 0xFF);
	out[pos++] = (uint8_t)name_len;
	for (size_t i = 0; i < name_len; i++)
		out[pos++] = (uint8_t)name[i];
	for (int i = 0; i < count; i++) {
		out[pos++] = blocks[i].box;
		out[pos++] = (uint8_t)(blocks[i].picks & 0xFF);
		out[pos++] = (uint8_t)((blocks[i].picks >> 8) & 0xFF);
	}
	const uint16_t crc = crc16_ccitt(out, pos);
	out[pos++] = (uint8_t)(crc & 0xFF);
	out[pos++] = (uint8_t)((crc >> 8) & 0xFF);
	return pos;
}

bool design_record_unpack(const uint8_t *in, size_t len, char *name,
			  size_t name_cap, PatternBlock *blocks, int max_blocks,
			  int *count)
{
	if (!in || !blocks || !count || len < DESIGN_RECORD_FIXED)
		return false;
	if (in[0] != DESIGN_RECORD_VERSION)
		return false;

	const int stored_count = (int)(in[1] | ((uint16_t)in[2] << 8));
	const size_t name_len = in[3];
	if (stored_count < 1 || stored_count > MAX_BLOCKS ||
	    stored_count > max_blocks || name_len > DESIGN_RECORD_NAME_MAX)
		return false;
	if (len != design_record_bytes(stored_count, name_len))
		return false;
	for (size_t i = 0; i < name_len; i++) {
		if (in[4 + i] < 0x20 || in[4 + i] > 0x7E)
			return false;
	}

	const uint16_t stored_crc =
	    (uint16_t)(in[len - 2] | ((uint16_t)in[len - 1] << 8));
	if (stored_crc != crc16_ccitt(in, len - 2))
		return false;

	int total = 0;
	size_t pos = 4 + name_len;
	for (int i = 0; i < stored_count; i++) {
		const uint8_t box = in[pos++];
		const uint16_t picks =
		    (uint16_t)(in[pos] | ((uint16_t)in[pos + 1] << 8));
		pos += 2;
		if (box < 1 || box > 4 || picks < 1 ||
		    picks > MAX_PICKS_PER_BLOCK)
			return false;
		total += picks;
		if (total > MAX_PICKS_TOTAL)
			return false;
		blocks[i].box = box;
		blocks[i].picks = picks;
	}

	if (name && name_cap) {
		const size_t copy = name_len < name_cap - 1 ? name_len : name_cap - 1;
		for (size_t i = 0; i < copy; i++)
			name[i] = (char)in[4 + i];
		name[copy] = '\0';
	}

	*count = stored_count;
	return true;
}

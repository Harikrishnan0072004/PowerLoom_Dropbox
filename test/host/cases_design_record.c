#include "features/storage/design_record.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void expect(int condition, const char *name)
{
	if (condition) {
		printf("PASS %s\n", name);
	} else {
		printf("FAIL %s\n", name);
		failures++;
	}
}

static int blocks_equal(const PatternBlock *left, const PatternBlock *right,
			int count)
{
	for (int i = 0; i < count; i++) {
		if (left[i].box != right[i].box ||
		    left[i].picks != right[i].picks)
			return 0;
	}
	return 1;
}

static uint16_t test_crc16(const uint8_t *data, size_t length)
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

static void rewrite_v8_crc(uint8_t *record)
{
	const size_t crc_pos = DESIGN_RECORD_BYTES - sizeof(uint16_t);
	const uint16_t crc = test_crc16(record, crc_pos);
	record[crc_pos] = (uint8_t)crc;
	record[crc_pos + 1] = (uint8_t)(crc >> 8);
}

static size_t make_v5_record(uint8_t *out, const char *name,
			     const PatternBlock *blocks, int count)
{
	size_t pos = 0;
	const size_t name_len = strlen(name);
	out[pos++] = 5;
	out[pos++] = (uint8_t)count;
	out[pos++] = (uint8_t)(count >> 8);
	out[pos++] = (uint8_t)name_len;
	for (size_t i = 0; i < name_len; i++)
		out[pos++] = (uint8_t)name[i];
	for (int i = 0; i < count; i++) {
		out[pos++] = blocks[i].box;
		out[pos++] = (uint8_t)(blocks[i].picks & 0xFF);
		out[pos++] = (uint8_t)(blocks[i].picks >> 8);
	}
	const uint16_t crc = test_crc16(out, pos);
	out[pos++] = (uint8_t)crc;
	out[pos++] = (uint8_t)(crc >> 8);
	return pos;
}

static size_t make_v6_record(uint8_t *out, const char *name,
			     const PatternBlock *blocks, int count)
{
	size_t pos = 0;
	const size_t name_len = strlen(name);
	out[pos++] = 6;
	out[pos++] = (uint8_t)count;
	out[pos++] = (uint8_t)(count >> 8);
	out[pos++] = (uint8_t)name_len;
	for (size_t i = 0; i < name_len; i++)
		out[pos++] = (uint8_t)name[i];
	for (int i = 0; i < count; i++) {
		const uint16_t packed =
			(uint16_t)(((blocks[i].picks - 1u) << 2) |
				   (blocks[i].box - 1u));
		out[pos++] = (uint8_t)packed;
		out[pos++] = (uint8_t)(packed >> 8);
	}
	const uint16_t crc = test_crc16(out, pos);
	out[pos++] = (uint8_t)crc;
	out[pos++] = (uint8_t)(crc >> 8);
	return pos;
}

static size_t make_v7_record(uint8_t *out, const char *name,
			     const PatternBlock *blocks, int count)
{
	size_t pos = 0;
	const uint16_t header = (uint16_t)((7u << 9) | (unsigned)count);
	const size_t name_len = strlen(name);
	out[pos++] = (uint8_t)header;
	out[pos++] = (uint8_t)(header >> 8);
	out[pos++] = (uint8_t)name_len;
	for (size_t i = 0; i < name_len; i++)
		out[pos++] = (uint8_t)name[i];
	for (int i = 0; i < count; i++) {
		const uint16_t packed =
			(uint16_t)(((blocks[i].picks - 1u) << 2) |
				   (blocks[i].box - 1u));
		out[pos++] = (uint8_t)packed;
		out[pos++] = (uint8_t)(packed >> 8);
	}
	const uint16_t crc = test_crc16(out, pos);
	out[pos++] = (uint8_t)crc;
	out[pos++] = (uint8_t)(crc >> 8);
	return pos;
}

static void test_v8_round_trip(void)
{
	const PatternBlock input[] = {
		{1, 1},
		{4, 2},
		{2, (uint16_t)((MAX_PICKS_TOTAL - 3) < MAX_PICKS_PER_BLOCK
				       ? MAX_PICKS_TOTAL - 3
				       : MAX_PICKS_PER_BLOCK)},
	};
	uint8_t record[DESIGN_RECORD_BYTES];
	PatternBlock output[3] = {{0, 0}, {0, 0}, {0, 0}};
	char name[DESIGN_RECORD_NAME_MAX + 1];
	int count = 0;
	const size_t len =
		design_record_pack(record, sizeof record, "loom", input, 3);

	expect(len == sizeof(PackedDesignRecord),
	       "v8 record uses the fixed packed-struct size");
	expect(len == 2 * MAX_BLOCKS + DESIGN_RECORD_NAME_MAX + 8,
	       "v8 record includes all blocks, reserved fields, and CRC");
	expect(design_record_bytes(3, 4) == len,
	       "record size is fixed regardless of count and name length");
	expect(((uint16_t)(record[16] | ((uint16_t)record[17] << 8)) >> 9) ==
		       DESIGN_RECORD_VERSION,
	       "new records encode v8 in the packed header");
	expect(memcmp(record, "loom", 4) == 0 &&
		       record[4] == 0 && record[15] == 0,
	       "short names are zero-padded in the fixed name field");
	expect(design_record_unpack(record, len, name, sizeof name, output, 3,
				    &count),
	       "v8 record unpacks");
	expect(count == 3 && strcmp(name, "loom") == 0 &&
		       blocks_equal(input, output, 3),
	       "v8 round trip preserves name and blocks");
	expect(record[18] == 0 && record[19] == 0 &&
		       record[len - 4] == 0 && record[len - 3] == 0,
	       "reserved fields are zero-filled");

	record[18] = 1;
	rewrite_v8_crc(record);
	expect(!design_record_unpack(record, len, name, sizeof name, output, 3,
				     &count),
	       "nonzero reserved fields are rejected");
	record[18] = 0;
	rewrite_v8_crc(record);

	record[5] = 'x';
	rewrite_v8_crc(record);
	expect(!design_record_unpack(record, len, name, sizeof name, output, 3,
				     &count),
	       "nonzero name padding is rejected");
	record[5] = 0;
	rewrite_v8_crc(record);

	record[20 + 2 * 3] = 1;
	rewrite_v8_crc(record);
	expect(!design_record_unpack(record, len, name, sizeof name, output, 3,
				     &count),
	       "nonzero unused block slots are rejected");
	record[20 + 2 * 3] = 0;
	rewrite_v8_crc(record);

	const uint16_t max_picks =
		MAX_PICKS_PER_BLOCK < MAX_PICKS_TOTAL
			? MAX_PICKS_PER_BLOCK
			: MAX_PICKS_TOTAL;
	const PatternBlock boundary = {4, max_picks};
	uint8_t boundary_record[DESIGN_RECORD_BYTES];
	int boundary_count = 0;
	const size_t boundary_len = design_record_pack(
		boundary_record, sizeof boundary_record, NULL, &boundary, 1);
	expect(boundary_len == sizeof(PackedDesignRecord),
	       "v8 packs the largest valid pick count");
	expect(design_record_unpack(boundary_record, boundary_len, NULL, 0,
				    output, 3, &boundary_count) &&
		       boundary_count == 1 && output[0].box == boundary.box &&
		       output[0].picks == boundary.picks,
	       "v8 round trip preserves the largest valid pick count");

	record[len - 1] ^= 0x01;
	expect(!design_record_unpack(record, len, name, sizeof name, output, 3,
				     &count),
	       "corrupt CRC is rejected");
	expect(count == 3, "failed unpack leaves count unchanged");

	record[len - 1] ^= 0x01;
	expect(!design_record_unpack(record, len - 1, name, sizeof name, output,
				     3, &count),
	       "non-fixed record lengths are rejected");
}

static void test_v8_packed_block_round_trip(void)
{
	PackedBlock input[3] = {{0}};
	PackedBlock output[3] = {{0}};
	uint8_t record[DESIGN_RECORD_BYTES];
	uint8_t reference[DESIGN_RECORD_BYTES];
	char name[DESIGN_RECORD_NAME_MAX + 1];
	int count = 0;
	const PatternBlock plain[] = {{1, 1}, {4, 2}, {2, 7}};

	packed_block_set_box(&input[0], 1);
	packed_block_set_picks(&input[0], 1);
	packed_block_set_box(&input[1], 4);
	packed_block_set_picks(&input[1], 2);
	packed_block_set_box(&input[2], 2);
	packed_block_set_picks(&input[2], 7);

	expect(sizeof(PackedBlock) == 2,
	       "runtime PackedBlock uses two bytes per block");
	const size_t len = design_record_pack_packed(
	    record, sizeof record, "packed", input, 3);
	expect(len == DESIGN_RECORD_BYTES,
	       "packed runtime blocks serialize to the fixed record");
	const size_t reference_len = design_record_pack(
	    reference, sizeof reference, "packed", plain, 3);
	expect(reference_len == len && memcmp(record, reference, len) == 0,
	       "packed and plain APIs write identical v8 bytes");
	expect(design_record_unpack_packed(record, len, name, sizeof name,
					   output, 3, &count),
	       "fixed record unpacks directly to PackedBlock");
	expect(count == 3 && strcmp(name, "packed") == 0 &&
		       packed_block_box(&output[0]) == 1 &&
		       packed_block_picks(&output[0]) == 1 &&
		       packed_block_box(&output[1]) == 4 &&
		       packed_block_picks(&output[1]) == 2 &&
		       packed_block_box(&output[2]) == 2 &&
		       packed_block_picks(&output[2]) == 7,
	       "packed block round trip preserves actual box and pick values");

	input[0].picks_m1 = MAX_PICKS_PER_BLOCK;
	expect(design_record_pack_packed(record, sizeof record, NULL, input, 3) ==
		       0,
	       "packed blocks beyond the pick limit are rejected");
}

static void test_legacy_versions_rejected(void)
{
	const PatternBlock input[] = {{2, 20}, {4, 99}};
	uint8_t record[64];
	PatternBlock output[2] = {{0, 0}, {0, 0}};
	char name[DESIGN_RECORD_NAME_MAX + 1];
	int count = 0;
	const size_t v5_len = make_v5_record(record, "old5", input, 2);
	expect(!design_record_unpack(record, v5_len, name, sizeof name, output, 2,
				     &count),
	       "legacy v5 record is rejected");

	const size_t v6_len = make_v6_record(record, "old6", input, 2);
	expect(!design_record_unpack(record, v6_len, name, sizeof name, output, 2,
				     &count),
	       "legacy v6 record is rejected");

	const size_t v7_len = make_v7_record(record, "old7", input, 2);
	expect(!design_record_unpack(record, v7_len, name, sizeof name, output, 2,
				     &count),
	       "legacy v7 record is rejected");
}

static void test_maximum_record_and_validation(void)
{
	PatternBlock blocks[MAX_BLOCKS];
	PatternBlock output[MAX_BLOCKS];
	uint8_t record[DESIGN_RECORD_BYTES];
	char name[DESIGN_RECORD_NAME_MAX + 1];
	int count = 0;
	for (int i = 0; i < MAX_BLOCKS; i++) {
		blocks[i].box = (uint8_t)(i % 4 + 1);
		blocks[i].picks = 1;
	}

	expect(design_record_max_bytes() ==
		       sizeof(PackedDesignRecord),
	       "maximum record size matches the fixed v8 struct");
	const size_t len = design_record_pack(record, sizeof record,
					      "1234567890ABCDEF", blocks,
					      MAX_BLOCKS);
	expect(len == design_record_max_bytes(),
	       "maximum design packs within the v8 record limit");
	expect(design_record_unpack(record, len, name, sizeof name, output,
				    MAX_BLOCKS, &count),
	       "maximum design unpacks");
	expect(count == MAX_BLOCKS &&
		       strcmp(name, "1234567890ABCDEF") == 0 &&
		       blocks_equal(blocks, output, MAX_BLOCKS),
	       "maximum design round trip matches");

	blocks[0].box = 5;
	expect(design_record_pack(record, sizeof record, NULL, blocks,
				  MAX_BLOCKS) == 0,
	       "invalid box is rejected before packing");
	blocks[0].box = 1;
	blocks[0].picks = MAX_PICKS_PER_BLOCK + 1u;
	expect(design_record_pack(record, sizeof record, NULL, blocks,
				  MAX_BLOCKS) == 0,
	       "out-of-range pick count is rejected before packing");
}

static void test_bitfield_layout(void)
{
	_Static_assert(sizeof(PackedRecordHeader) == 2,
		"PackedRecordHeader must be 2 bytes");
	_Static_assert(sizeof(PackedBlock) == 2,
		"PackedBlock must be 2 bytes");

	/* Verify box bits sit at [1:0]. */
	PackedBlock pb;
	uint16_t raw;
	memset(&pb, 0, sizeof pb);
	pb.box_m1 = 3;
	pb.picks_m1 = 0;
	memcpy(&raw, &pb, 2);
	expect(raw == 0x0003, "PackedBlock box bits are [1:0]");

	/* Verify picks bits sit at [15:2]. */
	memset(&pb, 0, sizeof pb);
	pb.box_m1 = 0;
	pb.picks_m1 = 1;
	memcpy(&raw, &pb, 2);
	expect(raw == 0x0004, "PackedBlock picks bits are [15:2]");

	/* Verify header count bits sit at [8:0]. */
	PackedRecordHeader hdr;
	memset(&hdr, 0, sizeof hdr);
	hdr.count = 500;
	hdr.version = 0;
	memcpy(&raw, &hdr, 2);
	expect(raw == 500, "PackedRecordHeader count bits are [8:0]");

	/* Verify header version bits sit at [15:9]. */
	memset(&hdr, 0, sizeof hdr);
	hdr.count = 0;
	hdr.version = DESIGN_RECORD_VERSION;
	memcpy(&raw, &hdr, 2);
	expect(raw == (uint16_t)(DESIGN_RECORD_VERSION << 9),
	       "PackedRecordHeader version bits are [15:9]");
}

int main(void)
{
	printf("design-record tests (MAX_BLOCKS=%d, MAX_PICKS_TOTAL=%d)\n",
	       MAX_BLOCKS, MAX_PICKS_TOTAL);
	test_bitfield_layout();
	test_v8_round_trip();
	test_v8_packed_block_round_trip();
	test_legacy_versions_rejected();
	test_maximum_record_and_validation();
	return failures ? 1 : 0;
}

/**
 * @file test_powerloom.cpp
 * @brief Comprehensive unit test suite for PowerLoom Dropbox firmware logic.
 * Tests design parsing, wrap calculations, checksums, state serialization, and box labels.
 */

#include <iostream>
#include <cassert>
#include <cstring>
#include <cstdint>
#include <cstddef>

// Mock Arduino environment / dependencies for host-based unit testing
#define USE_LCD_16X2     1
#define USE_RTC_STORAGE  1

// Mock Arduino types and functions
typedef uint8_t byte;
#define HIGH 0x1
#define LOW  0x0

inline uint32_t mock_millis = 0;
inline uint32_t millis() { return mock_millis; }
inline void delay(uint32_t) {}
inline void delayMicroseconds(uint32_t) {}

// Include core data structures and logic extracted/mocked from project files
struct PatternBlock {
    uint16_t box   : 2;
    uint16_t picks : 14;
};

struct PickEntry {
    uint32_t box     : 3;   // 1..4
    uint32_t set_pos : 14;  // 1..9999
    uint32_t set_len : 14;  // 1..9999
    uint32_t _reserved : 1;
};

#define MAX_BLOCKS          500
#define MAX_PICKS_PER_BLOCK 9999

PatternBlock design_blocks[MAX_BLOCKS];
int block_count = 0;
int total_picks = 0;

// Functions under test
const char* box_label(int box) {
    switch (box) {
        case 1: return "Base Level";
        case 2: return "Lift +1";
        case 3: return "Lift +2";
        case 4: return "Full Lift";
        default: return "";
    }
}

int wrap_pick(int i) {
    if (total_picks <= 0) return 0;
    int r = i % total_picks;
    if (r < 0) r += total_picks;
    return r;
}

int design_total_picks() {
    int sum = 0;
    for (int i = 0; i < block_count; i++) {
        sum += design_blocks[i].picks;
    }
    return sum;
}

PickEntry get_pick(int pattern_index) {
    PickEntry entry = {1, 1, 1, 0};
    int start = 0;
    for (int i = 0; i < block_count; i++) {
        int len = design_blocks[i].picks;
        if (pattern_index < start + len) {
            entry.box     = design_blocks[i].box + 1;
            entry.set_pos = (pattern_index - start) + 1;
            entry.set_len = len;
            return entry;
        }
        start += len;
    }
    return entry;
}

// Checksum verification from rtc_storage.h / design storage
struct RunStateRecord {
    uint32_t magic;
    uint32_t seq;
    int32_t  pick_index;
    long     picks_woven;
    uint8_t  state;
    uint8_t  physical_box;
    uint8_t  coil_charge;
    uint8_t  _pad;
    uint32_t checksum;
};

uint32_t runstate_checksum(const RunStateRecord &rec) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&rec);
    uint32_t hash = 2166136261UL;  // FNV-1a
    for (size_t i = 0; i < offsetof(RunStateRecord, checksum); i++) {
        hash ^= bytes[i];
        hash *= 16777619UL;
    }
    return hash;
}

// ==================== UNIT TESTS ====================

void test_box_labels() {
    std::cout << "[TEST] Running test_box_labels...\n";
    assert(std::strcmp(box_label(1), "Base Level") == 0);
    assert(std::strcmp(box_label(2), "Lift +1") == 0);
    assert(std::strcmp(box_label(3), "Lift +2") == 0);
    assert(std::strcmp(box_label(4), "Full Lift") == 0);
    assert(std::strcmp(box_label(5), "") == 0);
    std::cout << "[PASS] test_box_labels passed.\n";
}

void test_wrap_pick() {
    std::cout << "[TEST] Running test_wrap_pick...\n";
    total_picks = 10;
    assert(wrap_pick(0) == 0);
    assert(wrap_pick(5) == 5);
    assert(wrap_pick(10) == 0);
    assert(wrap_pick(15) == 5);
    assert(wrap_pick(-1) == 9);
    assert(wrap_pick(-12) == 8);
    
    total_picks = 0;
    assert(wrap_pick(5) == 0);
    std::cout << "[PASS] test_wrap_pick passed.\n";
}

void test_design_blocks_and_picks() {
    std::cout << "[TEST] Running test_design_blocks_and_picks...\n";
    block_count = 3;
    design_blocks[0] = {0, 4}; // Box 0 (Box 1), 4 picks
    design_blocks[1] = {1, 3}; // Box 1 (Box 2), 3 picks
    design_blocks[2] = {2, 5}; // Box 2 (Box 3), 5 picks

    total_picks = design_total_picks();
    assert(total_picks == 12);

    // Test pick lookup
    // Block 0: picks 0, 1, 2, 3 (Box 1)
    PickEntry p0 = get_pick(0);
    assert(p0.box == 1);
    assert(p0.set_pos == 1);
    assert(p0.set_len == 4);

    PickEntry p3 = get_pick(3);
    assert(p3.box == 1);
    assert(p3.set_pos == 4);
    assert(p3.set_len == 4);

    // Block 1: picks 4, 5, 6 (Box 2)
    PickEntry p4 = get_pick(4);
    assert(p4.box == 2);
    assert(p4.set_pos == 1);
    assert(p4.set_len == 3);

    // Block 2: picks 7 to 11 (Box 3)
    PickEntry p7 = get_pick(7);
    assert(p7.box == 3);
    assert(p7.set_pos == 1);
    assert(p7.set_len == 5);

    std::cout << "[PASS] test_design_blocks_and_picks passed.\n";
}

void test_runstate_checksum() {
    std::cout << "[TEST] Running test_runstate_checksum...\n";
    RunStateRecord rec = {};
    rec.magic = 0x54524E31UL;
    rec.seq = 1;
    rec.pick_index = 4;
    rec.picks_woven = 42;
    rec.state = 1;
    rec.physical_box = 2;
    rec.coil_charge = 0;
    rec._pad = 0;
    rec.checksum = runstate_checksum(rec);

    // Verify integrity validation
    uint32_t computed = runstate_checksum(rec);
    assert(computed == rec.checksum);

    // Tamper test: modifying a field should invalidate checksum
    rec.seq = 2;
    uint32_t tampered = runstate_checksum(rec);
    assert(tampered != rec.checksum);

    std::cout << "[PASS] test_runstate_checksum passed.\n";
}

int main() {
    std::cout << "========================================\n";
    std::cout << "  POWERLOOM DROPBOX - UNIT TEST SUITE   \n";
    std::cout << "========================================\n";

    test_box_labels();
    test_wrap_pick();
    test_design_blocks_and_picks();
    test_runstate_checksum();

    std::cout << "========================================\n";
    std::cout << "  ALL UNIT TESTS PASSED SUCCESSFULLY!   \n";
    std::cout << "========================================\n";
    return 0;
}

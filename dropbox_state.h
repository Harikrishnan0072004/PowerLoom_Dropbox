#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>
#include "feature_macros.h"
#include "board_config.h"

struct PatternBlock {
  int box;
  int picks;
};

struct DesignStorage {
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  PatternBlock blocks[MAX_BLOCKS];
  uint32_t checksum;
};

struct RunStateRecord {
  uint32_t magic;
  uint32_t seq;
  int32_t pick_index;
  long picks_woven;
  uint8_t state;
  uint8_t _pad[3];
  uint32_t checksum;
};

enum MachineState { ST_RUN, ST_JAM };

extern const size_t DESIGN_STORAGE_BYTES;
extern PatternBlock design_spec[MAX_BLOCKS];
extern int spec_count;
extern int SHUTTLE_PATTERN[MAX_PICKS_TOTAL];
extern int SHUTTLE_SET_POS[MAX_PICKS_TOTAL];
extern int SHUTTLE_SET_LEN[MAX_PICKS_TOTAL];
extern int total_picks;
extern int current_pick_index;
extern long picks_woven;
extern bool last_switch_state;
extern int virtual_crank_angle;
extern bool pick_incremented_flag;
extern uint32_t ms_per_degree;
extern uint32_t last_degree_ms;
extern MachineState machine_state;

/** Return the total number of picks in the active design. */
int design_total_picks();
/** Wrap an arbitrary pick index into the active pattern's valid range. */
int wrap_pick(int i);
/** Refresh the displays for the selected pattern entry. */
void update_outputs(int pattern_index);

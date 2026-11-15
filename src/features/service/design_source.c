#include "../../../include/features/service/design_source.h"

#include "../../../include/dropbox_state.h"
#include "../../../include/features/coils/coil_handling.h"
#include "../../../include/features/display/bcd_display.h"
#include "../../../include/features/sensors/sensor_handling.h"
#include "../../../include/features/storage/design_store.h"
#include "../../../include/features/storage/service_settings.h"
#include "../../../include/features/storage/storage_api.h"
#include "../../../include/platform_api.h"

int design_source_slot(uint8_t source)
{
	if (source == DESIGN_SOURCE_FACTORY)
		return -1;
	if (source == DESIGN_SOURCE_USER)
		return DESIGN_STORE_ACTIVE_SLOT;
	if (source < DESIGN_SOURCE_SLOT_FIRST)
		return -2;

	const int slot = (int)source - DESIGN_SOURCE_SLOT_FIRST + 1;
	return slot < DESIGN_STORE_SLOTS ? slot : -2;
}

bool design_source_known(uint8_t source)
{
	const int slot = design_source_slot(source);
	if (slot == -2)
		return false;
	/* Named slots only exist where designs live in NVS. */
	return slot <= DESIGN_STORE_ACTIVE_SLOT || design_store_available();
}

/* Load the design for one source id into design_spec. Extra web-only slots
 * add nothing here: they are ordinary storage slots. */
bool design_source_load(uint8_t source)
{
	const int slot = design_source_slot(source);
	if (slot < 0) {
		design_load_default();
		return true;
	}

	bool loaded = false;
	if (slot == DESIGN_STORE_ACTIVE_SLOT) {
		loaded = design_load_flash();
	} else {
		int count = 0;
		if (design_store_load((uint8_t)slot, NULL, 0, design_spec,
				      MAX_BLOCKS, &count)) {
			spec_count = count;
			loaded = true;
		}
	}
	if (!loaded)
		design_load_default();
	return loaded;
}

bool design_source_apply(uint8_t source)
{
	if (!design_source_known(source)) {
		platform_log("[DESIGN] unknown design source %u\n", source);
		return false;
	}

	const int slot = design_source_slot(source);
	if (slot > DESIGN_STORE_ACTIVE_SLOT &&
	    !design_store_exists((uint8_t)slot)) {
		platform_log("[DESIGN] slot %d holds no design\n", slot);
		return false;
	}

	if (!loom_idle()) {
		platform_log("[DESIGN] source switch dropped: machine is moving\n");
		return false;
	}

	if (!service_settings_set_design_source(source)) {
		platform_log("[DESIGN] design source save failed\n");
		return false;
	}

	design_source_load(source);
	if (!decompress_pattern()) {
		design_load_default();
		decompress_pattern();
	}

	coil_release_active();
	display_box_number(-1);
	current_pick_index = 0;
	picks_woven = 0;
	virtual_crank_angle = 0;
	pick_incremented_flag = true;
	last_switch_state = sensor_encoder_is_high();
	last_degree_ms = platform_millis();
	mark_run_state_dirty();
	update_outputs(current_pick_index);
	platform_log("[DESIGN] design source = %u\n", source);
	return true;
}

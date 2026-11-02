#include "../../../include/features/connectivity/ota.h"
#include "../../../include/feature_macros.h"

#if defined(ARDUINO_ARCH_ESP32) && DROPBOX_FEATURE_OTA

#include <esp_ota_ops.h>

extern "C" bool ota_confirm_boot(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running)
        return false;

    esp_ota_img_states_t state;
    esp_err_t result = esp_ota_get_state_partition(running, &state);
    if (result == ESP_ERR_NOT_FOUND)
        return true;
    if (result != ESP_OK)
        return false;
    if (state != ESP_OTA_IMG_PENDING_VERIFY)
        return true;

    return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK;
}

extern "C" bool ota_booted_from_update(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running)
        return false;

    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(running, &state) == ESP_OK &&
           state == ESP_OTA_IMG_PENDING_VERIFY;
}

#else

extern "C" bool ota_confirm_boot(void)
{
    return true;
}

extern "C" bool ota_booted_from_update(void)
{
    return false;
}

#endif
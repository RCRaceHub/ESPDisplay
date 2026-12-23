#pragma once
#include <cstddef>
#include <cstdint>

// The parts of the ESP32's update functions that src/card_update.cpp uses. test_update.cpp has the pretend flash.
struct esp_partition_t {
  uint32_t size;
  const char* label;
};
typedef int esp_err_t;
typedef uint32_t esp_ota_handle_t;
constexpr esp_err_t ESP_OK = 0, ESP_FAIL = -1;
constexpr size_t OTA_WITH_SEQUENTIAL_WRITES = 0xfffffffe;

const esp_partition_t* esp_ota_get_running_partition();
const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*);
esp_err_t esp_ota_begin(const esp_partition_t*, size_t, esp_ota_handle_t*);
esp_err_t esp_ota_write(esp_ota_handle_t, const void*, size_t);
esp_err_t esp_ota_end(esp_ota_handle_t);
esp_err_t esp_ota_abort(esp_ota_handle_t);
esp_err_t esp_ota_set_boot_partition(const esp_partition_t*);
esp_err_t esp_ota_mark_app_valid_cancel_rollback();

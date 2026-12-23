// Limits the memory that a burst of WiFi packets can take, on any network the display joins.
//
// Each packet waiting to be dealt with holds about 1.7 KB, and Arduino allows 32 of them. A busy network can send that
// many at once, such as when many devices announce their names, and on the board that left under 5 KB free. It has no
// setting for this, so platformio.ini has the linker send its call to esp_wifi_init here.
#include <esp_wifi.h>

// More than the 4 packets a web page can have on the way, and the 6 that WiFi sends as one block. Past that they are
// dropped, and anything that matters is sent again.
static constexpr int kMostPackets = 8;

extern "C" esp_err_t __real_esp_wifi_init(const wifi_init_config_t* config);

extern "C" esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* config) {
  wifi_init_config_t limited = *config;
  limited.dynamic_rx_buf_num = kMostPackets;
  return __real_esp_wifi_init(&limited);
}

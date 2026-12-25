#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "esp_heap_caps.h"

void delay(uint32_t ms);
uint32_t millis();

struct String : std::string {
  using std::string::string;
  String(const std::string& s) : std::string(s) {}
  bool isEmpty() const { return empty(); }
  bool startsWith(const char* s) const { return rfind(s, 0) == 0; }
  long toInt() const { return atol(c_str()); }
};

void configTzTime(const char* zone, const char* server1, const char* server2 = nullptr, const char* server3 = nullptr);
#define RTC_NOINIT_ATTR

#define OUTPUT 3
#define LOW 0
#define HIGH 1
inline void pinMode(int, int) {}
void digitalWrite(int pin, int level);

struct Restart {};
struct FakeEsp {
  uint32_t getFreeHeap() { return 100000; }
  uint32_t getMinFreeHeap() { return 50000; }
  uint32_t getMaxAllocHeap() { return 40000; }
  [[noreturn]] void restart() { throw Restart(); }
};
extern FakeEsp ESP;

#define log_w(...) (void)0
#define log_e(...) (void)0

struct FakeSerial {
  void begin(int) {}
  void printf(const char*, ...) {}
};
inline FakeSerial Serial;

class Stream {
 public:
  virtual ~Stream() = default;
  virtual size_t write(uint8_t c) = 0;
  virtual size_t write(const uint8_t* data, size_t n) = 0;
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
};

// The board's tasks. test_feed.cpp runs the one there is.
#define pdMS_TO_TICKS(ms) (ms)
void vTaskDelay(uint32_t ticks);
int xTaskCreatePinnedToCore(void (*task)(void*), const char* name, uint32_t stack, void* argument, int priority, void* handle, int core);

#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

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
  [[noreturn]] void restart() { throw Restart(); }
};
extern FakeEsp ESP;

#define log_w(...) (void)0

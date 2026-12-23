#pragma once
#include <cstddef>
#include <cstdint>

void delay(uint32_t ms);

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

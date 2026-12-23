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
  uint32_t largest = 100000;
  uint32_t getMaxAllocHeap() const { return largest; }
  [[noreturn]] void restart() { throw Restart(); }
};
extern FakeEsp ESP;

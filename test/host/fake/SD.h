#pragma once
#include "FS.h"
#include "SPI.h"

struct FakeSd : fs::FS {
  bool fat32 = true;
  bool pulledOut = false;  // while being mounted
  int mounts = 0, unmounts = 0;

  bool begin(uint8_t, FakeSpi&, uint32_t, const char*, uint8_t);
  void end() { unmounts++; }
};
extern FakeSd SD;

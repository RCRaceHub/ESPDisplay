#include "card.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <mutex>

#ifndef CARD_ROOT
#define CARD_ROOT "/sd"  // the tests use a folder on the PC
#endif

namespace {

constexpr uint32_t kSpeed = 20000000;
constexpr int kMaxFiles = 1;             // each one takes over 4 KB from the moment the card is mounted
constexpr size_t kMemoryNeeded = 12288;  // in one piece, with some to spare

card::Pins pins;
std::recursive_timed_mutex lock;  // held by whoever has the card mounted
int users = 0;                    // guarded by lock; more than one when the same task mounts it again

// Asks a card to reset, which any answers at once. SD.begin() finds out too, but takes about a second without one.
// Never while mounted: the card would have to be set up again.
bool answers() {
  static const uint8_t kReset[] = {0x40, 0, 0, 0, 0, 0x95};
  bool found = false;
  SPI.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
  for (int tries = 0; tries < 5 && !found; tries++) {
    if (tries > 0) delay(2);
    digitalWrite(pins.cs, HIGH);
    for (int i = 0; i < 10; i++) SPI.transfer(0xFF);  // it needs 74 clocks to wake up
    digitalWrite(pins.cs, LOW);
    for (uint8_t b : kReset) SPI.transfer(b);
    for (int i = 0; i < 9 && !found; i++) found = SPI.transfer(0xFF) == 0x01;
    digitalWrite(pins.cs, HIGH);
    SPI.transfer(0xFF);  // so that it lets go of the wire
  }
  SPI.endTransaction();
  return found;
}

// With the lock held.
card::State mountLocked() {
  if (users > 0) return card::State::Ready;
  if (!answers()) return card::State::Missing;
  // Checked here because SD.begin() doesn't say why it failed.
  if (ESP.getMaxAllocHeap() < kMemoryNeeded) return card::State::Busy;
  return SD.begin(pins.cs, SPI, kSpeed, CARD_ROOT, kMaxFiles) ? card::State::Ready : card::State::Unreadable;
}

// Keeps the lock only when the answer is Ready.
card::State mount() {
  if (!lock.try_lock_for(std::chrono::seconds(1))) return card::State::Busy;
  card::State state = mountLocked();
  if (state == card::State::Ready) users++;
  else lock.unlock();
  return state;
}

// File's own write() and close() don't report what the card said, so these use the C library.
bool put(const std::string& path, const char* mode, const std::string& text) {
  FILE* f = fopen((CARD_ROOT + path).c_str(), mode);
  if (!f) return false;
  bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
  ok = fflush(f) == 0 && ok;
  ok = fsync(fileno(f)) == 0 && ok;
  return fclose(f) == 0 && ok;
}

void makeFolders(const std::string& path) {
  for (size_t at = path.find('/', 1); at != std::string::npos; at = path.find('/', at + 1))
    mkdir((CARD_ROOT + path.substr(0, at)).c_str(), 0777);
}

}  // namespace

namespace card {

void begin(const Pins& p) {
  pins = p;
  pinMode(pins.cs, OUTPUT);
  digitalWrite(pins.cs, HIGH);
  SPI.begin(pins.sck, pins.miso, pins.mosi, -1);
}

bool present() {
  if (!lock.try_lock()) return true;  // another task is using it
  bool found = users > 0 || answers();
  lock.unlock();
  return found;
}

const char* problem(State s) {
  switch (s) {
    case State::Ready: return "";
    case State::Missing: return "No memory card";
    case State::Unreadable: return "Can't read the card. Is it FAT32?";
    case State::Busy: return "Busy. Try again in a moment";
  }
  return "";
}

Mounted::Mounted() : state(mount()) {}

Mounted::~Mounted() {
  if (state != State::Ready) return;
  if (--users == 0) SD.end();
  lock.unlock();
}

fs::FS& Mounted::files() { return SD; }

bool Mounted::append(const std::string& path, const std::string& text, const std::string& header) {
  if (state != State::Ready) return false;
  makeFolders(path);
  struct stat s;
  bool isNew = stat((CARD_ROOT + path).c_str(), &s) != 0 || s.st_size == 0;
  return put(path, "a", isNew ? header + text : text);
}

bool Mounted::replace(const std::string& path, const std::string& text) {
  if (state != State::Ready) return false;
  makeFolders(path);
  const std::string part = path + ".new", from = CARD_ROOT + part, to = CARD_ROOT + path;
  if (!put(part, "w", text)) {
    remove(from.c_str());
    return false;
  }
  remove(to.c_str());  // a FAT card won't rename over another file
  return rename(from.c_str(), to.c_str()) == 0;
}

}  // namespace card

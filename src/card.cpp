#include "card.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <mutex>

#ifndef CARD_ROOT
#define CARD_ROOT "/sd"  // the tests use a folder on the PC
#endif

namespace {

constexpr uint32_t kSpeed = 20000000;
constexpr int kMaxFiles = 1;             // each one takes over 4 KB from the moment the card is mounted
constexpr size_t kMemoryNeeded = 12 * 1024;  // in one piece; it takes 10.4 KB
constexpr size_t kMemoryLeft = 16 * 1024;    // for everything else, such as a secure connection being opened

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

// ESP.getMaxAllocHeap() isn't used, as it counts memory that can only hold code.
bool enoughMemory() {
  constexpr uint32_t kUsable = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
  return heap_caps_get_largest_free_block(kUsable) >= kMemoryNeeded &&
         heap_caps_get_free_size(kUsable) >= kMemoryNeeded + kMemoryLeft;
}

// With the lock held.
card::State mountLocked() {
  if (users > 0) return card::State::Ready;
  if (!answers()) return card::State::Missing;
  if (!enoughMemory()) return card::State::Busy;
  if (SD.begin(pins.cs, SPI, kSpeed, CARD_ROOT, kMaxFiles)) return card::State::Ready;
  // It doesn't say why. The card may have been pulled out just then, or another task taken the memory.
  if (!answers()) return card::State::Missing;
  return enoughMemory() ? card::State::Unreadable : card::State::Busy;
}

// Keeps the lock only when the answer is Ready.
card::State mount(uint32_t waitMs) {
  if (!lock.try_lock_for(std::chrono::milliseconds(waitMs))) return card::State::Busy;
  card::State state = mountLocked();
  if (state == card::State::Ready) users++;
  else lock.unlock();
  return state;
}

// File's own write() and close() don't report what the card said, so these use the C library.
bool finishWriting(FILE* f) {
  bool ok = fflush(f) == 0;
  ok = fsync(fileno(f)) == 0 && ok;
  return fclose(f) == 0 && ok;
}

bool put(const std::string& file, const char* mode, const std::string& text) {
  FILE* f = fopen(file.c_str(), mode);
  if (!f) return false;
  bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
  return finishWriting(f) && ok;
}

// Tidies up after a replacement that was cut short: the old file goes back if the new one isn't in place yet, and goes
// if it is, or it would come back when the new one is deleted.
void recover(const std::string& file) {
  const std::string old = file + ".old";
  struct stat s;
  if (stat(file.c_str(), &s) == 0) remove(old.c_str());
  else if (errno == ENOENT) rename(old.c_str(), file.c_str());
}

// Moves a finished file into place. A FAT card won't rename over another file.
bool swapIn(const std::string& part, const std::string& file) {
  const std::string old = file + ".old";
  struct stat s;
  if (stat(file.c_str(), &s) == 0) {
    remove(old.c_str());
    if (rename(file.c_str(), old.c_str()) != 0) return false;
  }
  if (rename(part.c_str(), file.c_str()) != 0) {
    recover(file);
    return false;
  }
  remove(old.c_str());
  return true;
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

Mounted::Mounted(uint32_t waitMs) : state(mount(waitMs)) {}

Mounted::~Mounted() {
  if (state != State::Ready) return;
  if (--users == 0) SD.end();
  lock.unlock();
}

fs::FS& Mounted::files() { return SD; }

bool Mounted::append(const std::string& path, const std::string& text, const std::string& header) {
  if (state != State::Ready) return false;
  makeFolders(path);
  const std::string file = CARD_ROOT + path;
  struct stat s;
  long before = 0;
  if (stat(file.c_str(), &s) == 0) before = s.st_size;
  else if (errno != ENOENT) return false;
  if (put(file, "a", before == 0 ? header + text : text)) return true;
  // So that trying again doesn't leave half a line.
  if (truncate(file.c_str(), before) != 0) log_w("Part of a line may be left in %s", file.c_str());
  return false;
}

bool Mounted::replace(const std::string& path, const std::string& text) {
  Replacement r(*this, path);
  return r.add(text.data(), text.size()) && r.finish();
}

long Mounted::size(const std::string& path) {
  if (state != State::Ready) return -1;
  const std::string file = CARD_ROOT + path;
  recover(file);
  struct stat s;
  return stat(file.c_str(), &s) == 0 ? (long)s.st_size : -1;
}

bool Mounted::remove(const std::string& path) {
  if (state != State::Ready) return false;
  const std::string file = CARD_ROOT + path;
  // The older one goes first, or it would come back in its place.
  for (const char* end : {".old", ".new", ""})
    if (::remove((file + end).c_str()) != 0 && errno != ENOENT) return false;
  return true;
}

bool Mounted::read(const std::string& path, std::string& text, size_t most) {
  if (state != State::Ready) return false;
  const std::string file = CARD_ROOT + path;
  recover(file);
  struct stat s;
  if (stat(file.c_str(), &s) != 0 || (size_t)s.st_size > most) return false;
  FILE* f = fopen(file.c_str(), "r");
  if (!f) return false;
  text.resize(s.st_size);
  bool ok = fread(&text[0], 1, text.size(), f) == text.size();
  fclose(f);
  return ok;
}

Replacement::Replacement(Mounted& sd, const std::string& path) : file_(CARD_ROOT + path), part_(file_ + ".new") {
  if (!sd) return;
  makeFolders(path);
  recover(file_);
  f_ = fopen(part_.c_str(), "w");
  ok_ = f_;
}

Replacement::~Replacement() {
  if (!f_) return;
  fclose(f_);
  ::remove(part_.c_str());
}

bool Replacement::add(const void* data, size_t n) { return ok_ = ok_ && fwrite(data, 1, n, f_) == n; }

bool Replacement::finish(const std::function<bool(FILE*)>& good) {
  if (!f_) return false;
  bool ok = finishWriting(f_) && ok_;
  f_ = nullptr;
  if (ok && good) {
    FILE* written = fopen(part_.c_str(), "r");
    ok = written && good(written);
    if (written) fclose(written);
  }
  if (ok && swapIn(part_, file_)) return true;
  ::remove(part_.c_str());
  return false;
}

}  // namespace card

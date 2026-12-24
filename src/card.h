#pragma once
#include <FS.h>

#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>

// The microSD card. Everything works without one, and it can be put in or taken out at any time.
//
// It is mounted only while it's used, as that takes over 10 KB of memory, and an open File another 4 KB. Only one
// file can be open at a time. Any task can use it, one after the other.
//
//   card::Mounted sd;
//   if (!sd) return show(card::problem(sd.state));
//   File f = sd.files().open("/logo.jpg");
namespace card {

enum class State {
  Ready,
  Missing,
  Unreadable,  // damaged, or not FAT32: larger cards are sold as exFAT
  Busy,        // another task has it, or memory is short for now; keep what was to be written and try again later
};

struct Pins {
  int sck, miso, mosi, cs;
};
void begin(const Pins& pins);  // doesn't look for a card

// Whether a card is in, in a few milliseconds. It may still be unreadable.
bool present();

const char* problem(State s);  // for the screen; empty when Ready

// Mounts the card for as long as this exists. Close every File before it goes. Without a card it takes a few
// milliseconds. A faulty card, or one pulled out while in use, can take several seconds, so don't try one that was
// Unreadable again and again.
class Mounted {
 public:
  // `waitMs` is how long to wait for another task to finish with the card.
  explicit Mounted(uint32_t waitMs = 1000);
  ~Mounted();
  Mounted(const Mounted&) = delete;
  Mounted& operator=(const Mounted&) = delete;

  explicit operator bool() const { return state == State::Ready; }
  fs::FS& files();

  // Its size, or -1 when there is none.
  long size(const std::string& path);
  // True when it is gone, or never was there.
  bool remove(const std::string& path);

  // A small file as replace() left it, up to `most` bytes. False when there is none or it's larger.
  bool read(const std::string& path, std::string& text, size_t most);

  // These two make missing folders, and are true only when the card has confirmed all of it was written. No other
  // file may be open.
  // Adds to the end. `header` goes first in a new file. When it fails it takes back any part that was written, if the
  // card still answers.
  bool append(const std::string& path, const std::string& text, const std::string& header = "");
  // Replaces the whole file. If it fails or the power goes, read() still finds the old one or the new one.
  bool replace(const std::string& path, const std::string& text);

  const State state;
};

// Replaces a whole file with one that comes in pieces, as Mounted::replace() does. Close every other file first. The
// old one stays until finish() is true.
class Replacement {
 public:
  Replacement(Mounted& sd, const std::string& path);
  ~Replacement();
  Replacement(const Replacement&) = delete;
  Replacement& operator=(const Replacement&) = delete;

  // False once a piece could not be written.
  bool add(const void* data, size_t n);
  // `good` can read what was written, and refuse it.
  bool finish(const std::function<bool(FILE*)>& good = {});

 private:
  const std::string file_, part_;
  FILE* f_ = nullptr;
  bool ok_ = false;
};

}  // namespace card

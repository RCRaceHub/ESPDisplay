#pragma once
#include <FS.h>

#include <string>

// The microSD card. Everything works without one, and it can be put in or taken out at any time.
//
// It is mounted only while it's used, as that takes about 9 KB of memory. Only one file can be open at a time.
// Any task can use it: one waits up to a second for another to finish.
//
//   card::Mounted sd;
//   if (!sd) return show(card::problem(sd.state));
//   File f = sd.files().open("/logo.jpg");
namespace card {

enum class State {
  Ready,
  Missing,
  Unreadable,  // damaged, or not FAT32: larger cards are sold as exFAT
  Busy,        // another task has it, or memory is short for now; try again later
};

struct Pins {
  int sck, miso, mosi, cs;
};
void begin(const Pins& pins);  // doesn't look for a card

// Whether a card is in, in a few milliseconds. It may still be unreadable.
bool present();

const char* problem(State s);  // for the screen; empty when Ready

// Mounts the card for as long as this exists. Close every File before it goes. Without a card it takes a few
// milliseconds, and with one about 100. One pulled out while in use can hold up the screen for a few seconds.
class Mounted {
 public:
  Mounted();
  ~Mounted();
  Mounted(const Mounted&) = delete;
  Mounted& operator=(const Mounted&) = delete;

  explicit operator bool() const { return state == State::Ready; }
  fs::FS& files();

  // These two make missing folders, and are true only when the card has confirmed all of it was written. No other
  // file may be open.
  // Adds to the end. `header` goes first in a new file.
  bool append(const std::string& path, const std::string& text, const std::string& header = "");
  // Replaces the whole file. The old one stays if it fails half way, unless the power goes in the last moment.
  bool replace(const std::string& path, const std::string& text);

  const State state;
};

}  // namespace card

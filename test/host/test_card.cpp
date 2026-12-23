// Runs src/card.cpp against a pretend card. Run with: make test
#include "card.h"

#include <SD.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("test_card.cpp:%d: %s\n", __LINE__, #x); \
    } \
  } while (0)

using card::Mounted;
using card::State;

FakeSpi SPI;
FakeSd SD;
FakeEsp ESP;
static uint32_t waited = 0;
static bool selected = false;
void delay(uint32_t ms) { waited += ms; }
void digitalWrite(int, int level) {
  selected = level == LOW;
  SPI.sent = SPI.answer = 0;
}

uint8_t FakeSpi::transfer(uint8_t out) {
  static const uint8_t reset[] = {0x40, 0, 0, 0, 0, 0x95};
  if (!fitted || !selected) return 0xFF;
  if (answer > 0) return --answer == 0 ? 0x01 : 0xFF;
  sent = out == reset[sent] ? sent + 1 : 0;
  if (sent == 6) {
    sent = 0;
    if (deafTo > 0) deafTo--;
    else answer = 3;
  }
  return 0xFF;
}

bool FakeSd::begin(uint8_t, FakeSpi&, uint32_t, const char*, uint8_t) {
  if (fat32) mounts++;
  return fat32;
}

static const std::filesystem::path root = CARD_ROOT;

static void fit() {
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  SPI = FakeSpi();
  SPI.fitted = true;
  SD = FakeSd();
  ESP = FakeEsp();
}

static std::string content(const char* name) {
  std::ifstream f(root / name);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

static void finding() {
  card::begin({18, 19, 23, 5});
  OK(!card::present());
  {
    Mounted sd;
    OK(!sd && sd.state == State::Missing && SD.mounts == 0);
    OK(!sd.append("/a.txt", "x") && !sd.replace("/a.txt", "x"));
  }
  OK(SD.unmounts == 0);
  OK(waited < 50);  // it mustn't hold up the screen

  fit();
  SPI.deafTo = 2;
  OK(card::present() && SD.mounts == 0);
  SD.fat32 = false;
  OK(Mounted().state == State::Unreadable);
  SD.fat32 = true;
  ESP.largest = 5000;
  OK(Mounted().state == State::Busy);
  ESP.largest = 100000;
  OK(Mounted().state == State::Ready);
  OK(SD.mounts == 1 && SD.unmounts == 1);
  for (State s : {State::Missing, State::Unreadable, State::Busy}) OK(*card::problem(s));
  OK(!*card::problem(State::Ready));
}

static void sharing() {
  fit();
  auto elsewhere = [](auto what) {
    std::thread(what).join();
  };
  {
    Mounted sd;
    SPI.fitted = false;  // a mounted card must not be asked to reset
    OK(card::present());
    {
      Mounted again;
      OK(again && SD.mounts == 1);
    }
    OK(SD.unmounts == 0);  // still in use
    elsewhere([] { OK(Mounted().state == State::Busy && card::present()); });
  }
  OK(SD.unmounts == 1);
  elsewhere([] { OK(Mounted().state == State::Missing); });
  SPI.fitted = true;
  elsewhere([] { OK(Mounted().state == State::Ready); });  // a failure doesn't keep the lock
}

static void writing() {
  fit();
  Mounted sd;
  OK(sd.append("/logs/2026/a.csv", "1\n", "name\n"));
  OK(sd.append("/logs/2026/a.csv", "2\n", "name\n"));
  OK(content("logs/2026/a.csv") == "name\n1\n2\n");
  OK(sd.replace("/a.json", "a long first one") && sd.replace("/a.json", "short"));
  OK(content("a.json") == "short");
  OK(!std::filesystem::exists(root / "a.json.new"));

  // A file it can't write leaves the old one. A folder in its place stands in for a full card.
  std::filesystem::create_directories(root / "a.json.new");
  OK(!sd.replace("/a.json", "new"));
  OK(content("a.json") == "short");
  OK(!sd.append("/logs", "x"));
}

int main() {
  finding();
  sharing();
  writing();
  std::filesystem::remove_all(root);
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}

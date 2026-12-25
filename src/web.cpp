#include "web.h"

#include <ArduinoJson.h>
#include <WebServer.h>
#include <uri/UriBraces.h>

#include <algorithm>
#include <new>

#include "card.h"
#include "feed.h"
#include "page_gz.h"  // made by tools/settings_page.py from page.html
#include "pictures.h"
#include "race_log.h"
#include "timekeeping.h"

namespace {
WebServer server(80);
const Config* config;
std::function<bool(const Config&)> save;
std::function<void()> picturesChanged;

constexpr const char* kNoMemory = "Busy: the display is short of memory. Try again in a moment";
constexpr uint32_t kLongestMs = 20000;  // for a file to arrive or go out, as the screen and touch wait for it
constexpr size_t kMostSettings = 16 * 1024;

// Running out of memory in one of these would restart the display, in the middle of a race too.
std::function<void()> guarded(void (*handler)()) {
  return [handler] {
    try {
      handler();
    } catch (const std::bad_alloc&) {
      log_e("Out of memory for the settings page");
      server.send(503, "text/plain", kNoMemory);
    }
  };
}

void sendPage() {
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html; charset=utf-8", (const char*)kPage, sizeof kPage);
}

void sendConfig() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", configToJson(*config, false).c_str());
}

// What to answer a request without the right PIN, if there is one. Null when it has it.
const char* pinProblem() {
  static uint32_t wrongAt = 0;
  static bool wrong = false;
  const std::string& pin = config->display.pin;
  if (pin.empty()) return nullptr;
  String given = server.header("X-Pin");
  if (given.isEmpty()) return "Type the PIN, then try again";
  // One try every 2 seconds, so that going through all of them takes hours.
  if (wrong && millis() - wrongAt < 2000) return "Wait a moment, then try the PIN again";
  wrong = pin != given.c_str();
  wrongAt = millis();
  return wrong ? "That PIN is wrong" : nullptr;
}

// Answers a request without the right PIN.
bool allowed() {
  const char* problem = pinProblem();
  if (problem) server.send(401, "text/plain", problem);
  return !problem;
}

// Another website open in the same browser can't send this content type here without permission.
bool sentJson() {
  if (server.header("Content-Type").startsWith("application/json")) return true;
  server.send(415, "text/plain", "Send JSON");
  return false;
}

// The page sends its phone's time each time it opens, for a display that can't reach the time servers. Needs no PIN, as
// it is only used while the display has no time.
void putTime() {
  if (!sentJson()) return;
  JsonDocument sent;
  if (deserializeJson(sent, server.arg("plain").c_str())) {
    server.send(400, "text/plain", "That isn't a time");
    return;
  }
  timekeeping::offer(sent["time"] | 0LL, timekeeping::From::Phone);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", timekeeping::state().c_str());
}

void putConfig() {
  if (!sentJson() || !allowed()) return;
  Config c;
  bool leftOut = false;
  {
    const String sent = server.arg("plain");  // a copy, which saving needs the room of
    if (sent.length() > kMostSettings) return server.send(413, "text/plain", "Those settings are too long");
    if (!configFromJson(sent.c_str(), *config, c, &leftOut)) return server.send(400, "text/plain", "That isn't a settings file");
  }
  if (leftOut) {
    server.send(400, "text/plain", ("The display holds up to " + std::to_string(kMostSaved) + " profiles and " + std::to_string(kMostSaved) + " networks").c_str());
  } else if (!save(c)) {
    server.send(500, "text/plain", "Could not save the settings");
  } else {
    sendConfig();
  }
}

void findDrivers() {
  server.sendHeader("Cache-Control", "no-store");
  if (server.arg("name").length() == 0 || server.arg("name").length() > 60) {
    server.send(400, "text/plain", "Type your name first");
    return;
  }
  server.send(200, "application/json",
              feed::findDrivers(server.arg("name").c_str(), server.arg("venue").toInt(), server.arg("meeting").toInt()).c_str());
}

void findClubs() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", feed::findClubs().c_str());
}

void raceLog() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", card::present() ? feed::raceLog().c_str() : "Put a memory card in the display to log your races");
}

// The file itself. If it stops halfway, the browser can tell from the length it was given.
void sendRaceLog() {
  server.sendHeader("Cache-Control", "no-store");
  card::Mounted sd;
  if (!sd) return server.send(503, "text/plain", card::problem(sd.state));
  // Not sd.size(), which tidies up after a replacement: a log renamed to race-log.csv.old would be lost.
  if (!sd.files().exists(kRaceLogFile)) return server.send(404, "text/plain", "There are no races in the log yet");
  File f = sd.files().open(kRaceLogFile, "r");
  if (!f) return server.send(503, "text/plain", "Can't read the race log on the card");
  const size_t size = f.size();
  server.sendHeader("Content-Disposition", "attachment; filename=\"race-log.csv\"");
  server.setContentLength(size);
  server.send(200, "text/csv; charset=utf-8", "");
  const uint32_t since = millis();
  uint8_t piece[1024];
  for (size_t left = size; left > 0 && millis() - since < kLongestMs;) {
    const size_t n = f.read(piece, std::min(left, sizeof piece));
    if (n == 0 || n > sizeof piece || server.client().write(piece, n) != n) break;
    left -= n;
  }
  f.close();
}

void listPictures() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", pictures::list().c_str());
}

// The picture in the address, or empty after answering that there is no such one.
std::string pictureName() {
  std::string name = server.pathArg(0).c_str();
  if (pictures::known(name)) return name;
  server.send(404, "text/plain", "No such picture");
  return "";
}

void sendPicture() {
  const std::string name = pictureName();
  if (name.empty()) return;
  server.sendHeader("Cache-Control", "no-store");
  const std::string problem = pictures::read(name, [](File& f) { server.streamFile(f, "image/jpeg"); });
  if (!problem.empty()) server.send(503, "text/plain", problem.c_str());
}

// Why the picture that is arriving isn't wanted. It has to arrive all the same before the answer can go out.
struct Refusal {
  int code;
  const char* text;
};
constexpr Refusal kNotRaw = {415, "Send a JPG"};  // also for a form, which receivePicture() doesn't get
Refusal refusal = kNotRaw;
uint32_t arrivingSince = 0;

// Called for each piece, by receivePicture(). The server has not read the address's arguments yet, only its path and the headers.
void receivePiece() {
  const HTTPRaw& raw = server.raw();
  if (raw.status == RAW_START) {
    const int size = server.clientContentLength();
    arrivingSince = millis();
    refusal = {0, nullptr};
    if (!pictures::known(server.pathArg(0).c_str())) refusal = {404, "No such picture"};
    else if (!server.header("Content-Type").startsWith("image/jpeg")) refusal = kNotRaw;
    else if (const char* problem = pinProblem()) refusal = {401, problem};
    else if (size <= 0) refusal = {400, "The picture didn't arrive"};
    if (size < 0 || size > (int)pictures::kLargest) {
      refusal = {413, "That picture is too large"};
      server.client().stop();  // it would take too long to arrive
    }
    if (!refusal.text) pictures::start(server.pathArg(0).c_str(), size);
  } else if (raw.status == RAW_ABORTED) {  // nobody is left to answer
    pictures::cancel();
    refusal = kNotRaw;
  } else if (raw.status == RAW_WRITE && millis() - arrivingSince > kLongestMs) {
    pictures::cancel();
    refusal = {408, "The WiFi is too slow"};
    server.client().stop();
  } else if (refusal.text) {
    return;
  } else if (raw.status == RAW_WRITE) {
    pictures::add(raw.buf, raw.currentSize);
  }
}

void receivePicture() {
  try {
    receivePiece();
  } catch (const std::bad_alloc&) {
    pictures::cancel();
    refusal = {503, kNoMemory};
  }
}

void putPicture() {
  const Refusal r = refusal;
  refusal = kNotRaw;
  if (r.text) {
    server.send(r.code, "text/plain", r.text);
    return;
  }
  const std::string problem = pictures::finish();
  if (problem.empty()) picturesChanged();
  server.send(problem.empty() ? 200 : 500, "text/plain", problem.c_str());
}

void deletePicture() {
  const std::string name = pictureName();
  if (name.empty() || !allowed()) return;
  const std::string problem = pictures::remove(name);
  picturesChanged();  // even then, as part of it may be gone
  server.send(problem.empty() ? 200 : 500, "text/plain", problem.c_str());
}
}  // namespace

namespace web {

void begin(const Config& current, std::function<bool(const Config&)> onSave, std::function<void()> onPictures) {
  config = &current;
  save = onSave;
  picturesChanged = onPictures;
  static const char* headers[] = {"Content-Type", "X-Pin"};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_GET, guarded(sendPage));
  server.on("/api/config", HTTP_GET, guarded(sendConfig));
  server.on("/api/config", HTTP_PUT, guarded(putConfig));
  server.on("/api/time", HTTP_PUT, guarded(putTime));
  server.on("/api/clubs", HTTP_GET, guarded(findClubs));
  server.on("/api/race-log", HTTP_GET, guarded(raceLog));
  server.on("/api/race-log.csv", HTTP_GET, guarded(sendRaceLog));
  server.on("/api/drivers", HTTP_GET, guarded(findDrivers));
  server.on("/api/pictures", HTTP_GET, guarded(listPictures));
  const UriBraces picture("/api/pictures/{}");
  server.on(picture, HTTP_GET, guarded(sendPicture));
  server.on(picture, HTTP_PUT, guarded(putPicture), receivePicture);
  server.on(picture, HTTP_DELETE, guarded(deletePicture));
  server.onNotFound([] { server.send(404, "text/plain", "Not found"); });
  server.begin();
}

void handle() { server.handleClient(); }

}  // namespace web

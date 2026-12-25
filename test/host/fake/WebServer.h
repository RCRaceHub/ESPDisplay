#pragma once
#include <algorithm>
#include <cstring>
#include <functional>
#include <map>
#include <string>

#include "Arduino.h"
#include "FS.h"
#include "uri/UriBraces.h"

enum HTTPMethod { HTTP_GET, HTTP_PUT, HTTP_DELETE, HTTP_POST };
enum HTTPRawStatus { RAW_START, RAW_WRITE, RAW_END, RAW_ABORTED };
struct HTTPRaw {
  HTTPRawStatus status;
  size_t totalSize, currentSize;
  uint8_t buf[1436];
};

// Calls the device's handlers in the order that Arduino's WebServer does for a body that isn't a form.
class WebServer {
 public:
  using Handler = std::function<void()>;
  struct Client {
    bool stopped = false;
    void stop() { stopped = true; }
    // Takes `room` bytes, and then the phone is gone.
    size_t write(const uint8_t* data, size_t n) {
      if (pause) pause();
      n = std::min(n, room - std::min(room, written.size()));
      written.append((const char*)data, n);
      return n;
    }
    std::string written;
    size_t room = SIZE_MAX;
    std::function<void()> pause;  // before each piece
  };
  struct Answer {
    int code = 0;  // 0 when there was none
    std::string text;
  };

  explicit WebServer(int) { last = this; }
  static WebServer* last;

  void on(const char* uri, HTTPMethod m, Handler f) { handlers_[{uri, m}] = {f, {}}; }
  void on(const UriBraces& uri, HTTPMethod m, Handler f, Handler body = {}) { handlers_[{uri.uri, m}] = {f, body}; }
  void onNotFound(Handler) {}
  void collectHeaders(const char**, size_t) {}
  void begin() {}
  void handleClient() {}
  void sendHeader(const char* name, const char* value) { sent[name] = value; }
  std::map<std::string, std::string> sent;
  void send(int code, const char*, const char* text) { answer_ = {code, text}; }
  void setContentLength(size_t n) { promised = n; }
  size_t promised = 0;
  void send_P(int code, const char*, const char* data, size_t size) { answer_ = {code, std::string(data, size)}; }
  void streamFile(fs::File& f, const char*) { answer_ = {200, std::string(f.size(), 'x')}; }
  String header(const char* name) { return headers_[name]; }
  String arg(const char* name) { return strcmp(name, "plain") == 0 ? body_ : String(); }
  String pathArg(int) { return name_; }
  int clientContentLength() { return length_; }
  Client& client() { return client_; }
  HTTPRaw& raw() { return raw_; }

  Answer request(HTTPMethod m, const char* uri, std::map<std::string, String> headers, const std::string& body) {
    headers_ = std::move(headers);
    body_ = body;
    answer_ = {};
    handlers_.at({uri, m}).first();
    return answer_;
  }

  // `length` is what the request says, and `body` what comes. `pause` runs before each piece.
  Answer picture(HTTPMethod m, const std::string& name, std::map<std::string, String> headers = {}, const std::string& body = "",
                 int length = -2, bool form = false, const std::function<void()>& pause = {}) {
    headers_ = std::move(headers);
    name_ = name;
    length_ = length == -2 ? body.size() : length;
    answer_ = {};
    client_ = {};
    auto& [handler, receive] = handlers_.at({"/api/pictures/{}", m});
    if (receive && !form) {
      raw_ = {};
      raw_.status = RAW_START;
      receive();
      raw_.status = RAW_WRITE;
      while (raw_.totalSize < (size_t)length_) {
        if (pause) pause();
        const size_t n = client_.stopped ? 0 : std::min({sizeof(raw_.buf), body.size() - raw_.totalSize, (size_t)length_ - raw_.totalSize});
        memcpy(raw_.buf, body.data() + raw_.totalSize, n);
        raw_.currentSize = n;
        raw_.totalSize += n;
        if (n == 0) raw_.status = RAW_ABORTED;
        receive();
        if (n == 0) return {};
      }
      raw_.status = RAW_END;
      receive();
    }
    handler();
    return answer_;
  }

 private:
  std::map<std::pair<std::string, HTTPMethod>, std::pair<Handler, Handler>> handlers_;
  std::map<std::string, String> headers_;
  String name_, body_;
  int length_ = 0;
  Client client_;
  HTTPRaw raw_ = {};
  Answer answer_;
};

#pragma once
#include <functional>
#include <string>

#include "NetworkClientSecure.h"
#include "WiFi.h"

#define HTTP_CODE_OK 200

// Gives the pages that the test has, in pieces.
struct HTTPClient {
  static std::function<int(const std::string& url, std::string& body)> web;

  void setReuse(bool) {}
  void setConnectTimeout(int) {}
  void setTimeout(int) {}
  void setUserAgent(const char*) {}
  void collectHeaders(const char**, size_t) {}
  bool begin(NetworkClient&, const char* url) { return url_ = url, true; }
  int GET() { return web(url_, body_); }
  int writeToStream(Stream* to) {
    for (size_t at = 0; at < body_.size(); at += 1000) to->write((const uint8_t*)body_.data() + at, std::min<size_t>(1000, body_.size() - at));
    return body_.size();
  }
  String header(const char*) { return "Sun, 13 Dec 2026 12:00:00 GMT"; }
  void end() {}

 private:
  std::string url_, body_;
};

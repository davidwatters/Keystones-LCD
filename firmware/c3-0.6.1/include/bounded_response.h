#pragma once
#include <Arduino.h>
#include <HTTPClient.h>

class BoundedResponse : public Stream {
public:
  explicit BoundedResponse(size_t maxBytes) : limit(maxBytes), started(millis()) {}
  String data;
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* buf, size_t size) override {
    if (size > limit - data.length() || millis() - started > 3500UL) return 0;
    return data.concat(reinterpret_cast<const char*>(buf), size) ? size : 0;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
private:
  size_t limit;
  uint32_t started;
};

inline bool readBoundedResponse(HTTPClient& http, String& output, size_t limit) {
  const int size = http.getSize();
  if (size > 0 && static_cast<size_t>(size) > limit) return false;
  BoundedResponse sink(limit);
  if (size > 0 && !sink.data.reserve(size)) return false;
  int count = http.writeToStream(&sink);
  if (count < 0 || static_cast<size_t>(count) != sink.data.length() ||
      (size >= 0 && count != size)) return false;
  output = std::move(sink.data);
  return output.length() > 0;
}

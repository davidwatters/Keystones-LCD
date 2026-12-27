#pragma once
#include <Arduino.h>
#include <atomic>

enum ButtonEvent : uint8_t { BTN_NONE, BTN_SHORT, BTN_LONG, BTN_DOUBLE };

class EncoderInput {
public:
  void begin();
  void update();
  int getDelta();
  ButtonEvent getButtonEvent();
  unsigned long lastActivityMs() const { return lastActivity.load(); }

private:
  int deltaReady = 0;
  QueueHandle_t buttonEvents = nullptr;
  TaskHandle_t buttonTask = nullptr;
  static void buttonTaskEntry(void* arg);
  void sampleButton();
  void emit(ButtonEvent ev);
  bool btnDown = false;
  bool longSent = false;
  unsigned long downAt = 0;
  unsigned long lastShortAt = 0;
  std::atomic<unsigned long> lastActivity{0};
  bool pendingShort=false, secondPress=false, ignoreHeld=false;
  bool lastBtnRaw = false;
  bool stableBtn = false;
  unsigned long lastBtnChange = 0;
};

extern EncoderInput Encoder;

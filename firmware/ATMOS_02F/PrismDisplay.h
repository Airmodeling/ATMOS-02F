#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <stdio.h>
#include <string.h>
#include "AtmosHud.h"

inline void formatCountdown(char (&text)[8], uint16_t centiseconds) {
  snprintf(text, sizeof(text), "%u.%02u", unsigned(centiseconds / 100),
           unsigned(centiseconds % 100));
}

// Mirror the 240x240 viewport horizontally at every selected rotation.
// Keep the library's viewport offsets, adjusting the 320-row axis when swapped.
class HorizontalMirrorST7789 : public Adafruit_ST7789 {
 public:
  using Adafruit_ST7789::Adafruit_ST7789;

  void setRotation(uint8_t value) override {
    Adafruit_ST7789::setRotation(value);
    static const uint8_t mirroredModes[] = {
        ST77XX_MADCTL_MY,
        ST77XX_MADCTL_MV,
        ST77XX_MADCTL_MX,
        ST77XX_MADCTL_MX | ST77XX_MADCTL_MY | ST77XX_MADCTL_MV};
    if (value & 1) _xstart = 320 - _xstart - width();
    sendCommand(ST77XX_MADCTL, &mirroredModes[value & 3], 1);
  }
};

// ATMOS-02F: the seven-pin TFT connector has no CS signal.
// SCLK=GPIO6, MOSI=GPIO7, DC=GPIO10, RESET=TCA9534 P3.
// GPIO21 drives a P-channel backlight switch: LOW=on, HIGH=off.
// Display-side TO-SW-L/R: TCA9534 P0/P1, active LOW.
enum class DisplayKey { Left, Right, HoldLeft, HoldRight };
class PrismDisplay {
 public:
  void begin(uint32_t now) {
    digitalWrite(BACKLIGHT_PIN, HIGH);
    pinMode(BACKLIGHT_PIN, OUTPUT);
    phase_ = Phase::Waiting;
    startedAt_ = phaseAt_ = now;
    startupPending_ = true;
    resetAttempted_ = false;
    hud.begin(now);
    drawnCountdown_ = frameDrawn_ = false;
    buttonPollAttempted_ = false;
    pendingKey_ = -1;
    blockButtons_ = false;
    for (uint8_t i = 0; i < 2; ++i) {
      buttonRaw_[i] = buttonStable_[i] = false;
      buttonChangedAt_[i] = now;
    }
  }

  void update(uint32_t now, bool countdown, uint8_t shutter, uint16_t remaining, const EnvironmentValues& readings, void (*handleKey)(DisplayKey)) {
    const bool overlay = countdown || shutter > 0;
    if(overlay)startupPending_=false;
    if (phase_ == Phase::Waiting) {
      if ((uint32_t)(now - startedAt_) < 200 ||
          (resetAttempted_ && (uint32_t)(now - phaseAt_) < 1000)) return;
      resetAttempted_ = true;
      phaseAt_ = now;
      if (!startReset()) return;
      // Set the idle clock HIGH while the display is held in reset. This
      // avoids a stray initial clock on the module's permanently selected bus.
      SPI.begin(CLOCK_PIN, -1, MOSI_PIN, -1);
      SPI.setDataMode(SPI_MODE3);
      phase_ = Phase::ResetLow;
      return;
    }
    if (phase_ == Phase::ResetLow) {
      if ((uint32_t)(now - phaseAt_) < 20) return;
      if (!setResetHigh()) {
        phase_ = Phase::Waiting;
        phaseAt_ = now;
        return;
      }
      phase_ = Phase::ResetWait;
      phaseAt_ = now;
      return;
    }
    if (phase_ == Phase::ResetWait) {
      if ((uint32_t)(now - phaseAt_) < 150) return;
      // RESET is controlled above through I2C, so the library's reset pin is -1.
      // SPI modules without a CS pin commonly need MODE3.
      tft_.init(240, 240, SPI_MODE3);
      tft_.setSPISpeed(24000000);
      tft_.setRotation(0);
      tft_.invertDisplay(true);
      tft_.setTextWrap(false);
      phase_ = Phase::Active;
      if(startupPending_ && uint32_t(now-startedAt_)<2000 && !hud.ventilationPopupVisible()){
        phase_=Phase::Startup;
        startupPage_=hud.page;
        lastStartupPose_=255;
        hud.beginShutter(readings);
        phaseAt_=now=millis();
      }
      startupPending_=false;
    }

    updateButtons(millis(), !overlay, handleKey);
    if(phase_==Phase::Startup){
      constexpr uint32_t holdMs=200,openMs=768;
      const uint32_t elapsed=now-phaseAt_;
      if(!overlay && !buttonDown() && hud.page==startupPage_ && !hud.settings &&
          !hud.ventilationPopupVisible() && elapsed<holdMs+openMs){
        const uint8_t pose=elapsed<=holdMs ? AtmosHud::shutterFrames :
            AtmosHud::shutterFrames-(elapsed-holdMs)*AtmosHud::shutterFrames/openMs;
        if(pose!=lastStartupPose_){
          hud.drawStartup(tft_,pose);
          lastStartupPose_=pose;
          if(!frameDrawn_)phaseAt_=millis();
          frameDrawn_=true;
        }
        digitalWrite(BACKLIGHT_PIN,LOW);
        return;
      }
      phase_=Phase::Active;
      hud.invalidate();
    }
    if (overlay) {
      const bool first = !drawnCountdown_;
      if (first) hud.beginShutter(readings);
      if (first || shutter != lastShutter_ || (countdown && remaining != drawnCentiseconds_ &&
          (remaining == 0 || uint32_t(now-lastCounterPaint_) >= 33))) {
        if (countdown || first) drawnCentiseconds_ = remaining;
        hud.drawShutter(tft_, shutter, drawnCentiseconds_, countdown);
        lastShutter_ = shutter;
        lastCounterPaint_ = now;
      }
      drawnCountdown_ = frameDrawn_ = true;
    } else {
      if (drawnCountdown_) { hud.invalidate(); drawnCountdown_ = false; }
      if (hud.update(tft_,now,readings)) frameDrawn_ = true;
      if (!frameDrawn_) return;
    }
    // Show only a fully initialized and drawn frame.
    digitalWrite(BACKLIGHT_PIN, LOW);
  }

  void shutdown() {
    digitalWrite(BACKLIGHT_PIN, HIGH);
    if (isReady()) {
      tft_.enableDisplay(false);
      tft_.enableSleep(true);
    }
    phase_ = Phase::Waiting;
    phaseAt_ = startedAt_ = millis();
    resetAttempted_ = false;
    drawnCountdown_ = frameDrawn_ = false;
    hud.invalidate();
  }

  AtmosHud hud;
  void powerOn(uint32_t now){startedAt_=now;startupPending_=true;}
  bool showingStartup() const {return phase_==Phase::Startup;}
  bool isReady() const { return phase_ == Phase::Active || showingStartup(); }
  bool buttonDown() const { return buttonRaw_[0] || buttonRaw_[1] || pendingKey_ >= 0; }

 private:
  static constexpr uint8_t CLOCK_PIN = 6;
  static constexpr uint8_t MOSI_PIN = 7;
  static constexpr uint8_t DC_PIN = 10;
  static constexpr uint8_t BACKLIGHT_PIN = 21;
  static constexpr uint8_t EXPANDER_ADDRESS = 0x20;
  static constexpr uint8_t RESET_MASK = 1U << 3;
  static constexpr uint8_t BUTTON_MASK = (1U << 0) | (1U << 1);
  enum class Phase : uint8_t { Waiting, ResetLow, ResetWait, Startup, Active };

  HorizontalMirrorST7789 tft_{&SPI, -1, DC_PIN, -1};
  Phase phase_ = Phase::Waiting;
  uint32_t startedAt_ = 0;
  uint32_t phaseAt_ = 0;
  uint16_t drawnCentiseconds_ = 0;
  uint8_t lastShutter_ = 0;
  uint32_t lastCounterPaint_ = 0;
  bool resetAttempted_ = false;
  bool startupPending_ = false;
  uint8_t lastStartupPose_ = 255,startupPage_ = 0;
  bool drawnCountdown_ = false;
  bool frameDrawn_ = false;
  bool buttonPollAttempted_ = false;
  uint32_t lastButtonPollAt_ = 0;
  bool buttonRaw_[2] = {false, false};
  bool buttonStable_[2] = {false, false};
  uint32_t buttonChangedAt_[2] = {0, 0};
  uint32_t pressedAt_ = 0;
  int pendingKey_ = -1;
  bool blockButtons_ = false;

  bool readRegister(uint8_t reg, uint8_t& value) {
    Wire.beginTransmission(EXPANDER_ADDRESS);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 ||
        Wire.requestFrom(EXPANDER_ADDRESS, (size_t)1, true) != 1) return false;
    value = (uint8_t)Wire.read();
    return true;
  }

  bool writeRegister(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(EXPANDER_ADDRESS);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
  }

  bool startReset() {
    uint8_t outputs = 0;
    uint8_t config = 0;
    uint8_t polarity = 0;
    // Set P0/P1 as non-inverted inputs and P3 as RESET output, preserving
    // the buzzer, SCD40-board page buttons and unused ports.
    // Load LOW before making P3 an output to begin the reset pulse cleanly.
    return readRegister(0x01, outputs) && readRegister(0x03, config) &&
           readRegister(0x02, polarity) &&
           writeRegister(0x01, outputs & (uint8_t)~RESET_MASK) &&
           writeRegister(0x02, polarity & (uint8_t)~BUTTON_MASK) &&
           writeRegister(0x03, (config | BUTTON_MASK) & (uint8_t)~RESET_MASK);
  }

  bool setResetHigh() {
    uint8_t outputs = 0;
    return readRegister(0x01, outputs) &&
           writeRegister(0x01, outputs | RESET_MASK);
  }

  void updateButtons(uint32_t now, bool enabled, void (*handleKey)(DisplayKey)) {
    if (buttonPollAttempted_ && (uint32_t)(now - lastButtonPollAt_) < 20) return;
    buttonPollAttempted_ = true;
    lastButtonPollAt_ = now;
    uint8_t inputs = 0;
    if (!readRegister(0x00, inputs)) {
      pendingKey_ = -1;
      blockButtons_ = true;
      for (uint8_t i = 0; i < 2; ++i) {
        buttonRaw_[i] = buttonStable_[i] = false;
        buttonChangedAt_[i] = now;
      }
      return;
    }
    for (uint8_t i = 0; i < 2; ++i) {
      const bool sampled = (inputs & (1U << i)) == 0;
      if (sampled != buttonRaw_[i]) {
        buttonRaw_[i] = sampled;
        buttonChangedAt_[i] = now;
      }
      if ((uint32_t)(now - buttonChangedAt_[i]) >= 40 &&
          buttonStable_[i] != buttonRaw_[i]) {
        buttonStable_[i] = buttonRaw_[i];
        if (buttonStable_[i]) {
          pendingKey_ = i;
          pressedAt_ = buttonChangedAt_[i];
        }
      }
    }
    if (!enabled || (buttonRaw_[0] && buttonRaw_[1])) {
      blockButtons_ = true;
    }
    if (blockButtons_) {
      pendingKey_ = -1;
      if (!buttonRaw_[0] && !buttonRaw_[1] && !buttonStable_[0] && !buttonStable_[1]) blockButtons_ = false;
      return;
    }
    if (pendingKey_ < 0) return;
    const int key = pendingKey_;
    const uint32_t end = buttonRaw_[key] ? now : buttonChangedAt_[key];
    const bool held = uint32_t(end - pressedAt_) >= 800;
    if (buttonStable_[key] && !(buttonRaw_[key] && held)) return;
    pendingKey_ = -1;
    if (held) handleKey(key == 0 ? DisplayKey::HoldLeft : DisplayKey::HoldRight);
    else handleKey(key == 0 ? DisplayKey::Left : DisplayKey::Right);
  }

};

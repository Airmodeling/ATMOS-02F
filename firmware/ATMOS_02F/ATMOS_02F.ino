/*
 * ATMOS-02F / ESP32-C3 - Portable air quality monitor with a prism HUD
 * See README.md for board settings and library versions.
 * ST7789 also uses "Adafruit ST7735 and ST7789 Library" and its GFX dependency.
 * Board: ESP32C3 Dev Module (Arduino-ESP32).
 *
 * PCB SSD1315 connector:
 *   1 = GND, 2 = 3.3V, 3 = SCL (GPIO5), 4 = SDA (GPIO4)
 * The display module must provide SDA/SCL pull-ups to 3.3V.
 *
 * ON: FO-SW1 = previous page, FO-SW2 = next page (one step per press).
 * Both displays follow the HUD page; the OLED keeps battery voltage and gauge visible.
 * All seven WS2812s indicate the highest relative severity among CO2, VOC and NOx.
 * Awaiting a fresh reading is dim blue. Shutdown countdown is red; power-off sends black.
 * WS2812V6.h drives the LED chain using RMT on GPIO2.
 * External 3.3V LED bar: GPIO20 -> LQ1, active HIGH, 5kHz/10-bit PWM.
 * The front bar fades toward an ambient-light-dependent PWM level.
 * The LED bar turns off during the shutdown countdown; ON resumes light sensing.
 * CDS on GPIO1 is sampled at 4 Hz; the light page shows relative brightness.
 * Lower CDS values indicate brighter light. The charging
 * NTC is connected to the charger's TS input, not a readable MCU sensor input.
 * OLED addresses: 0x3C / 0x3D, detected automatically.
 * ST7789: 240x240, SCLK=GPIO6, MOSI=GPIO7, DC=GPIO10, no CS, SPI MODE3.
 * RESET=TCA9534 P3, backlight=GPIO21 (LOW turns the P-channel switch on).
 * TFT L/R: six environmental channels and the all-sensors overview.
 * Hold TFT right for 800 ms to open lamp controls; L/R choose AUTO, ON or OFF.
 * Hold the assembled unit's upper left (TFT P0) for 800 ms to open options.
 * In channel options lower L/R select a row and upper L/R decrease/increase it.
 * The rotated OLED uses its lower yellow strip for context and battery voltage.
 * OFF also shows its countdown on the TFT and turns the backlight off at zero.
 * INA226 address: 0x40 (IJ1 and IJ2 open), on the same GPIO4/5 I2C bus.
 * IR3 = 0.02 ohm. Positive current = discharge; negative = charge.
 * Read the raw shunt/bus registers, so no INA226 library or current-register
 * calibration is required. I = Vshunt / IR3. Vbattery = Vbus + Vshunt because
 * VBUS is wired to BAT_CHG while IN+ is wired to BAT_POS.
 * Voltage without a battery connected is not a battery-presence/SOC reading.
 * Register reference: https://www.ti.com/lit/ds/symlink/ina226.pdf
 * Buzzer: TCA9534 at 0x20, P2 -> BZ-Q1 -> active buzzer TMB09A03.
 * P2 = buzzer output, P4/P5 = active-LOW page buttons; other pins preserved.
 * Register reference: https://www.ti.com/lit/ds/symlink/tca9534.pdf
 * Power-switch wiring:
 *   GPIO0 = ESP_PWON / CHG_PWON: HIGH holds P-Q2 / P-Q1 on.
 *   GPIO3 = ESP_HOLD / CHG_HOLD: HIGH = ON, LOW = OFF request.
 *   P-SW pins 1-2 start the board directly; pins 2-3 request shutdown.
 *
 * OFF: show seconds to two decimal places on both displays, then release GPIO0.
 * Each whole-second interval gets one short 100 ms beep, without delay().
 * ON during the countdown: cancel shutdown and return to the selected page.
 * The switch is debounced for 40 ms. OLED detection never blocks the
 * switch in a retry loop, so shutdown also works without a display.
 */

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <stdio.h>
#include "EnvironmentSensors.h"
#include "WS2812V6.h"
#include "PrismDisplay.h"

constexpr uint8_t OLED_SDA_PIN = 4;
constexpr uint8_t OLED_SCL_PIN = 5;
constexpr uint8_t POWER_ON_PIN = 0;
constexpr uint8_t POWER_SWITCH_PIN = 3;
constexpr uint32_t SWITCH_DEBOUNCE_MS = 40;
constexpr uint32_t SHUTDOWN_DELAY_MS = 10000;
constexpr uint32_t OLED_STARTUP_DELAY_MS = 200;
constexpr uint32_t OLED_RETRY_MS = 1000;
constexpr uint32_t I2C_CLOCK_HZ = 100000;
constexpr uint8_t CDS_PIN = 1;
uint16_t cdsRaw = 0;
uint16_t displayCds = 0;
uint32_t lastCdsAt = 0;
bool cdsSampled = false;
uint8_t sentOled[1024];
bool sentOledValid = false;
uint8_t oledContext = UINT8_MAX;
int8_t oledSlideFrame = -1;
bool oledTransferPending = false;
uint32_t oledSlideStarted = 0;
constexpr uint16_t OLED_SLIDE_TILE_BUDGET = 6;
uint32_t peakLoopUs = 0, peakOledUs = 0, oledDataBytes = 0;
uint32_t lastReportAt = 0;
constexpr uint8_t INA226_ADDRESS = 0x40;
constexpr uint32_t BATTERY_READ_MS = 500;
constexpr uint32_t INA226_RETRY_MS = 1000;
constexpr float SHUNT_RESISTANCE_OHM = 0.02f;
constexpr uint8_t TCA9534_ADDRESS = 0x20;
constexpr uint8_t BUZZER_MASK = 1U << 2;
constexpr uint32_t BUZZER_BEEP_MS = 100;
constexpr uint32_t BUZZER_RETRY_MS = 1000;
constexpr uint8_t PAGE_BUTTON_MASK = (1U << 4) | (1U << 5);
constexpr uint32_t PAGE_BUTTON_POLL_MS = 20;
constexpr uint32_t PAGE_LED_REFRESH_MS = 100;
constexpr uint8_t LED_BAR_PIN = 20;
// Reserve the front bar for near-darkness; handling the board indoors can exceed 3600.
constexpr uint16_t DARK_ADC = 3920, BRIGHT_ADC = 3750;
constexpr uint32_t CDS_SAMPLE_MS = 250;
constexpr uint32_t FRONT_DARK_CONFIRM_MS = 2500;
enum class AirLedMode : uint8_t { Waiting, Gradient, Warning, Countdown, Disabled };

U8G2_SSD1315_128X64_NONAME_F_HW_I2C oled(
    U8G2_R2, U8X8_PIN_NONE, OLED_SCL_PIN, OLED_SDA_PIN);

enum class PowerState : uint8_t { On, Countdown, Off };
PowerState powerState = PowerState::On;
struct PowerShutter {
  static constexpr int travelMs=AtmosHud::shutterFrames*ShutdownArt::stepMs;
  uint32_t changedAt=0;
  int origin=0;
  bool closing=false;
  int position(uint32_t now) const {
    const int delta=std::min<uint32_t>(now-changedAt,travelMs);
    return std::clamp(origin+(closing?delta:-delta),0,travelMs);
  }
  void reverse(bool close,uint32_t now){
    origin=position(now);changedAt=now;closing=close;
  }
  uint8_t frameAt(uint32_t now) const {
    return position(now)*AtmosHud::shutterFrames/travelMs;
  }
} powerShutter;

bool rawSwitchOff = false;
bool stableSwitchOff = false;
bool oledReady = false;
bool oledProbeAttempted = false;
bool screenDirty = true;
uint16_t displayedCentiseconds = UINT16_MAX;
uint32_t lastCountdownOledAt = 0;
uint32_t switchChangedAt = 0;
uint32_t shutdownStartedAt = 0;
uint32_t bootStartedAt = 0;
uint32_t lastOledProbeAt = 0;
bool ina226Ready = false;
bool ina226PollAttempted = false;
bool batteryReadingValid = false;
uint8_t chargeEvidence = 0;
constexpr uint8_t CHARGE_CONFIRM_SAMPLES = 2;
constexpr float CHARGE_ENTER_MA = -10.0f, CHARGE_RELEASE_MA = -4.0f;
uint32_t lastIna226PollAt = 0;
float batteryVoltageV = 0.0f;
float batteryCurrentMa = 0.0f;
float batteryPowerMw = 0.0f;
bool buzzerReady = false;
bool buzzerOn = false;
bool buzzerInitAttempted = false;
uint32_t lastAudibleAlert = 0;
bool ventChiming = false;
uint8_t ventBeepsSent = 0;
uint8_t lastBuzzerSecond = 255;
uint32_t lastBuzzerInitAt = 0;
uint32_t buzzerStartedAt = 0;
EnvironmentSensors environment;
PrismDisplay prismDisplay;
bool pageButtonRaw[2] = {false, false};
bool pageButtonStable[2] = {false, false};
uint32_t pageButtonChangedAt[2] = {0, 0};
bool pageButtonPollAttempted = false;
uint32_t lastPageButtonPollAt = 0;
WS2812V6 pageLeds;
bool pageLedsReady = false;
bool pageLedTxOk = false;
bool pageLedFrameAttempted = false;
AirLedMode lastAirLedMode = AirLedMode::Waiting;
LedGroup lastLedGroup = LedGroup::All;
uint8_t lastAirRgb[3] = {};
uint32_t lastPageLedFrameAt = 0;
bool frontPwmReady = false;
enum class LampMode { Auto, ManualOn, ManualOff };
LampMode lampMode = LampMode::Auto;
bool lampMenuOpen = false;
uint32_t lampMenuUsedAt = 0;
constexpr uint32_t LAMP_MENU_IDLE_MS = 5000;
bool frontDark = false;
bool darkPending = false;
uint32_t firstDarkAt = 0;
float frontLevel = 0;
uint16_t frontDuty = 0;
uint32_t lastFrontAt = 0;
bool blockPageButtons = false;
uint8_t lastKeyMask = 0;

void handleDisplayKey(DisplayKey key) {
  prismDisplay.hud.userInput();
  if (key == DisplayKey::HoldLeft) {
    lampMenuOpen = false;
    prismDisplay.hud.toggleSettings();
    screenDirty = true;
    return;
  }
  if (key==DisplayKey::HoldRight) {
    if (prismDisplay.hud.settings) {prismDisplay.hud.resetOption();screenDirty=true;return;}
    if (!oledReady || prismDisplay.hud.ventilationPopupVisible()) return;
    lampMenuOpen = !lampMenuOpen;
  } else {
    const int step = key==DisplayKey::Right ? 1 : -1;
    if (!lampMenuOpen) {
      if (prismDisplay.hud.settings && !prismDisplay.hud.ventilationPopupVisible()) prismDisplay.hud.editOption(step);
      else prismDisplay.hud.move(step);
      screenDirty = true;
      return;
    }
    lampMode = LampMode((int(lampMode)+3+step)%3);
  }
  lampMenuUsedAt = millis();
  screenDirty = true;
}

void stopFrontLed() {
  if (frontPwmReady && frontDuty) ledcWrite(LED_BAR_PIN, 0);
  frontDuty = 0;
  frontLevel = 0;
  frontDark = false;
  darkPending = false;
}

void recordCds(uint16_t sample, uint32_t now) {
  const bool continuous = cdsSampled && uint32_t(now - lastCdsAt) <= 2 * CDS_SAMPLE_MS;
  const uint8_t oldPercent = relativeLightPercent(displayCds);
  // Ease the displayed fall into deep shade; recover immediately when light returns.
  if (continuous && sample >= DARK_ADC && sample > displayCds)
    displayCds += (sample - displayCds + 3) / 4;
  else
    displayCds = sample;
  if (!cdsSampled || oldPercent != relativeLightPercent(displayCds)) screenDirty = true;

  if (sample <= BRIGHT_ADC) frontDark = false;
  if (sample < DARK_ADC || frontDark) darkPending = false;
  else if (!darkPending || !continuous) {
    firstDarkAt = now;
    darkPending = true;
  } else if (uint32_t(now - firstDarkAt) >= FRONT_DARK_CONFIRM_MS) {
    frontDark = true;
    darkPending = false;
  }
  cdsRaw = sample;
  lastCdsAt = now;
  cdsSampled = true;
}

void updateFrontLed(uint32_t now) {
  const uint32_t dt = std::min<uint32_t>(now - lastFrontAt, 50);
  lastFrontAt = now;
  if (!frontPwmReady || powerState != PowerState::On || (lampMode==LampMode::Auto && !cdsSampled)) {
    stopFrontLed();
    return;
  }
  float target = frontDark ? float(cdsRaw - BRIGHT_ADC) / (4095 - BRIGHT_ADC) : 0.f;
  if (lampMode!=LampMode::Auto) target = lampMode==LampMode::ManualOn ? 1.f : 0.f;
  const float tau = target > frontLevel ? 350.f : 500.f;
  frontLevel += (target - frontLevel) * dt / (tau + dt);
  if (fabsf(target - frontLevel) < .001f) frontLevel = target;
  const uint16_t duty = lroundf(1023 * frontLevel * frontLevel);
  if (duty != frontDuty && ledcWrite(LED_BAR_PIN, duty)) {
    if ((duty==0)!=(frontDuty==0)) screenDirty = true;
    frontDuty = duty;
  }
}

void updatePageLeds(uint32_t now) {
  if (!pageLedsReady || powerState == PowerState::Off) return;
  const float severity = prismDisplay.hud.airSeverity();
  AirLedMode mode = AirLedMode::Waiting;
  const LedGroup group = prismDisplay.hud.ledGroup;
  if (group == LedGroup::Off) mode = AirLedMode::Disabled;
  else if (powerState == PowerState::Countdown) mode = AirLedMode::Countdown;
  else if (prismDisplay.hud.airPulsing()) mode = AirLedMode::Warning;
  else if (severity>=0) mode = AirLedMode::Gradient;
  const uint32_t elapsed = now - lastPageLedFrameAt;
  const bool sameMode = pageLedFrameAttempted && mode == lastAirLedMode && group == lastLedGroup;
  if (sameMode && mode == AirLedMode::Disabled && pageLedTxOk) return;
  const bool animated = mode == AirLedMode::Warning || mode == AirLedMode::Gradient;
  if (sameMode && elapsed < (animated ? 25U : PAGE_LED_REFRESH_MS)) return;
  uint8_t rgb[3] = {};
  if (mode == AirLedMode::Warning) {
    const uint32_t phase = (now - prismDisplay.hud.ventilationStartedAt()) % 1600;
    const float t = (phase <= 800 ? phase : 1600 - phase) / 800.f;
    rgb[0] = 64 - lroundf(62 * t * t * (3 - 2 * t));
  } else if (mode == AirLedMode::Gradient) {
    if (severity<=1) {
      rgb[0] = lroundf(64*severity);
      rgb[1] = 40-lroundf(22*severity);
    } else {
      rgb[0] = 64;
      rgb[1] = lroundf(18.f*(2-severity));
    }
    if (sameMode) {
      const int step = std::min<uint32_t>(64,elapsed/8);
      for (int i=0;i<2;++i) {
        int old = lastAirRgb[i];
        rgb[i] = std::clamp<int>(rgb[i],old-step,old+step);
      }
      if (pageLedTxOk && elapsed < PAGE_LED_REFRESH_MS && !memcmp(lastAirRgb,rgb,3)) return;
    }
  } else if (mode == AirLedMode::Countdown) {
    rgb[0] = 32;
  } else if (mode == AirLedMode::Waiting) {
    rgb[2] = 8;
  }
  // Chain order: two ESP and two CHG side LEDs, then three SCD40 rear LEDs.
  for (unsigned pixel=0;pixel<WS2812V6::COUNT;++pixel) {
    const LedGroup position = pixel<4 ? LedGroup::Side : LedGroup::Rear;
    if (group==LedGroup::All || group==position) memcpy(pageLeds.rgb[pixel],rgb,3);
    else memset(pageLeds.rgb[pixel],0,3);
  }
  memcpy(lastAirRgb,rgb,3);
  lastLedGroup = group;
  lastPageLedFrameAt = now;
  lastAirLedMode = mode;
  pageLedFrameAttempted = true;
  pageLedTxOk = pageLeds.show();
}

bool readExpanderRegister(uint8_t reg, uint8_t& value) {
  Wire.beginTransmission(TCA9534_ADDRESS);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 ||
      Wire.requestFrom(TCA9534_ADDRESS, (size_t)1, true) != 1) {
    return false;
  }
  value = (uint8_t)Wire.read();
  return true;
}

bool writeExpanderRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(TCA9534_ADDRESS);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool setBuzzerState(bool enabled) {
  uint8_t outputs = 0;
  if (!readExpanderRegister(0x01, outputs)) {
    buzzerReady = false;
    return false;
  }
  const uint8_t next = enabled ? (outputs | BUZZER_MASK)
                               : (outputs & (uint8_t)~BUZZER_MASK);
  if (!writeExpanderRegister(0x01, next)) {
    buzzerReady = false;
    return false;
  }
  buzzerOn = enabled;
  return true;
}

bool initializeBuzzer() {
  uint8_t config = 0;
  uint8_t polarity = 0;
  // Load LOW before enabling the output: no unintended beep at startup.
  if (!setBuzzerState(false) || !readExpanderRegister(0x03, config) ||
      !readExpanderRegister(0x02, polarity) ||
      !writeExpanderRegister(0x02, polarity & (uint8_t)~PAGE_BUTTON_MASK) ||
      !writeExpanderRegister(0x03, (config | PAGE_BUTTON_MASK) &
                                      (uint8_t)~BUZZER_MASK)) {
    return false;
  }
  return true;
}

void updatePageButtons(uint32_t now) {
  if (powerState == PowerState::Off || !buzzerReady ||
      (pageButtonPollAttempted &&
       (uint32_t)(now - lastPageButtonPollAt) < PAGE_BUTTON_POLL_MS)) {
    return;
  }
  pageButtonPollAttempted = true;
  lastPageButtonPollAt = now;
  uint8_t inputs = 0;
  if (!readExpanderRegister(0x00, inputs)) {
    buzzerReady = false;
    blockPageButtons = true;
    for (uint8_t i = 0; i < 2; ++i) {
      pageButtonRaw[i] = pageButtonStable[i] = false;
      pageButtonChangedAt[i] = now;
    }
    return;
  }
  const uint8_t downMask = uint8_t(~inputs) & 0x33;
  if (downMask) lastKeyMask = downMask;
  int pressed = -1;
  for (uint8_t i = 0; i < 2; ++i) {
    const bool sampled = (inputs & (1U << (4 + i))) == 0;
    if (sampled != pageButtonRaw[i]) {
      pageButtonRaw[i] = sampled;
      pageButtonChangedAt[i] = now;
    }
    if ((uint32_t)(now - pageButtonChangedAt[i]) >= SWITCH_DEBOUNCE_MS &&
        pageButtonStable[i] != pageButtonRaw[i]) {
      pageButtonStable[i] = pageButtonRaw[i];
      if (pageButtonStable[i]) pressed = i;
    }
  }
  if (powerState != PowerState::On || powerShutter.frameAt(now)>0 ||
      (pageButtonRaw[0] && pageButtonRaw[1])) {
    blockPageButtons = true;
  }
  if (blockPageButtons) {
    if (!pageButtonRaw[0] && !pageButtonRaw[1] &&
        !pageButtonStable[0] && !pageButtonStable[1]) blockPageButtons = false;
    return;
  }
  if (pressed < 0) return;
  lampMenuOpen = false;
  // On this assembly the lower left is FO-SW2 (P5).
  const int step = prismDisplay.hud.settings ? (pressed == 1 ? -1 : 1) : (pressed == 0 ? -1 : 1);
  prismDisplay.hud.move(step);
  screenDirty = true;
}

uint8_t findDisplayAddress() {
  const uint8_t addresses[] = {0x3C, 0x3D};
  for (uint8_t address : addresses) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      return address;
    }
  }
  return 0;
}

bool readIna226Register(uint8_t reg, uint16_t& value) {
  Wire.beginTransmission(INA226_ADDRESS);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom(INA226_ADDRESS, (size_t)2, true) != 2) {
    return false;
  }
  const uint16_t highByte = Wire.read();
  value = (highByte << 8) | (uint16_t)Wire.read();
  return true;
}

bool initializeIna226() {
  uint16_t manufacturerId = 0;
  uint16_t dieId = 0;
  if (!readIna226Register(0xFE, manufacturerId) || manufacturerId != 0x5449 ||
      !readIna226Register(0xFF, dieId) || (dieId & 0xFFF0) != 0x2260) {
    return false;
  }

  // 0x4127: continuous shunt + bus, 1.1 ms each, one sample (no averaging).
  Wire.beginTransmission(INA226_ADDRESS);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)0x41);
  Wire.write((uint8_t)0x27);
  return Wire.endTransmission() == 0;
}

void updateBatteryReading(uint32_t now) {
  if (powerState != PowerState::On ||
      (uint32_t)(now - bootStartedAt) < OLED_STARTUP_DELAY_MS) {
    chargeEvidence = 0;
    return;
  }
  const uint32_t interval = ina226Ready ? BATTERY_READ_MS : INA226_RETRY_MS;
  if (ina226PollAttempted && (uint32_t)(now - lastIna226PollAt) < interval) {
    return;
  }
  ina226PollAttempted = true;
  if (uint32_t(now-lastIna226PollAt)>2*BATTERY_READ_MS) chargeEvidence=0;
  lastIna226PollAt = now;

  if (!ina226Ready) {
    ina226Ready = initializeIna226();
    batteryReadingValid = false;
    chargeEvidence = 0;
    screenDirty = true;
    // Wait until the next poll for the first complete ADC conversion.
    return;
  }

  uint16_t shuntRaw = 0;
  uint16_t busRaw = 0;
  if (!readIna226Register(0x01, shuntRaw) ||
      !readIna226Register(0x02, busRaw)) {
    ina226Ready = false;
    batteryReadingValid = false;
    chargeEvidence = 0;
    screenDirty = true;
    return;
  }

  const float shuntVoltageV = (int16_t)shuntRaw * 0.0000025f;
  // One bus LSB equals 500 shunt LSBs. Combine them before rounding to volts.
  const int32_t batteryTicks = int32_t(busRaw) * 500 + int16_t(shuntRaw);
  batteryVoltageV = batteryTicks / 400000.0f;
  batteryCurrentMa = shuntVoltageV / SHUNT_RESISTANCE_OHM * 1000.0f;
  // Two consecutive inward readings qualify. A smaller release threshold tolerates taper/noise.
  if (batteryCurrentMa <= CHARGE_ENTER_MA) {
    if (chargeEvidence < CHARGE_CONFIRM_SAMPLES) ++chargeEvidence;
  } else if (chargeEvidence < CHARGE_CONFIRM_SAMPLES || batteryCurrentMa >= CHARGE_RELEASE_MA) {
    chargeEvidence = 0;
  }
  batteryPowerMw = batteryVoltageV * batteryCurrentMa;
  batteryReadingValid = true;
  screenDirty = true;
}

void cutSystemPower() {
  prismDisplay.hud.leaveSettings(false);
  prismDisplay.hud.comparison={};
  prismDisplay.hud.tips={};
  lampMode = LampMode::Auto;
  stopFrontLed();
  if (buzzerOn) {
    setBuzzerState(false);
  }
  pageLeds.clear();
  pageLedTxOk = pageLeds.show();
  prismDisplay.shutdown();
  environment.shutdown();
  // Finish the I2C transaction before the board's 3.3 V supply disappears.
  if (oledReady) {
    oled.clearBuffer();
    oled.sendBuffer();
    oled.setPowerSave(1);
    sentOledValid = false;
  }

  powerState = PowerState::Off;
  powerShutter={};
  digitalWrite(POWER_ON_PIN, LOW);
  // Normally the MCU loses power here. If another path keeps it powered,
  // leave the latch LOW and the OLED asleep until the switch returns to ON.
}

void updatePowerSwitch(uint32_t now) {
  const bool sampledOff = digitalRead(POWER_SWITCH_PIN) == LOW;
  if (sampledOff != rawSwitchOff) {
    rawSwitchOff = sampledOff;
    switchChangedAt = now;
  }

  const bool switchSettled = (uint32_t)(now - switchChangedAt) >=
                             SWITCH_DEBOUNCE_MS;
  if (switchSettled) {
    stableSwitchOff = rawSwitchOff;
  }

  if (!stableSwitchOff) {
    if (powerState != PowerState::On) {
      digitalWrite(POWER_ON_PIN, HIGH);
      if(powerState==PowerState::Off)prismDisplay.powerOn(now);
      if(powerState==PowerState::Countdown)powerShutter.reverse(false,now);
      powerState = PowerState::On;
      screenDirty = true;
      if (oledReady) {
        oled.setPowerSave(0);
      }
    }
    return;
  }

  if (powerState == PowerState::On) {
    powerShutter.reverse(true,now);
    powerState = PowerState::Countdown;
    shutdownStartedAt = now;
    displayedCentiseconds = UINT16_MAX;
    screenDirty = true;
  }

}

uint16_t centisecondsRemaining(uint32_t now) {
  const uint32_t elapsed = (uint32_t)(now - shutdownStartedAt);
  if (elapsed >= SHUTDOWN_DELAY_MS) {
    return 0;
  }
  return (SHUTDOWN_DELAY_MS - elapsed + 9) / 10;
}

void updateBuzzer(uint32_t now) {
  if (powerState == PowerState::Off) {
    return;
  }
  if (!buzzerReady &&
      (!buzzerInitAttempted ||
       (uint32_t)(now - lastBuzzerInitAt) >= BUZZER_RETRY_MS)) {
    buzzerInitAttempted = true;
    lastBuzzerInitAt = now;
    buzzerReady = initializeBuzzer();
  }

  const bool ventActive = powerState == PowerState::On && prismDisplay.hud.ventilationAlertActive();
  if (ventActive && lastAudibleAlert!=prismDisplay.hud.alertNumber) {
    ventChiming = true;
    ventBeepsSent = 0;
  }
  lastAudibleAlert = prismDisplay.hud.alertNumber;
  if (!ventActive) ventChiming = false;
  if (powerState != PowerState::Countdown || !rawSwitchOff) {
    const uint32_t elapsed = now - prismDisplay.hud.ventilationStartedAt();
    if (elapsed >= 280) ventChiming = false;
    const bool sound = ventChiming && (elapsed < 90 || (elapsed >= 170 && elapsed < 280));
    if (buzzerReady && sound != buzzerOn && setBuzzerState(sound) && sound) ++ventBeepsSent;
    if (powerState != PowerState::Countdown) {
      lastBuzzerSecond = 255;
    }
    return;
  }
  if (!buzzerReady) {
    return;  // Missing expander must not stop the shutdown countdown.
  }

  if (buzzerOn && (uint32_t)(now - buzzerStartedAt) >= BUZZER_BEEP_MS) {
    if (!setBuzzerState(false)) {
      return;
    }
  }
  const uint8_t remaining = (centisecondsRemaining(now) + 99) / 100;
  if (remaining > 0 && remaining != lastBuzzerSecond) {
    lastBuzzerSecond = remaining;
    if (setBuzzerState(true)) {
      buzzerStartedAt = millis();
    }
  }
}

// Rotated SSD1315: blue rows 0..47, yellow rows 48..63.
constexpr int OLED_BLUE_FOOTER_BASELINE = 46;
constexpr int OLED_YELLOW_STATUS_BASELINE = 59;

constexpr int OLED_GAUGE_STEPS = 6;
constexpr float BATTERY_GAUGE_FULL_V = 4.10f;
constexpr float BATTERY_GAUGE_LEVEL_V[OLED_GAUGE_STEPS] = {
    3.30f, 3.46f, 3.62f, 3.78f, 3.94f, BATTERY_GAUGE_FULL_V};
// 7 x 12 monochrome bolt, least significant bit at the left (XBM).
constexpr uint8_t batteryBolt[] = {
    0x20, 0x30, 0x38, 0x1c, 0x0e, 0x7f,
    0x3e, 0x1c, 0x0c, 0x06, 0x02, 0x01};
void drawStatusGaugeFrame(int center, const char* label, bool valid) {
  oled.drawFrame(center-5, 2, 11, 36);
  if (!valid) oled.drawStr(center-oled.getStrWidth("?")/2, 23, "?");
  oled.drawStr(center-oled.getStrWidth(label)/2,OLED_BLUE_FOOTER_BASELINE,label);
}

void drawFixedStatus(const char* powerHint=nullptr) {
  oled.setFont(u8g2_font_5x7_tf);
  drawStatusGaugeFrame(104, "CDS", cdsSampled);
  if (cdsSampled) {
    const float light=prismDisplay.hud.channelOptions[5].adjusted(5,relativeLightPercent(displayCds));
    const int height = lroundf(light*.30f);
    if (height) oled.drawBox(101, 35-height, 7, height);
  }
  drawStatusGaugeFrame(120, "BAT", batteryReadingValid);
  if (batteryReadingValid) {
    const bool charging=chargeEvidence==CHARGE_CONFIRM_SAMPLES;
    if (charging) oled.drawXBMP(117,4,7,12,batteryBolt);
    for (int i=0; i<OLED_GAUGE_STEPS; ++i) {
      const int y = charging ? 33-3*i : 32-5*i;
      if (batteryVoltageV >= BATTERY_GAUGE_LEVEL_V[i]) oled.drawBox(117, y, 7, charging ? 2 : 3);
      else oled.drawBox(120, y+1, 1, 1);
    }
  }
  const char* lamp = "LAMP OFF";
  if (powerState==PowerState::On) {
    if (lampMode==LampMode::Auto) lamp = frontDuty ? "AUTO ON" : "AUTO OFF";
    else lamp = lampMode==LampMode::ManualOn ? "MANUAL ON" : "MANUAL OFF";
  }
  if(powerHint)oled.drawStr(1,OLED_YELLOW_STATUS_BASELINE,powerHint);
  else {
    oled.drawFrame(1,52,7,6);
    oled.drawBox(3,58,3,2);
    oled.drawBox(3,61,3,1);
    if (frontDuty) oled.drawBox(3,55,3,3);
    oled.drawStr(11,OLED_YELLOW_STATUS_BASELINE,lamp);
    if (powerState==PowerState::On && !prismDisplay.hud.settings && !prismDisplay.hud.ventilationPopupVisible())
      oled.drawStr(67,OLED_YELLOW_STATUS_BASELINE,"HOLD R");
  }
  if (!batteryReadingValid) {
    oled.drawStr(101, OLED_YELLOW_STATUS_BASELINE, "-- V");
    return;
  }
  char volts[12];
  snprintf(volts, sizeof(volts), "%.2fV", batteryVoltageV);
  oled.drawStr(128-oled.getStrWidth(volts), OLED_YELLOW_STATUS_BASELINE, volts);
}

void drawLampMenu() {
  static const char* const labels[] = {"AUTO", "ON", "OFF"};
  static const char* const descriptions[] = {"FOLLOWS LIGHT", "ALWAYS ON", "ALWAYS OFF"};
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(1,9,"LAMP MODE");
  for (int i=0;i<3;++i) {
    const int x=1+32*i;
    if (i==int(lampMode)) oled.drawFrame(x,12,30,14);
    oled.drawStr(x+(30-oled.getStrWidth(labels[i]))/2,23,labels[i]);
  }
  oled.setFont(u8g2_font_5x7_tf);
  oled.drawStr(1,35,descriptions[int(lampMode)]);
  oled.drawStr(1,OLED_BLUE_FOOTER_BASELINE,"L/R PICK  HOLD R OK");
}

void drawSubContext(const EnvironmentValues& values, int slideOffset) {
  const auto& hud = prismDisplay.hud;
  static const char* const titles[] = {"AIR OVERVIEW", "CO2", "TEMPERATURE", "HUMIDITY", "VOC", "NOx", "AMBIENT LIGHT"};
  static const char* const units[] = {"ppm", "C", "%RH", "idx", "idx", "%"};
  const char* title = titles[hud.page];
  const char* footer = "LIVE";
  char value[24] = "--";
  char detail[24] = "";
  char availability[20];
  char referenceStatus[24];
  if (hud.ventilationPopupVisible() || (hud.page==0 && !hud.settings)) {
    const bool warning = hud.ventilationPopupVisible();
    const AirCause cause = warning ? hud.popupCause : hud.leadingCause();
    const int page = cause==AirCause::Co2 ? 1 : cause==AirCause::Voc ? 4 : 5;
    const float severity = hud.severityFor(cause);
    title = warning ? "AIR ALERT" : titles[0];
    if (severity>=0) {
      const float raw=values.value[page-1];
      const float shown=warning ? raw : hud.channelOptions[page-1].adjusted(page-1,raw);
      snprintf(value,sizeof(value),"%s %.0f %s",titles[page],shown,units[page-1]);
      snprintf(detail,sizeof(detail),"%s",severity>=2 ? "HIGH" : severity>=1 ? "ELEVATED" : severity>0 ? "ABOVE BASELINE" : "BASELINE RANGE");
    } else {
      snprintf(value,sizeof(value),"WAITING FOR DATA");
    }
    if (warning) footer = "CHECK AIR / VENT";
    else {
      int ready = 0;
      for (AirCause item : {AirCause::Co2, AirCause::Voc, AirCause::Nox})
        if (hud.severityFor(item)>=0) ++ready;
      snprintf(availability,sizeof(availability),"AIR CHANNELS  %d/3",ready);
      footer = availability;
    }
  } else if (hud.settings && hud.optionRow>=hud.exitRow()) {
    const bool save=hud.optionRow!=hud.exitRow();
    title="OPTIONS";
    snprintf(value,sizeof(value),"%s",save ? "SAVE" : "EXIT");
    snprintf(detail,sizeof(detail),"%s",hud.saveFailed ? "SAVE FAILED" : save ? "KEEP CHANGES" : "DISCARD CHANGES");
    footer="UPPER R  CONFIRM";
  } else if (hud.settings && hud.comparisonRow(hud.optionRow)) {
    title="VENT COMPARE";
    snprintf(value,sizeof(value),"%s",hud.comparison.state==VentComparison::Running ? "IN PROGRESS" :
             !isfinite(values.value[0]) ? "WAIT FOR CO2" : "START 5 MIN");
    footer="UPPER R  SELECT";
  } else if (hud.settings && hud.page) {
    const unsigned c=hud.page-1;
    static const char* const rows[]={"OFFSET","REFERENCE LINE","QUICK REFERENCE","TIME SPAN","CHART STYLE"};
    title=rows[hud.optionRow];
    hud.optionText(hud.optionRow,value,sizeof(value));
    // The subdisplay uses the built-in ASCII font.
    for(char* p=value;*p;++p)if(uint8_t(*p)==0xb0)*p=' ';
    if(hud.saveFailed) snprintf(detail,sizeof(detail),"SAVE FAILED");
    else if(hud.optionRow==ChannelOptions::Window || hud.optionRow==ChannelOptions::Style)
      snprintf(detail,sizeof(detail),"SAMPLE EVERY %s",hud.draft.minutes==5?"5s":"1m");
    else if(hud.optionRow==ChannelOptions::Preset)
      snprintf(detail,sizeof(detail),"%s PRESETS",titles[hud.page]);
    else if(isfinite(values.value[c])) snprintf(detail,sizeof(detail),"%s %.*f %s",hud.optionRow==0?"RAW":"LIVE",
      c==1||c==2?1:0,hud.optionRow==0?values.value[c]:hud.draft.adjusted(c,values.value[c]),units[c]);
    else snprintf(detail,sizeof(detail),"AWAITING SAMPLE");
    footer="HOLD UPPER R RESET";
  } else if (hud.settings) {
    static const char* const languages[] = {"KOREAN", "ENGLISH", "JAPANESE"};
    static const char* const themes[] = {"RED", "GREEN", "WHITE"};
    static const char* const ledGroups[] = {"ALL ON", "SIDE ONLY", "REAR ONLY", "ALL OFF"};
    title = hud.optionRow==0 ? "LANGUAGE" : hud.optionRow==1 ? "PALETTE" :
            hud.optionRow==2 ? "AIR TIPS" : "WS2812 LED";
    snprintf(value,sizeof(value),"%s",hud.optionRow==0 ? languages[hud.language] :
             hud.optionRow==1 ? themes[hud.theme] : hud.optionRow==2 ? (hud.tipsEnabled ? "ON" : "OFF") :
             ledGroups[unsigned(hud.ledGroup)]);
    snprintf(detail,sizeof(detail),"UPPER L/R  CHANGE");
    footer = "LOWER L/R  SELECT";
  } else {
    const int channel = hud.page-1;
    const auto& option=hud.channelOptions[channel];
    const float current = option.adjusted(channel,values.value[channel]);
    if (isfinite(current)) {
      snprintf(value,sizeof(value),"%.*f %s",channel==1 || channel==2 ? 1 : 0,current,units[channel]);
    }
    if (hud.page<=3) {
      const float old = option.adjusted(channel,hud.fiveSeconds.ago(60,channel));
      if (isfinite(old) && isfinite(current))
        snprintf(detail,sizeof(detail),"5 MIN  %+.*f %s",channel==0 ? 0 : 1,current-old,channel==2 ? "pp" : units[channel]);
      else snprintf(detail,sizeof(detail),"5 MIN  --");
      footer = channel==0 ? "SENSOR  SCD40" : "SENSOR  SHT41";
    } else if (hud.page<=5) {
      const auto& alert = hud.gasAlert(hud.page==4 ? AirCause::Voc : AirCause::Nox);
      if (!alert.index)
        snprintf(detail,sizeof(detail),"%s",environment.sgp.error ? "SENSOR OFFLINE" : "WARMING UP");
      else if (alert.index>=alert.red)
        snprintf(detail,sizeof(detail),"HIGH  %lu/30s",alert.latched ? 30ul : (unsigned long)((alert.lastSample-alert.since)/1000));
      else snprintf(detail,sizeof(detail),"%s",alert.index>=alert.orange ? "ELEVATED" : alert.index> alert.green ? "ABOVE BASELINE" : "BASELINE RANGE");
      footer = "GAS INDEX";
    } else {
      snprintf(detail,sizeof(detail),"LIGHT  %s",frontDuty ? "ON" : "OFF");
      footer = "HOLD R: LAMP MENU";
    }
    if (option.reference!=ChannelOptions::noReference && isfinite(current)) {
      const float reference=option.reference*channelSpecs[channel].referenceStep;
      const int precision=channel==1 || channel==2 ? 1 : 0;
      const long difference=lroundf(current*(precision ? 10 : 1))-lroundf(reference*(precision ? 10 : 1));
      snprintf(referenceStatus,sizeof(referenceStatus),"%s %.*f %s",
               difference>0 ? "ABOVE" : difference<0 ? "BELOW" : "AT REF",precision,reference,units[channel]);
      footer=referenceStatus;
    }
    if(channel==0 && hud.comparison.state!=VentComparison::Idle){
      const auto& check=hud.comparison;
      if(check.state==VentComparison::Complete){
        snprintf(detail,sizeof(detail),"%u / %u ppm",unsigned(check.before),unsigned(check.after));
        snprintf(referenceStatus,sizeof(referenceStatus),"CHANGE %+d ppm",int(check.after)-int(check.before));
        footer=referenceStatus;
      }else{
        snprintf(detail,sizeof(detail),"START %u ppm",unsigned(check.before));
        footer=check.state==VentComparison::Running?"5 MIN COMPARISON":"NO END SAMPLE";
      }
    }
  }
  oled.setClipWindow(0,0,97,48);
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(1+slideOffset,9,title);
  oled.setFont(u8g2_font_6x13_tf);
  oled.drawStr(1+slideOffset,24,value);
  oled.setFont(u8g2_font_5x7_tf);
  oled.drawStr(1,35,detail);
  oled.drawStr(1,OLED_BLUE_FOOTER_BASELINE,footer);
  oled.setMaxClipWindow();
}

bool sendChangedOledTiles(uint16_t tilesLeft) {
  const uint32_t start = micros();
  bool complete = true;
  const uint8_t* image = oled.getBufferPtr();
  if (!sentOledValid) {
    oled.sendBuffer();
    memcpy(sentOled, image, sizeof(sentOled));
    oledDataBytes += sizeof(sentOled);
    sentOledValid = true;
  } else {
    for (uint8_t row = 0; row < 8; ++row) {
      const uint16_t offset = row * 128;
      uint8_t first = 0, end = 16;
      while (first < end && !memcmp(image + offset + first * 8,
                                    sentOled + offset + first * 8, 8)) ++first;
      if (first == end) continue;
      if (!tilesLeft) { complete = false; break; }
      while (end > first + 1 && !memcmp(image + offset + (end - 1) * 8,
                                        sentOled + offset + (end - 1) * 8, 8)) --end;
      end = std::min<uint16_t>(end,first+tilesLeft);
      tilesLeft -= end-first;
      oled.updateDisplayArea(first, row, end - first, 1);
      const uint16_t pos = offset + first * 8, bytes = (end - first) * 8;
      memcpy(sentOled + pos, image + pos, bytes);
      oledDataBytes += bytes;
      if (!tilesLeft && memcmp(image+offset,sentOled+offset,128)) { complete=false; break; }
    }
  }
  const uint32_t elapsed = micros() - start;
  if (elapsed > peakOledUs) peakOledUs = elapsed;
  return complete;
}

void updateDisplay(uint32_t now, uint16_t remaining, const EnvironmentValues& values) {
  if (powerState == PowerState::Off) {
    return;
  }

  if (!oledReady) {
    if ((uint32_t)(now - bootStartedAt) < OLED_STARTUP_DELAY_MS ||
        (oledProbeAttempted &&
         (uint32_t)(now - lastOledProbeAt) < OLED_RETRY_MS)) {
      return;
    }
    oledProbeAttempted = true;
    lastOledProbeAt = now;
    const uint8_t address = findDisplayAddress();
    if (address == 0) {
      return;
    }

    // U8g2 uses an 8-bit address; Wire uses a 7-bit address.
    oled.setI2CAddress(address << 1);
    oled.setBusClock(I2C_CLOCK_HZ);
    oled.begin();
    oled.setPowerSave(0);
    oledReady = true;
    oledContext = UINT8_MAX;
    screenDirty = true;
  }

  const auto& hud = prismDisplay.hud;
  const uint8_t settings = AtmosHud::pageCount;
  const uint8_t shutter=powerShutter.frameAt(now);
  const bool returning=powerState==PowerState::On && shutter>0;
  const uint8_t context = powerState==PowerState::Countdown ? settings+4 :
      returning ? settings+6 :
      hud.ventilationPopupVisible() ? settings+1+unsigned(hud.popupCause) :
      hud.settings ? settings : lampMenuOpen ? settings+5 : hud.page;
  const bool switched = context!=oledContext;
  if (switched) {
    oledSlideFrame = context<settings && oledContext<settings && sentOledValid ? 0 : -1;
    oledSlideStarted = now;
    oledContext = context;
    oledTransferPending = false;
    screenDirty = true;
  }
  if (oledTransferPending) {
    oledTransferPending = !sendChangedOledTiles(OLED_SLIDE_TILE_BUDGET);
    return;
  }
  int slideOffset = 0;
  const bool sliding = oledSlideFrame>=0;
  if (sliding) {
    static constexpr int offsets[] = {12, 8, 4, 2, 0};
    const int frame = std::min<uint32_t>((now-oledSlideStarted)/50, 4);
    if (!switched && frame==oledSlideFrame) return;
    slideOffset = offsets[frame]*hud.pageDirection();
    oledSlideFrame = frame==4 ? -1 : frame;
    screenDirty = true;
  } else if (!switched && context<settings && prismDisplay.isReady() && hud.motionActive()) return;

  if (powerState == PowerState::Countdown) {
    if (remaining == displayedCentiseconds ||
        (remaining && displayedCentiseconds != UINT16_MAX &&
         uint32_t(now - lastCountdownOledAt) < 100)) return;
  } else if (returning) {
    if (!switched && uint32_t(now-lastCountdownOledAt)<50) return;
  } else if (!screenDirty) {
    return;
  }

  oled.clearBuffer();
  if (powerState == PowerState::Countdown) {
    oled.setFont(u8g2_font_6x10_tf);
    oled.drawStr(1, 8, "POWER OFF IN");
    char counter[8];
    formatCountdown(counter, remaining);
    constexpr int digitWidth = 20, dotWidth = 8, height = 32, gap = 1;
    const int digits = strlen(counter) - 1;
    int x = (96 - digits * (digitWidth + gap) - dotWidth) / 2;
    for (const char* c = counter; *c; ++c) {
      const bool dot = *c == '.';
      const int width = dot ? dotWidth : digitWidth;
      const uint8_t* bitmap = dot ? ShutdownArt::oledDot
          : ShutdownArt::oledDigits + (*c - '0') * ((digitWidth + 7) / 8) * height;
      oled.drawXBMP(x, 8, width, height, bitmap);
      x += width + gap;
    }
    oled.drawFrame(2,42,92,5);
    const int fill=(remaining*88+999)/1000;
    if(fill)oled.drawBox(4,44,fill,1);
    displayedCentiseconds = remaining;
    lastCountdownOledAt = now;
  } else if(returning) {
    oled.setFont(u8g2_font_6x13_tf);
    oled.drawStr(1,16,"RESUMING");
    // The two combs move away from the centre with the main shutter.
    const int reach=shutter*43/AtmosHud::shutterFrames;
    for(int i=0;i<reach;i+=4){
      const int h=5+(i/4)%3*3;
      oled.drawBox(2+i,34-h/2,2,h);
      oled.drawBox(91-i,34-h/2,2,h);
    }
    lastCountdownOledAt=now;
  } else if (lampMenuOpen && !hud.settings && !hud.ventilationPopupVisible()) {
    drawLampMenu();
  } else {
    drawSubContext(values,slideOffset);
  }
  drawFixedStatus(powerState==PowerState::Countdown?"ON TO CANCEL":returning?"POWER ON":nullptr);
  oledTransferPending = !sendChangedOledTiles(sliding ? OLED_SLIDE_TILE_BUDGET : 128);
  screenDirty = false;
}

void setup() {
  powerShutter={};
  // Hold power before starting the display or any other peripheral.
  pinMode(POWER_ON_PIN, OUTPUT);
  digitalWrite(POWER_ON_PIN, HIGH);
  pinMode(POWER_SWITCH_PIN, INPUT_PULLUP);

  bootStartedAt = millis();
  switchChangedAt = bootStartedAt;
  rawSwitchOff = digitalRead(POWER_SWITCH_PIN) == LOW;
  analogReadResolution(12);
  Serial.begin(115200);

  pinMode(LED_BAR_PIN, OUTPUT);
  digitalWrite(LED_BAR_PIN, LOW);
  frontPwmReady = ledcAttach(LED_BAR_PIN, 5000, 10);
  lampMenuOpen = false;
  lampMode = LampMode::Auto;
  if (frontPwmReady) ledcWrite(LED_BAR_PIN, 0);
  stopFrontLed();
  lastFrontAt = millis();
  blockPageButtons = false;
  lastKeyMask = 0;
  prismDisplay.begin(bootStartedAt);
  pageLedsReady = pageLeds.begin();
  pageLeds.clear();
  pageLedTxOk = pageLeds.show();
  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN, I2C_CLOCK_HZ);
  Wire.setTimeOut(25);
  environment.begin(bootStartedAt);
}

void loop() {
  const uint32_t startedUs = micros();
  const uint32_t now = millis();
  updatePowerSwitch(now);
  updateBatteryReading(millis());
  if (powerState != PowerState::Off && (!cdsSampled || uint32_t(now - lastCdsAt) >= CDS_SAMPLE_MS)) {
    recordCds(analogRead(CDS_PIN), now);
  }
  updateFrontLed(now);
  if (powerState != PowerState::Off && environment.update(millis())) {
    screenDirty = true;
  }
  prismDisplay.hud.updateVentilation(millis(),environment.scd,powerState == PowerState::On,environment.sgp);
  prismDisplay.hud.updateAirTips(millis(),powerState==PowerState::On,
    !lampMenuOpen && prismDisplay.isReady() && !prismDisplay.showingStartup() && !powerShutter.frameAt(now));
  if (powerState!=PowerState::On || prismDisplay.hud.ventilationPopupVisible()) lampMenuOpen=false;
  updateBuzzer(millis());
  updatePageButtons(millis());
  updatePageLeds(millis());
  if (powerState != PowerState::Off) {
    const bool countdown = powerState == PowerState::Countdown;
    const uint16_t remaining = countdown ? centisecondsRemaining(now) : 0;
    const EnvironmentValues values = EnvironmentValues::read(environment, {displayCds,cdsSampled});
    prismDisplay.hud.record(now, values);
    const uint8_t oldPage = prismDisplay.hud.page;
    const bool hadPopup = prismDisplay.hud.ventilationPopupVisible();
    prismDisplay.update(millis(), countdown, powerShutter.frameAt(now), remaining, values, handleDisplayKey);
    if (lampMenuOpen && !prismDisplay.buttonDown() && uint32_t(millis()-lampMenuUsedAt)>=LAMP_MENU_IDLE_MS)
      lampMenuOpen=false;
    if (oldPage!=prismDisplay.hud.page || hadPopup!=prismDisplay.hud.ventilationPopupVisible()) screenDirty=true;
    updateDisplay(now, remaining, values);
    // Send the zero frame before sleeping either panel. Recheck the physical
    // switch after display transfers in case it moved back to ON meanwhile.
    if (countdown && remaining == 0 && rawSwitchOff &&
        uint32_t(now - switchChangedAt) >= SWITCH_DEBOUNCE_MS &&
        digitalRead(POWER_SWITCH_PIN) == LOW) cutSystemPower();
  }
  const uint32_t elapsed = micros() - startedUs;
  if (elapsed > peakLoopUs) peakLoopUs = elapsed;
  if (uint32_t(now - lastReportAt) >= 1000) {
    char report[256];
    const int len = snprintf(report, sizeof(report),
        "ATMOS subhud page=%u oled=%u tft=%u CO2=%d T=%.1f RH=%.1f VOCidx=%d NOxidx=%d CDS=%u light=%u%% lamp_pwm=%u mode=%s state=%u loop_us=%lu anim=%u vent=%u alert=%u beeps=%u red=%u green=%u tx=%u last_key=%02x options=%u bat_mA=%.1f chg=%u\n",
        unsigned(prismDisplay.hud.page), unsigned(oledReady), unsigned(prismDisplay.isReady()),
        environment.scd.valid ? int(environment.scd.co2Ppm) : -1,
        environment.sht.valid ? environment.sht.temperatureC : NAN,
        environment.sht.valid ? environment.sht.humidityRh : NAN,
        environment.sgp.vocIndex ? int(environment.sgp.vocIndex) : -1,
        environment.sgp.noxIndex ? int(environment.sgp.noxIndex) : -1,
        unsigned(cdsRaw), unsigned(relativeLightPercent(displayCds)), unsigned(frontDuty),
        lampMode==LampMode::Auto ? "auto" : lampMode==LampMode::ManualOn ? "on" : "off", unsigned(powerState),
        (unsigned long)peakLoopUs, prismDisplay.hud.lastAnimationFrames, unsigned(prismDisplay.hud.ventilationPopupVisible()),
        unsigned(prismDisplay.hud.ventilationAlertActive()), unsigned(ventBeepsSent), unsigned(pageLeds.rgb[0][0]),
        unsigned(pageLeds.rgb[0][1]), unsigned(pageLedTxOk), unsigned(lastKeyMask), unsigned(prismDisplay.hud.settings),
        batteryReadingValid && powerState==PowerState::On ? batteryCurrentMa : NAN, unsigned(chargeEvidence==CHARGE_CONFIRM_SAMPLES));
    if (len > 0 && len < int(sizeof(report)) && Serial.availableForWrite() >= len)
      Serial.write((const uint8_t*)report, len);
    peakLoopUs = peakOledUs = oledDataBytes = 0;
    lastReportAt = now;
  }
  delay(prismDisplay.hud.motionActive() ? 1 : 5);
}

#pragma once

#include <Arduino.h>
#include <esp32-hal-rmt.h>

// WS2812B-2020-V6: GRB, most-significant bit first.
// Worldsemi V1.4, p.4: T0H 220..380 ns, T1H/T0L/T1L 580..1000 ns,
// data period >= 1.25 us, reset LOW > 280 us.
// https://www.world-semi.com/downloads/datasheets/en/ws2812b-2020-v6-1.0.pdf
// 20 MHz RMT: 0 = 350 ns HIGH + 950 ns LOW;
//             1 = 650 ns HIGH + 650 ns LOW. Both are 1.30 us/bit.
class WS2812V6 {
 public:
  static constexpr uint8_t COUNT = 7;
  static constexpr uint8_t DATA_PIN = 2;
  static constexpr uint32_t RMT_HZ = 20000000;
  uint8_t rgb[COUNT][3] = {};

  bool begin() {
    pinMode(DATA_PIN, OUTPUT);
    digitalWrite(DATA_PIN, LOW);
    delayMicroseconds(1000);
    ready = rmtInit(DATA_PIN, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, RMT_HZ);
    if (ready) ready = rmtSetEOT(DATA_PIN, LOW);
    return ready;
  }

  void clear() {
    for (auto& pixel : rgb) for (auto& channel : pixel) channel = 0;
  }

  bool show() {
    if (!ready) return false;
    size_t index = 0;
    for (const auto& pixel : rgb) {
      const uint8_t grb[3] = {pixel[1], pixel[0], pixel[2]};
      for (uint8_t value : grb) {
        for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
          rmt_data_t& symbol = frame[index++];
          symbol.level0 = 1;
          symbol.duration0 = (value & mask) ? 13 : 7;
          symbol.level1 = 0;
          symbol.duration1 = (value & mask) ? 13 : 19;
        }
      }
    }
    // Explicit 1 ms LOW reset in every frame, including all-black frames.
    frame[index].level0 = frame[index].level1 = 0;
    frame[index].duration0 = frame[index].duration1 = 10000;
    return rmtWrite(DATA_PIN, frame, COUNT * 24 + 1, 20);
  }

 private:
  bool ready = false;
  rmt_data_t frame[COUNT * 24 + 1] = {};
};

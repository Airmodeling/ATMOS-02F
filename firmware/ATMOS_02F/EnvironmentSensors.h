#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <SensirionGasIndexAlgorithm.h>

// Sensirion Gas Index Algorithm, default 1-second sampling interval.
// Sensirion references:
// SHT4x: https://sensirion.com/media/documents/33FD6951/6555C40E/Sensirion_Datasheet_SHT4x.pdf
// SGP41: https://sensirion.com/media/documents/5FE8673C/61E96F50/Sensirion_Gas_Sensors_Datasheet_SGP41.pdf
// SCD4x: https://sensirion.com/en/media/documents/E0F04247/631EF271/CD_DS_SCD40_SCD41_Datasheet_D1.pdf
struct ClimateReading {
  bool present = false;
  bool valid = false;
  bool error = false;
  float temperatureC = 0;
  float humidityRh = 0;
};

struct Co2Reading : ClimateReading {
  uint16_t co2Ppm = 0;
  uint32_t sequence = 0;
};

struct GasReading {
  bool present = false;
  bool valid = false;
  bool error = false;
  bool noxValid = false;
  uint16_t vocRaw = 0;
  uint16_t noxRaw = 0;
  int32_t vocIndex = 0, noxIndex = 0; // The algorithm returns zero during startup.
  uint32_t sampledAt = 0;
};

class EnvironmentSensors {
 public:
  ClimateReading sht;
  GasReading sgp;
  Co2Reading scd;

  void begin(uint32_t now) {
    bootAt = now;
    GasIndexAlgorithm_init(&vocAlgorithm,GasIndexAlgorithm_ALGORITHM_TYPE_VOC);
    GasIndexAlgorithm_init(&noxAlgorithm,GasIndexAlgorithm_ALGORITHM_TYPE_NOX);
  }

  void shutdown() {
    command(0x59, 0x3615);
    command(0x62, 0x3F86);
  }

  bool update(uint32_t now) {
    if ((uint32_t)(now - bootAt) < 200) return false;
    changed = false;
    updateSht(now);
    updateSgp(now);
    updateScd(now);
    return changed;
  }

  static uint8_t crc8(uint16_t word) {
    uint8_t crc = 0xFF;
    const uint8_t bytes[2] = {uint8_t(word >> 8), uint8_t(word)};
    for (uint8_t byte : bytes) {
      crc ^= byte;
      for (uint8_t bit = 0; bit < 8; ++bit) {
        crc = (crc & 0x80) ? uint8_t((crc << 1) ^ 0x31) : uint8_t(crc << 1);
      }
    }
    return crc;
  }

 private:
  uint32_t bootAt = 0;
  bool changed = false;
  bool shtAttempted = false;
  bool shtPending = false;
  uint32_t shtAt = 0;
  bool sgpAttempted = false;
  bool sgpRunning = false;
  bool sgpPending = false;
  bool sgpConditioning = false;
  uint32_t sgpAt = 0;
  uint32_t sgpConditionAt = 0;
  GasIndexAlgorithmParams vocAlgorithm{},noxAlgorithm{};
  uint8_t scdStage = 0;  // 0: retry, 1: stop wait, 2: poll, 3: status, 4: data
  bool scdAttempted = false;
  uint32_t scdAt = 0;

  static bool command(uint8_t address, uint16_t cmd) {
    Wire.beginTransmission(address);
    Wire.write(uint8_t(cmd >> 8));
    Wire.write(uint8_t(cmd));
    return Wire.endTransmission() == 0;
  }

  static bool readWords(uint8_t address, uint16_t* words, uint8_t count) {
    if (Wire.requestFrom(address, size_t(count) * 3, true) != size_t(count) * 3) {
      return false;
    }
    for (uint8_t i = 0; i < count; ++i) {
      const uint16_t high = Wire.read();
      const uint16_t word = (high << 8) | uint16_t(Wire.read());
      const uint8_t crc = uint8_t(Wire.read());
      if (crc8(word) != crc) {
        while (Wire.available()) Wire.read();
        return false;
      }
      words[i] = word;
    }
    return true;
  }

  void updateSht(uint32_t now) {
    if (shtPending) {
      if ((uint32_t)(now - shtAt) < 10) return;
      shtPending = false;
      uint16_t words[2];
      sht.valid = readWords(0x44, words, 2);
      sht.error = !sht.valid;
      if (sht.valid) {
        sht.temperatureC = -45.0f + 175.0f * words[0] / 65535.0f;
        sht.humidityRh = -6.0f + 125.0f * words[1] / 65535.0f;
        if (sht.humidityRh < 0) sht.humidityRh = 0;
        if (sht.humidityRh > 100) sht.humidityRh = 100;
      }
      changed = true;
      return;
    }
    if (shtAttempted && (uint32_t)(now - shtAt) < 1000) return;
    shtAttempted = true;
    shtAt = now;
    Wire.beginTransmission(0x44);
    Wire.write(uint8_t(0xFD));  // High precision, heater off.
    sht.present = Wire.endTransmission() == 0;
    shtPending = sht.present;
    if (!sht.present) {
      sht.valid = false;
      sht.error = true;
    }
    changed = true;
  }

  void sgpFailed(uint32_t now) {
    command(0x59, 0x3615);  // End hotplate operation before retrying.
    sgp.valid = false;
    sgp.noxValid = false;
    sgp.vocIndex = sgp.noxIndex = 0;
    GasIndexAlgorithm_reset(&vocAlgorithm);
    GasIndexAlgorithm_reset(&noxAlgorithm);
    sgp.error = true;
    sgpRunning = false;
    sgpPending = false;
    sgpAt = now;
    changed = true;
  }

  void updateSgp(uint32_t now) {
    if (sgpPending) {
      if ((uint32_t)(now - sgpAt) < 50) return;
      sgpPending = false;
      uint16_t words[2];
      if (!readWords(0x59, words, sgpConditioning ? 1 : 2)) {
        sgpFailed(now);
        return;
      }
      sgp.vocRaw = words[0];
      if (sgp.valid && uint32_t(now-sgp.sampledAt)>2000) {
        GasIndexAlgorithm_reset(&vocAlgorithm);
        GasIndexAlgorithm_reset(&noxAlgorithm);
      }
      sgp.sampledAt = now;
      GasIndexAlgorithm_process(&vocAlgorithm,words[0],&sgp.vocIndex);
      sgp.valid = true;
      sgp.error = false;
      sgp.noxValid = !sgpConditioning;
      if (sgp.noxValid) {
        sgp.noxRaw = words[1];
        GasIndexAlgorithm_process(&noxAlgorithm,words[1],&sgp.noxIndex);
      }
      changed = true;
      return;
    }
    if (sgpAttempted && (uint32_t)(now - sgpAt) < 1000) return;
    sgpAttempted = true;
    if (!sgpRunning) {
      // Also handles re-uploading while the sensor itself stays powered.
      sgp.present = command(0x59, 0x3615);
      sgpAt = now;
      if (!sgp.present) {
        sgpFailed(now);
        return;
      }
      sgpRunning = true;
      sgp.error = false;
      sgpConditionAt = now + 1000;  // First conditioning command is next poll.
      sgpConditioning = true;
      sgp.valid = false;
      changed = true;
      return;
    }
    // Stay below the manufacturer's 10 s conditioning maximum, allowing for
    // display transfers. Keep this scheduler running during the OFF countdown.
    sgpConditioning = sgpConditioning && (uint32_t)(now - sgpConditionAt) < 9000;
    Wire.beginTransmission(0x59);
    Wire.write(uint8_t(0x26));
    Wire.write(uint8_t(sgpConditioning ? 0x12 : 0x19));
    // Use the most recent valid SHT41 reading, or the SGP41 defaults.
    const uint16_t compensation[2] = {
      sht.valid ? uint16_t(sht.humidityRh * 65535.f / 100.f + .5f) : uint16_t(0x8000),
      sht.valid ? uint16_t((sht.temperatureC + 45.f) * 65535.f / 175.f + .5f) : uint16_t(0x6666)};
    for (uint16_t word : compensation) {
      Wire.write(uint8_t(word >> 8));
      Wire.write(uint8_t(word));
      Wire.write(crc8(word));
    }
    sgpAt = now;
    if (Wire.endTransmission() != 0) {
      sgp.present = false;
      sgpFailed(now);
      return;
    }
    sgpPending = true;
  }

  void scdFailed(uint32_t now) {
    scd.valid = false;
    scd.error = true;
    scdStage = 0;
    scdAt = now;
    changed = true;
  }

  void updateScd(uint32_t now) {
    if ((uint32_t)(now - bootAt) < 1100) return;
    if (scdStage == 0) {
      if (scdAttempted && (uint32_t)(now - scdAt) < 5000) return;
      scdAttempted = true;
      scdAt = now;
      scd.present = command(0x62, 0x3F86);
      if (!scd.present) {
        scdFailed(now);
        return;
      }
      scd.error = false;
      scdStage = 1;
      changed = true;
    } else if (scdStage == 1) {
      if ((uint32_t)(now - scdAt) < 500) return;
      if (!command(0x62, 0x21B1)) {
        scdFailed(now);
        return;
      }
      scdAt = now;
      scdStage = 2;
    } else if (scdStage == 2) {
      if ((uint32_t)(now - scdAt) < 1000) return;
      if (!command(0x62, 0xE4B8)) {
        scdFailed(now);
        return;
      }
      scdAt = now;
      scdStage = 3;
    } else if (scdStage == 3) {
      if ((uint32_t)(now - scdAt) < 2) return;
      uint16_t status;
      if (!readWords(0x62, &status, 1)) {
        scdFailed(now);
        return;
      }
      scdAt = now;
      if ((status & 0x07FF) == 0) {
        scdStage = 2;
      } else if (command(0x62, 0xEC05)) {
        scdStage = 4;
      } else {
        scdFailed(now);
      }
    } else {
      if ((uint32_t)(now - scdAt) < 2) return;
      uint16_t words[3];
      if (!readWords(0x62, words, 3)) {
        scdFailed(now);
        return;
      }
      if (words[0] != 0) {
        scd.co2Ppm = words[0];
        ++scd.sequence;
        scd.temperatureC = -45.0f + 175.0f * words[1] / 65535.0f;
        scd.humidityRh = 100.0f * words[2] / 65535.0f;
        scd.valid = true;
        scd.error = false;
        changed = true;
      }
      scdAt = now;
      scdStage = 2;
    }
  }
};

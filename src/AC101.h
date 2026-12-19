#pragma once
#include <Arduino.h>
#include <Wire.h>

// Minimal AC101 I2C driver for Ai-Thinker ESP32-A1S (address 0x1A)
class AC101 {
public:
  bool begin(TwoWire &wire = Wire, uint8_t addr = 0x1A);
  void setVolumeSpeaker(uint8_t vol);   // 0..31
  void setVolumeHeadphone(uint8_t vol); // 0..63

private:
  TwoWire *_wire = &Wire;
  uint8_t _addr = 0x1A;
  bool writeReg(uint8_t reg, uint16_t val);
  uint16_t readReg(uint8_t reg);
};

#include "AC101.h"

#define AC101_CHIP_AUDIO_RS   0x00
#define AC101_PLL_CTRL1       0x01
#define AC101_PLL_CTRL2       0x02
#define AC101_SYSCLK_CTRL     0x03
#define AC101_MOD_CLK_ENA     0x04
#define AC101_MOD_RST_CTRL    0x05
#define AC101_I2S_SR_CTRL     0x06
#define AC101_I2S1LCK_CTRL    0x10
#define AC101_I2S1_SDOUT_CTRL 0x11
#define AC101_I2S1_SDIN_CTRL  0x12
#define AC101_I2S1_MXR_SRC    0x13
#define AC101_DAC_DIG_CTRL    0x48
#define AC101_DAC_VOL_CTRL    0x49
#define AC101_DAC_MXR_SRC     0x4C
#define AC101_OMIXER_DACA_CTRL 0x53
#define AC101_OMIXER_SR       0x54
#define AC101_HPOUT_CTRL      0x56
#define AC101_SPKOUT_CTRL     0x58

bool AC101::writeReg(uint8_t reg, uint16_t val) {
  _wire->beginTransmission(_addr);
  _wire->write(reg);
  _wire->write((uint8_t)((val >> 8) & 0xFF));
  _wire->write((uint8_t)(val & 0xFF));
  return (_wire->endTransmission() == 0);
}

uint16_t AC101::readReg(uint8_t reg) {
  _wire->beginTransmission(_addr);
  _wire->write(reg);
  if (_wire->endTransmission(false) != 0) return 0xFFFF;
  _wire->requestFrom(_addr, (uint8_t)2);
  if (_wire->available() < 2) return 0xFFFF;
  uint16_t val = ((uint16_t)_wire->read()) << 8;
  val |= _wire->read();
  return val;
}

bool AC101::begin(TwoWire &wire, uint8_t addr) {
  _wire = &wire;
  _addr = addr;

  _wire->beginTransmission(_addr);
  if (_wire->endTransmission() != 0) {
    return false;
  }

  // Soft reset
  writeReg(AC101_CHIP_AUDIO_RS, 0x0123);
  delay(100);

  // Speaker off during init
  writeReg(AC101_SPKOUT_CTRL, 0xE880);

  // Enable PLL from BCLK/MCLK
  writeReg(AC101_PLL_CTRL1, 0x014F);
  writeReg(AC101_PLL_CTRL2, 0x8600);

  // Clocking system
  writeReg(AC101_SYSCLK_CTRL, 0x8B08);
  writeReg(AC101_MOD_CLK_ENA, 0x800C);
  writeReg(AC101_MOD_RST_CTRL, 0x800C);

  // 44.1 kHz, I2S slave, 16-bit, standard I2S format
  writeReg(AC101_I2S_SR_CTRL, 0x7000);
  writeReg(AC101_I2S1LCK_CTRL, 0x8850); // Slave, BCLK_DIV=8, LRCK_DIV=32, 16-bit, I2S
  writeReg(AC101_I2S1_SDOUT_CTRL, 0xC000);
  writeReg(AC101_I2S1_SDIN_CTRL, 0xC000);
  writeReg(AC101_I2S1_MXR_SRC, 0x2200);

  // DAC Path Configuration
  writeReg(AC101_DAC_MXR_SRC, 0xCC00);
  writeReg(AC101_DAC_DIG_CTRL, 0x8000);
  writeReg(AC101_DAC_VOL_CTRL, 0xA0A0);
  writeReg(AC101_OMIXER_SR, 0x0081);
  writeReg(AC101_OMIXER_DACA_CTRL, 0xFF80);
  delay(50);

  // Enable Headphone & Speaker outputs
  writeReg(AC101_HPOUT_CTRL, 0xFBC0);
  setVolumeHeadphone(55);
  writeReg(AC101_SPKOUT_CTRL, 0xEABD);
  delay(10);
  setVolumeSpeaker(28);
  return true;
}

void AC101::setVolumeHeadphone(uint8_t vol) {
  if (vol > 63) vol = 63;
  uint16_t val = readReg(AC101_HPOUT_CTRL);
  val &= ~(63 << 4);
  val |= ((uint16_t)vol << 4);
  writeReg(AC101_HPOUT_CTRL, val);
}

void AC101::setVolumeSpeaker(uint8_t vol) {
  if (vol > 31) vol = 31;
  uint16_t val = readReg(AC101_SPKOUT_CTRL);
  val &= ~31;
  val |= vol;
  writeReg(AC101_SPKOUT_CTRL, val);
}

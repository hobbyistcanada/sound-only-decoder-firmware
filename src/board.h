// Pin map of the HO DCC sound decoder board (ESP32-C3FH4), taken from the
// KiCad netlist. A breadboard copy (ESP32-C3 dev board + MAX98357A breakout
// + optional W25Q128 module) should use the same GPIOs.
#pragma once

// DCC input: RAIL_A -> 33k (R14) -> GPIO3, 10k (R15) to GND, BAT54S (D4)
// clamps to GND / 3V3. GPIO3 sees one rail against the bridge negative, so
// it is high for one half of every DCC bit and low for the other.
// Note: with this divider the high level is (Vtrack + 0.7) * 10/43, so it
// reaches the ESP32-C3 VIH (2.5 V) from about 10.5 V track voltage.
constexpr int PIN_DCC_IN = 3;

// MAX98357A (U2), GAIN_SLOT not connected = 9 dB gain.
constexpr int PIN_I2S_DIN = 6;
constexpr int PIN_I2S_BCLK = 7;
constexpr int PIN_I2S_LRC = 10;
// AMP_EN -> 100k (R16) -> SD_MODE. With the amp's internal 100k pull-down,
// high = 1.65 V = "left channel" mode, low = shutdown. The firmware sends
// the same sample on left and right, so a breakout board (which mixes L+R)
// plays it too.
constexpr int PIN_AMP_EN = 21;

// Service mode ACK: GPIO20 -> 1k (R11) -> 2N7002 (Q1, 100k gate pull-down)
// switching 2x 330R (R13 || R17 = 165R) across the rectified track voltage:
// ~85 mA at 14 V. Never hold it longer than the 6 ms pulse (each 0805
// resistor sees ~0.6 W while on).
constexpr int PIN_ACK = 20;
constexpr uint32_t ACK_PULSE_US = 6000;

// W25Q128JVSIQ (U3), 16 MB, on general purpose SPI through the GPIO matrix
// (it is NOT the boot flash; the ESP32-C3FH4 boots from its own 4 MB).
// /WP and /HOLD are tied to 3V3, CS has a 10k pull-up (R7).
constexpr int PIN_FLASH_MISO = 0;  // FLASH_DO
constexpr int PIN_FLASH_CS = 1;
constexpr int PIN_FLASH_SCK = 4;
constexpr int PIN_FLASH_MOSI = 5;  // FLASH_DI
constexpr uint32_t FLASH_SPI_HZ = 20000000;

// Audio
constexpr uint32_t AUDIO_RATE = 22050;         // mixer and sound packs
constexpr uint32_t I2S_RATE = AUDIO_RATE * 2;  // the MAX98357A does not support 22.05 kHz

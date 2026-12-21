// Where the sound pack lives: the W25Q128 on the decoder board, or the
// 'sounds' partition of the ESP32-C3's internal flash on a dev board.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "SoundPack.h"

class WritableStorage : public Storage {
 public:
  virtual bool erase(uint32_t addr, uint32_t len) = 0;  // len multiple of eraseSize()
  virtual bool write(uint32_t addr, const void* src, uint32_t len) = 0;
  virtual uint32_t eraseSize() const = 0;
  virtual const char* name() const = 0;
  virtual void beginWrite() {}
  virtual void endWrite() {}
};

class SpiFlashStorage : public WritableStorage {
 public:
  bool begin();  // true if a W25Qxx answers
  uint32_t jedecId() const { return id_; }
  bool read(uint32_t addr, void* dst, uint32_t len) override;
  uint32_t size() const override { return size_; }
  bool erase(uint32_t addr, uint32_t len) override;
  bool write(uint32_t addr, const void* src, uint32_t len) override;
  uint32_t eraseSize() const override { return 65536; }
  const char* name() const override { return "W25Q128 (external SPI flash)"; }

 private:
  void cmd(uint8_t c);
  void writeEnable();
  bool waitReady(uint32_t timeoutMs);
  SPIClass spi_{FSPI};
  SemaphoreHandle_t lock_ = nullptr;
  uint32_t id_ = 0, size_ = 0;
};

class PartitionStorage : public WritableStorage {
 public:
  bool begin();  // true if the 'sounds' partition exists
  bool read(uint32_t addr, void* dst, uint32_t len) override;
  uint32_t size() const override;
  bool erase(uint32_t addr, uint32_t len) override;
  bool write(uint32_t addr, const void* src, uint32_t len) override;
  uint32_t eraseSize() const override { return 4096; }
  const char* name() const override { return "internal flash partition 'sounds'"; }
  void beginWrite() override;
  void endWrite() override;

 private:
  void map();
  const void* part_ = nullptr;  // const esp_partition_t*
  const uint8_t* mapped_ = nullptr;
  uint32_t mapHandle_ = 0;
};

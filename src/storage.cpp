#include "storage.h"
#include <esp_partition.h>
#if __has_include(<spi_flash_mmap.h>)
#include <spi_flash_mmap.h>
#else
#include <esp_spi_flash.h>
#endif
#include "board.h"

// ------------------------------------------------------------ W25Q128 driver

namespace {
constexpr uint8_t W_READ = 0x03, W_PP = 0x02, W_WREN = 0x06, W_RDSR = 0x05,
                  W_BE64 = 0xD8, W_JEDEC = 0x9F, W_WAKE = 0xAB;
// Serialises the audio task (reads) and the uploader (erase / write).
struct Txn {
  SemaphoreHandle_t m;
  SPIClass& spi;
  Txn(SemaphoreHandle_t x, SPIClass& s) : m(x), spi(s) {
    xSemaphoreTake(m, portMAX_DELAY);
    spi.beginTransaction(SPISettings(FLASH_SPI_HZ, MSBFIRST, SPI_MODE0));
  }
  ~Txn() {
    spi.endTransaction();
    xSemaphoreGive(m);
  }
};
}  // namespace

void SpiFlashStorage::cmd(uint8_t c) {
  digitalWrite(PIN_FLASH_CS, LOW);
  spi_.transfer(c);
  digitalWrite(PIN_FLASH_CS, HIGH);
}

bool SpiFlashStorage::begin() {
  lock_ = xSemaphoreCreateMutex();
  pinMode(PIN_FLASH_CS, OUTPUT);
  digitalWrite(PIN_FLASH_CS, HIGH);
  spi_.begin(PIN_FLASH_SCK, PIN_FLASH_MISO, PIN_FLASH_MOSI, -1);
  spi_.beginTransaction(SPISettings(FLASH_SPI_HZ, MSBFIRST, SPI_MODE0));
  cmd(W_WAKE);  // release from power-down, harmless otherwise
  delayMicroseconds(50);
  digitalWrite(PIN_FLASH_CS, LOW);
  spi_.transfer(W_JEDEC);
  id_ = uint32_t(spi_.transfer(0)) << 16;
  id_ |= uint32_t(spi_.transfer(0)) << 8;
  id_ |= spi_.transfer(0);
  digitalWrite(PIN_FLASH_CS, HIGH);
  spi_.endTransaction();
  // EF = Winbond (other 25-series parts work too). Capacity code: 2^n bytes.
  const uint8_t cap = id_ & 0xFF;
  if (id_ == 0 || id_ == 0xFFFFFF || cap < 0x14 || cap > 0x19) {
    spi_.end();
    size_ = 0;
    return false;
  }
  size_ = 1u << cap;  // 0x18 -> 16 MB
  return true;
}

bool SpiFlashStorage::read(uint32_t addr, void* dst, uint32_t len) {
  if (!size_ || addr + len > size_) return false;
  Txn t(lock_, spi_);
  digitalWrite(PIN_FLASH_CS, LOW);
  spi_.transfer(W_READ);
  spi_.transfer(uint8_t(addr >> 16));
  spi_.transfer(uint8_t(addr >> 8));
  spi_.transfer(uint8_t(addr));
  spi_.transferBytes(nullptr, static_cast<uint8_t*>(dst), len);
  digitalWrite(PIN_FLASH_CS, HIGH);
  return true;
}

void SpiFlashStorage::writeEnable() { cmd(W_WREN); }

bool SpiFlashStorage::waitReady(uint32_t timeoutMs) {
  const uint32_t t0 = millis();
  for (;;) {
    digitalWrite(PIN_FLASH_CS, LOW);
    spi_.transfer(W_RDSR);
    const uint8_t sr = spi_.transfer(0);
    digitalWrite(PIN_FLASH_CS, HIGH);
    if (!(sr & 1)) return true;
    if (millis() - t0 > timeoutMs) return false;
    delayMicroseconds(100);
  }
}

bool SpiFlashStorage::erase(uint32_t addr, uint32_t len) {
  if (!size_ || (addr % 65536) || addr + len > size_) return false;
  Txn t(lock_, spi_);
  for (uint32_t a = addr; a < addr + len; a += 65536) {
    writeEnable();
    digitalWrite(PIN_FLASH_CS, LOW);
    spi_.transfer(W_BE64);
    spi_.transfer(uint8_t(a >> 16));
    spi_.transfer(uint8_t(a >> 8));
    spi_.transfer(uint8_t(a));
    digitalWrite(PIN_FLASH_CS, HIGH);
    if (!waitReady(3000)) return false;  // datasheet max 2 s
  }
  return true;
}

bool SpiFlashStorage::write(uint32_t addr, const void* src, uint32_t len) {
  if (!size_ || addr + len > size_) return false;
  Txn t(lock_, spi_);
  const uint8_t* p = static_cast<const uint8_t*>(src);
  while (len) {
    uint32_t n = 256 - (addr & 255);  // stay inside one page
    if (n > len) n = len;
    writeEnable();
    digitalWrite(PIN_FLASH_CS, LOW);
    spi_.transfer(W_PP);
    spi_.transfer(uint8_t(addr >> 16));
    spi_.transfer(uint8_t(addr >> 8));
    spi_.transfer(uint8_t(addr));
    spi_.writeBytes(p, n);
    digitalWrite(PIN_FLASH_CS, HIGH);
    if (!waitReady(10)) return false;  // page program max 3 ms
    addr += n;
    p += n;
    len -= n;
  }
  return true;
}

// ------------------------------------------------- internal flash partition

static const esp_partition_t* P(const void* p) { return static_cast<const esp_partition_t*>(p); }

bool PartitionStorage::begin() {
  part_ = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "sounds");
  if (!part_) return false;
  map();
  return true;
}

void PartitionStorage::map() {
  const void* ptr = nullptr;
  spi_flash_mmap_handle_t h;
  if (esp_partition_mmap(P(part_), 0, P(part_)->size, SPI_FLASH_MMAP_DATA, &ptr, &h) == ESP_OK) {
    mapped_ = static_cast<const uint8_t*>(ptr);
    mapHandle_ = h;
  } else {
    mapped_ = nullptr;  // fall back to esp_partition_read
  }
}

uint32_t PartitionStorage::size() const { return part_ ? P(part_)->size : 0; }

bool PartitionStorage::read(uint32_t addr, void* dst, uint32_t len) {
  if (!part_ || addr + len > size()) return false;
  if (mapped_) {
    memcpy(dst, mapped_ + addr, len);
    return true;
  }
  return esp_partition_read(P(part_), addr, dst, len) == ESP_OK;
}

void PartitionStorage::beginWrite() {
  if (mapped_) {
    spi_flash_munmap(mapHandle_);
    mapped_ = nullptr;
  }
}

void PartitionStorage::endWrite() { map(); }

bool PartitionStorage::erase(uint32_t addr, uint32_t len) {
  return part_ && esp_partition_erase_range(P(part_), addr, len) == ESP_OK;
}

bool PartitionStorage::write(uint32_t addr, const void* src, uint32_t len) {
  return part_ && esp_partition_write(P(part_), addr, src, len) == ESP_OK;
}

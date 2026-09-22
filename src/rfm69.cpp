#include "rfm69.h"
#include <SPI.h>

#ifndef RFM69_SPI_BUS
#define RFM69_SPI_BUS VSPI
#endif

#ifndef RFM69_SS
#define RFM69_SS 5
#endif

#define SPI_CLK 1000000

static SPIClass *my_spi = NULL;

static const uint8_t mxCRC8_table[256] = {
  0, 94, 188, 226, 97, 63, 221, 131, 194, 156, 126, 32, 163, 253, 31, 65,
  157, 195, 33, 127, 252, 162, 64, 30, 95, 1, 227, 189, 62, 96, 130, 220,
  35, 125, 159, 193, 66, 28, 254, 160, 225, 191, 93, 3, 128, 222, 60, 98,
  190, 224, 2, 92, 223, 129, 99, 61, 124, 34, 192, 158, 29, 67, 161, 255,
  70, 24, 250, 164, 39, 121, 155, 197, 132, 218, 56, 102, 229, 187, 89, 7,
  219, 133, 103, 57, 186, 228, 6, 88, 25, 71, 165, 251, 120, 38, 196, 154,
  101, 59, 217, 135, 4, 90, 184, 230, 167, 249, 27, 69, 198, 152, 122, 36,
  248, 166, 68, 26, 153, 199, 37, 123, 58, 100, 134, 216, 91, 5, 231, 185,
  140, 210, 48, 110, 237, 179, 81, 15, 78, 16, 242, 172, 47, 113, 147, 205,
  17, 79, 173, 243, 112, 46, 204, 146, 211, 141, 111, 49, 178, 236, 14, 80,
  175, 241, 19, 77, 206, 144, 114, 44, 109, 51, 209, 143, 12, 82, 176, 238,
  50, 108, 142, 208, 83, 13, 239, 177, 240, 174, 76, 18, 145, 207, 45, 115,
  202, 148, 118, 40, 171, 245, 23, 73, 8, 86, 180, 234, 105, 55, 213, 139,
  87, 9, 235, 181, 54, 104, 138, 212, 149, 203, 41, 119, 244, 170, 72, 22,
  233, 183, 85, 11, 136, 214, 52, 106, 43, 117, 151, 201, 74, 20, 246, 168,
  116, 42, 200, 150, 21, 75, 169, 247, 182, 232, 10, 84, 215, 137, 107, 53};

static uint8_t calc_crc8(uint8_t* dat, unsigned len) {
  uint8_t curr_crc = 0;
  for (unsigned i = 0; i < len; i++) {
    curr_crc = mxCRC8_table[dat[i] ^ curr_crc];
  }
  return curr_crc;
}

static uint8_t rfm69_read_register(uint8_t addr) {
  uint8_t rx_data = 0;
  if (my_spi) {
    my_spi->beginTransaction(SPISettings(SPI_CLK, MSBFIRST, SPI_MODE0));
    digitalWrite(RFM69_SS, 0);
    my_spi->transfer(addr & 0x7F);
    rx_data = my_spi->transfer(0x00);
    digitalWrite(RFM69_SS, 1);
    my_spi->endTransaction();
  }
  return rx_data;
}

static void rfm69_write_register(uint8_t addr, uint8_t val) {
  if (my_spi) {
    my_spi->beginTransaction(SPISettings(SPI_CLK, MSBFIRST, SPI_MODE0));
    digitalWrite(RFM69_SS, 0);
    my_spi->transfer(addr | 0x80);
    my_spi->transfer(val);
    digitalWrite(RFM69_SS, 1);
    my_spi->endTransaction();
  }
}

static void rfm69_write_fifo(uint8_t len, uint8_t *vals) {
  if (my_spi) {
    my_spi->beginTransaction(SPISettings(SPI_CLK, MSBFIRST, SPI_MODE0));
    digitalWrite(RFM69_SS, 0);
    my_spi->transfer(0x80);
    for (uint8_t i = 0; i < len; i++) {
      my_spi->transfer(vals[i]);
    }
    digitalWrite(RFM69_SS, 1);
    my_spi->endTransaction();
  }
}

static void rfm69_read_fifo(uint8_t len, uint8_t *vals) {
  if (my_spi) {
    my_spi->beginTransaction(SPISettings(SPI_CLK, MSBFIRST, SPI_MODE0));
    digitalWrite(RFM69_SS, 0);
    my_spi->transfer(0x00);
    for (uint8_t i = 0; i < len; i++) {
      vals[i] = my_spi->transfer(0x00);
    }
    digitalWrite(RFM69_SS, 1);
    my_spi->endTransaction();
  }
}

bool rfm69_setup() {
  my_spi = new SPIClass(RFM69_SPI_BUS);
  my_spi->begin();
  pinMode(RFM69_SS, OUTPUT);
  digitalWrite(RFM69_SS, 1);

  rfm69_write_register(0x02, 0x02); // RegDataModul - Packet Mode, FSK, Gaussian filter BT = 0.5
  rfm69_write_register(0x03, 0x1a); // RegBitrateMsb
  rfm69_write_register(0x04, 0x0b); // RegBitrateLsb - 4800bps (register val = fosc(32MHz)/4800)
  rfm69_write_register(0x05, 0x00); // RegFdevMsb
  //rfm69_write_register(0x06, 0x52); // RegFdevLsb - 5kHz (register val = 5kHz / fstep(61Hz))
  rfm69_write_register(0x06, 0xA4); // RegFdevLsb - 10kHz (register val = 10kHz / fstep(61Hz))
  rfm69_write_register(0x07, 0xE7); // RegFrfMsb E7
  rfm69_write_register(0x08, 0x96); // RegFrfMid 96
  rfm69_write_register(0x09, 0xE9); // RegFrfLsb E9 - calibrated for 926.362MHz TX, E796E9
  rfm69_write_register(0x11, 0x82); // RegPaLevel - Pa0On, -16dBm
  rfm69_write_register(0x12, 0x09); // RegPaRamp - 40us, default
  rfm69_write_register(0x13, 0x1A); // RegOcp - Enabled, 95mA, default
  rfm69_write_register(0x18, 0x00); // RegLna - LNA input 50 ohm, AGC on
  rfm69_write_register(0x19, 0x4C); // RegRxBw - DccFreq 010b=4%, RxBwMant=01b, RxBwExp=4, RxBw=25KHz
  rfm69_write_register(0x2C, 0x00); // RegPreambleMsb
  rfm69_write_register(0x2D, 0x0C); // RegPreambleLsb - 12 bytes
  rfm69_write_register(0x2E, 0x98); // RegSyncConfig - 4 bytes sync, sync enabled, 0 errors allowed
  rfm69_write_register(0x2F, 'C'); // RegSyncValue1
  rfm69_write_register(0x30, 'a'); // RegSyncValue2
  rfm69_write_register(0x31, 'v'); // RegSyncValue3
  rfm69_write_register(0x32, 'i'); // RegSyncValue4
  rfm69_write_register(0x37, 0x24); // RegPacketConfig1 - Manchester encode, no CRC check, payload ready if CRC fails
  rfm69_write_register(0x38, 11);   // RegPayloadLength - 11 bytes
  rfm69_write_register(0x3C, 10);   // RegFifoThresh - trigger at fifo level 10

  return true;
}

int cavi_sendmsg(uint32_t netid, uint32_t devid, uint8_t msg) {
  uint8_t msgData[11];

  msgData[0] = netid >> 24;
  msgData[1] = netid >> 16;
  msgData[2] = netid >> 8;
  msgData[3] = netid;
  msgData[4] = msg;
  msgData[5] = ~msg;
  msgData[6] = calc_crc8(msgData, 6);
  msgData[7] = devid >> 24;
  msgData[8] = devid >> 16;
  msgData[9] = devid >> 8;
  msgData[10] = devid;

  rfm69_write_register(0x01, 0x0C);

  for (int j = 0; j < 1000; j++) {
    if (rfm69_read_register(0x27) & (1 << 5)) {
      break;
    }
    delay(1);
  }

  if (rfm69_read_register(0x27) & (1 << 5)) {
    for (int i = 0; i < 210; i++) {
      rfm69_write_fifo(sizeof(msgData), msgData);
      for (int j = 0; j < 1000; j++) {
        if (rfm69_read_register(0x28) & (1 << 3)) {
          break;
        }
        delay(1);
      }
      if (!(rfm69_read_register(0x28) & (1 << 3))) {
        return -2 - i;
      }
    }
    rfm69_write_register(0x01, 0x04);
    return 0;
  }

  return -1;
}

void cavi_enable_rx() {
  rfm69_write_register(0x01, 0x10);
}

void cavi_disable_rx() {
  rfm69_write_register(0x01, 0x04);
}

int cavi_try_rxmsg(uint32_t *netid, uint32_t *devid, uint8_t *msg) {
  uint8_t msgData[11];

  if (rfm69_read_register(0x28) & (1 << 2)) {
    rfm69_read_fifo(11, msgData);

    *netid = (msgData[0] << 24) | (msgData[1] << 16) | (msgData[2] << 8) | msgData[3];
    *msg = msgData[4];
    *devid = (msgData[7] << 24) | (msgData[8] << 16) | (msgData[9] << 8) | msgData[10];

    if (((msgData[4] ^ msgData[5]) & 0xFF) != 0xFF) {
      return -1;
    }
    if (msgData[6] != calc_crc8(msgData, 6)) {
      return -2;
    }

    return 1;
  }
  return 0;
}

const char *cavi_msgtostr(uint8_t msg) {
  switch (msg) {
    case 0x80: return "pairing";
    case 0x40: return "test";
    case 0x20: return "alarm";
    case 0x10: return "warning";
    case 0x08: return "battery low";
    case 0x04: return "mute";
    case 0x02: return "unknown 0x02";
    case 0x01: return "unknown 0x01";
    default: return "unknown";
  }
}

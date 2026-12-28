// PC test, no board needed: see "Tests" in README.md
#include "EvseProtocol.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <vector>

using namespace EvseProtocol;

static const uint32_t SERIAL_NO = 1234567890;

static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

// A reply as the charger's logger sends it
static std::vector<uint8_t> reply(const std::vector<uint16_t> &regs,
                                  uint16_t seq) {
  std::vector<uint8_t> f(HEADER_LEN + REPLY_PREFIX, 0);
  size_t mb = f.size(), payload = REPLY_PREFIX + 3 + regs.size() * 2 + 2;
  f[0] = 0xA5;
  f[1] = payload & 0xFF;
  f[2] = payload >> 8;
  f[3] = 0x10;
  f[4] = 0x15;
  f[5] = seq & 0xFF;
  for (int i = 0; i < 4; i++)
    f[7 + i] = SERIAL_NO >> (8 * i);
  f.push_back(EVSE_REPLY_ID);
  f.push_back(0x03);
  f.push_back(regs.size() * 2);
  for (uint16_t r : regs) {
    f.push_back(r >> 8);
    f.push_back(r & 0xFF);
  }
  uint16_t crc = crc16(&f[mb], f.size() - mb);
  f.push_back(crc & 0xFF);
  f.push_back(crc >> 8);
  f.push_back(checksum(&f[1], f.size() - 1));
  f.push_back(0x15);
  return f;
}

int main() {
  // Recorded while an ID.4 was charging with a 9000 W limit; the charger's
  // identity (registers 2-6 and 9) is blanked
  const std::vector<uint16_t> charging = {
      2308, 1,    0,    0,    0,    0,   0,   49187, 0,    0,    6,
      0,    0,    0,    0,    6667, 7181, 3878, 9000, 1,   0,    0,
      9000, 0,    0,    216,  228,  240, 264, 17476, 0,    0,    0,
      0,    284,  27,   11,   0,    270, 275, 284,   2226, 2230, 2255,
      2246, 2222, 2242, 123,  126,  129, 0,   0,     0,    0,    0,
      0,    22000, 416, 0,    0,    2665, 1820, 0,   27393};
  assert(charging.size() == EVSE_REG_COUNT);

  uint16_t regs[EVSE_REG_COUNT];
  const std::vector<uint8_t> good = reply(charging, 0x1234);
  assert(good.size() == 160 && frameLength(good.data()) == 160);
  assert(parseRead(good.data(), good.size(), SERIAL_NO, 0x1234, regs,
                   EVSE_REG_COUNT));

  EvseData e = decode(regs);
  assert(e.state == EVSE_STATE_CHARGING && e.power == 8290);
  assert(e.powerLimit == 9000 && e.sessionLimit == 9000);
  assert(near(e.current[0], 12.3f) && near(e.inputVolt[2], 225.5f));
  assert(near(e.energyToday, 2.7f) && e.energyTotal == 284);
  assert(e.relayTemp[0] == 18 && e.relayTemp[1] == 18);

  // Wrong sequence or serial, and any single damaged byte that is checked
  assert(!parseRead(good.data(), good.size(), SERIAL_NO, 0x1235, regs,
                    EVSE_REG_COUNT));
  assert(!parseRead(good.data(), good.size(), SERIAL_NO + 1, 0x1234, regs,
                    EVSE_REG_COUNT));
  assert(!parseRead(good.data(), good.size() - 1, SERIAL_NO, 0x1234, regs,
                    EVSE_REG_COUNT));
  for (size_t i = 0; i < good.size(); i++) {
    std::vector<uint8_t> bad = good;
    bad[i] ^= 0x01;
    assert(!parseRead(bad.data(), bad.size(), SERIAL_NO, 0x1234, regs,
                      EVSE_REG_COUNT));
  }

  // Known-good Modbus request bytes, and a valid V5 envelope
  uint8_t req[READ_REQUEST_LEN];
  buildRead(req, SERIAL_NO, 0x1234, 0, EVSE_REG_COUNT);
  const uint8_t modbus[] = {0x03, 0x03, 0x00, 0x00, 0x00, 0x40, 0x45, 0xD8};
  assert(!memcmp(req + HEADER_LEN + REQUEST_PREFIX, modbus, sizeof(modbus)));
  assert(frameLength(req) == sizeof(req) && req[sizeof(req) - 1] == 0x15);
  assert(req[sizeof(req) - 2] == checksum(req + 1, sizeof(req) - 3));

  puts("EVSE protocol tests passed");
}

#pragma once
#include "EvseData.h"
#include "config_evse.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Modbus RTU wrapped in Solarman V5 frames, and the charger's register map.
// Plain C++ without Arduino or network calls, so it also runs in the PC test
// (test/test_evse).
namespace EvseProtocol {

constexpr size_t HEADER_LEN = 11;       // start, length, control, sequence, SN
constexpr size_t REQUEST_PREFIX = 15;   // before the Modbus frame
constexpr size_t REPLY_PREFIX = 14;     // before the Modbus frame
constexpr size_t TRAILER_LEN = 2;       // checksum, end
constexpr size_t READ_REQUEST_LEN = HEADER_LEN + REQUEST_PREFIX + 8 + TRAILER_LEN;
constexpr size_t MAX_FRAME = 256;

inline uint16_t crc16(const uint8_t *d, size_t len) {
  uint16_t crc = 0xFFFF;
  while (len--) {
    crc ^= *d++;
    for (int i = 0; i < 8; i++)
      crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
  }
  return crc;
}

inline uint8_t checksum(const uint8_t *d, size_t len) {
  uint8_t sum = 0;
  while (len--)
    sum += *d++;
  return sum;
}

// Builds a "read holding registers" request; out holds READ_REQUEST_LEN bytes
inline void buildRead(uint8_t *out, uint32_t loggerSerial, uint16_t seq,
                      uint16_t start, uint16_t count) {
  constexpr size_t payload = REQUEST_PREFIX + 8;
  memset(out, 0, READ_REQUEST_LEN);
  out[0] = 0xA5;
  out[1] = payload;
  out[3] = 0x10; // control code 0x4510: request
  out[4] = 0x45;
  out[5] = seq & 0xFF;
  out[6] = seq >> 8;
  for (int i = 0; i < 4; i++)
    out[7 + i] = loggerSerial >> (8 * i);
  out[HEADER_LEN] = 0x02; // frame type: inverter / device data

  uint8_t *mb = out + HEADER_LEN + REQUEST_PREFIX;
  mb[0] = EVSE_SLAVE_ID;
  mb[1] = 0x03;
  mb[2] = start >> 8;
  mb[3] = start & 0xFF;
  mb[4] = count >> 8;
  mb[5] = count & 0xFF;
  uint16_t crc = crc16(mb, 6);
  mb[6] = crc & 0xFF;
  mb[7] = crc >> 8;

  out[READ_REQUEST_LEN - 2] = checksum(out + 1, READ_REQUEST_LEN - 3);
  out[READ_REQUEST_LEN - 1] = 0x15;
}

// Full length of the frame starting at d (needs its first 3 bytes), 0 if it
// is not a V5 frame or is too long.
inline size_t frameLength(const uint8_t *d) {
  size_t len = HEADER_LEN + (d[1] | (d[2] << 8)) + TRAILER_LEN;
  return d[0] == 0xA5 && len <= MAX_FRAME ? len : 0;
}

// Checks a whole reply to buildRead() and copies out the registers
inline bool parseRead(const uint8_t *d, size_t len, uint32_t loggerSerial,
                      uint16_t seq, uint16_t *regs, uint16_t count) {
  const size_t mbLen = 3 + count * 2 + 2;
  if (len != HEADER_LEN + REPLY_PREFIX + mbLen + TRAILER_LEN ||
      frameLength(d) != len)
    return false;
  if (d[3] != 0x10 || d[4] != 0x15 || d[5] != (seq & 0xFF))
    return false;
  for (int i = 0; i < 4; i++)
    if (d[7 + i] != (uint8_t)(loggerSerial >> (8 * i)))
      return false;
  if (d[len - 1] != 0x15 || d[len - 2] != checksum(d + 1, len - 3))
    return false;

  const uint8_t *mb = d + HEADER_LEN + REPLY_PREFIX;
  if (mb[0] != EVSE_REPLY_ID || mb[1] != 0x03 || mb[2] != count * 2)
    return false;
  if (crc16(mb, mbLen - 2) != (mb[mbLen - 2] | (mb[mbLen - 1] << 8)))
    return false;
  for (uint16_t i = 0; i < count; i++)
    regs[i] = (mb[3 + i * 2] << 8) | mb[4 + i * 2];
  return true;
}

// regs: all EVSE_REG_COUNT registers from EVSE_REG_START
inline EvseData decode(const uint16_t *regs) {
  EvseData e;
  e.state = regs[EVSE_REG_STATE];
  e.stopReason = regs[EVSE_REG_STOP_REASON];
  e.powerLimit = regs[EVSE_REG_POWER_LIMIT];
  e.sessionLimit = regs[EVSE_REG_SESSION_LIMIT];
  for (int i = 0; i < 3; i++) {
    e.phasePower[i] = regs[EVSE_REG_PHASE_POWER + i] * 10;
    e.power += e.phasePower[i];
    e.current[i] = regs[EVSE_REG_CURRENT + i] * 0.1f;
    e.inputVolt[i] = regs[EVSE_REG_INPUT_VOLT + i] * 0.1f;
  }
  e.energyToday = regs[EVSE_REG_ENERGY_TODAY] * 0.1f;
  e.energyTotal = regs[EVSE_REG_ENERGY_TOTAL];
  e.relayTemp[0] = (regs[EVSE_REG_RELAY_TEMP] >> 8) - 50;
  e.relayTemp[1] = (regs[EVSE_REG_RELAY_TEMP] & 0xFF) - 50;
  return e;
}

inline const char *stateText(uint16_t state) {
  switch (state) {
  case EVSE_STATE_PAUSED: return "Paused";
  case EVSE_STATE_WAITING: return "Waiting";
  case EVSE_STATE_CHARGING: return "Charging";
  default: return "Unknown";
  }
}

} // namespace EvseProtocol

#pragma once

// Deye SUN-EVSE22K01 EV charger, reached over WiFi through its built-in
// Solarman logger. Address and logger serial are set on the /evse web page.
#define EVSE_PORT 8899
#define EVSE_SLAVE_ID 3
// The charger puts this address in its replies instead of the slave ID
#define EVSE_REPLY_ID 0xA2

#define EVSE_POLL_INTERVAL_MS 5000
#define EVSE_CONNECT_TIMEOUT_MS 3000
// The logger itself needs about 6 s to give up on a silent charger
#define EVSE_REPLY_TIMEOUT_MS 8000
// Offline after this long without a good reading
#define EVSE_OFFLINE_AFTER_MS 30000

// Holding registers; only 0x00-0x3F exist
#define EVSE_REG_START 0x00
#define EVSE_REG_COUNT 0x40
#define EVSE_REG_POWER_LIMIT 0x12   // W
#define EVSE_REG_SESSION_LIMIT 0x16 // W
#define EVSE_REG_STOP_REASON 0x17   // 2 = car, 49 = charger (limit 0)
#define EVSE_REG_RELAY_TEMP 0x1D    // one byte per relay, °C + 50
#define EVSE_REG_ENERGY_TOTAL 0x22  // kWh
#define EVSE_REG_ENERGY_TODAY 0x23  // 0.1 kWh
#define EVSE_REG_STATE 0x24         // EVSE_STATE_*
#define EVSE_REG_PHASE_POWER 0x26   // 3 registers, 10 W
#define EVSE_REG_INPUT_VOLT 0x29    // 3 registers, 0.1 V
#define EVSE_REG_CURRENT 0x2F       // 3 registers, 0.1 A

#define EVSE_STATE_PAUSED 0 // limit set to 0
#define EVSE_STATE_WAITING 4
#define EVSE_STATE_CHARGING 11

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

// 0x39 looks like status bits. Seen: 0x181 no car, 0x188 plugged in and
// stopped (once), 0x1A0 charging, 0x281 limit 0, with or without a car
#define EVSE_LOG_SIZE 200 // register changes kept in RAM, see /evse/log
#define EVSE_LOG_POWER_STEP 100 // 10 W; such jumps are logged too

#define EVSE_STATE_PAUSED 0 // limit set to 0
#define EVSE_STATE_STOPPING 3 // limit just set to 0, still drawing power
#define EVSE_STATE_WAITING 4
#define EVSE_STATE_CHARGING 11

// ---- Charging profiles (EvseController) ----
#define EVSE_DEFAULT_MAX_POWER_W 11000 // editable on /evse
#define EVSE_DEFAULT_MIN_SOC 30        // %, Local only; editable on /evse
#define EVSE_DEFAULT_STOP_MIN 30       // Stop turns into Free after this long; /evse
#define EVSE_MAX_STOP_MIN 240
#define EVSE_SOC_HYSTERESIS 5          // %, resume this much above it
#define EVSE_RATED_POWER_W 22000
// Three phases at 6 A: below this limit the charger does not go lower
#define EVSE_MIN_POWER_W 4200
#define EVSE_START_POWER_W 4500
#define EVSE_STOP_POWER_W 4000 // it really draws ~3.9 kW at the minimum
// Local only: house + car, 1 kW under the inverter's 15 kW
#define EVSE_INVERTER_USABLE_W 14000
#define EVSE_GRID_TOLERANCE_W 300
#define EVSE_DEFICIT_TOLERANCE_W 100

#define EVSE_AVERAGE_WEIGHT 0.4f // of the newest reading
#define EVSE_FIRST_START_DELAY_MS 30000
#define EVSE_RESTART_DELAY_MS (5UL * 60000UL)
#define EVSE_GRID_RESTART_DELAY_MS (15UL * 60000UL)
#define EVSE_GRID_CAP_MS (10UL * 60000UL)
#define EVSE_STOP_DELAY_MS 30000
// The car stopped by itself for this long: the session is over
#define EVSE_SESSION_END_MS (5UL * 60000UL)
#define EVSE_INVERTER_STALE_MS 60000
// Every write probably goes to the charger's non-volatile memory: raise the
// limit rarely and in large steps, lower it when it is needed
#define EVSE_INCREASE_GAP_MS (5UL * 60000UL)
#define EVSE_DECREASE_GAP_MS 30000
#define EVSE_INCREASE_STEP_W 500

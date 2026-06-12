#ifndef CONFIG_MODBUS_H
#define CONFIG_MODBUS_H

// ============================================================================
// MODBUS 8-BLOCK ARCHITECTURE (SAFE BUFFER LIMIT < 25 REGISTERS/BLOCK)
// ============================================================================
#define DEYE_SLAVE_ID 1
#define MODBUS_POLL_INTERVAL_MS 5000

// BLOCK 1: BATTERY STATUS (586 - 591)
#define B1_START 586
#define B1_COUNT 6
#define OFF_BAT_TEMPERATURE 0 // 586 (0x024A)
#define OFF_BAT_VOLTAGE 1     // 587 (0x024B)
#define OFF_BAT_SOC 2         // 588 (0x024C)
#define OFF_BAT_POWER 4       // 590 (0x024E)
#define OFF_BAT_CURRENT 5     // 591 (0x024F)

// BLOCK 2A: GRID AC PART 1 (598 - 617)
#define B2A_START 598
#define B2A_COUNT 20
#define OFF_GRID_VOLTAGE_L1 0  // 598 (0x0256)
#define OFF_GRID_VOLTAGE_L2 1  // 599 (0x0257)
#define OFF_GRID_VOLTAGE_L3 2  // 600 (0x0258)
#define OFF_INTERNAL_CT_L1 6   // 604 (0x025C)
#define OFF_INTERNAL_CT_L2 7   // 605 (0x025D)
#define OFF_INTERNAL_CT_L3 8   // 606 (0x025E)
#define OFF_GRID_CURRENT_L1 14 // 612 (0x0264)
#define OFF_GRID_CURRENT_L2 15 // 613 (0x0265)
#define OFF_GRID_CURRENT_L3 16 // 614 (0x0266)
#define OFF_EXTERNAL_CT_L1 18  // 616 (0x0268)
#define OFF_EXTERNAL_CT_L2 19  // 617 (0x0269)

// BLOCK 2B: GRID AC PART 2 (618 - 635)
#define B2B_START 618
#define B2B_COUNT 18
#define OFF_EXTERNAL_CT_L3 0     // 618 (0x026A)
#define OFF_TOTAL_GRID_POWER 7   // 625 (0x0271)
#define OFF_INVERTER_L1_POWER 15 // 633 (0x0279)
#define OFF_INVERTER_L2_POWER 16 // 634 (0x027A)
#define OFF_INVERTER_L3_POWER 17 // 635 (0x027B)

// BLOCK 3: INVERTER PHASE CURRENT (630 - 635)
#define BD_START 630
#define BD_COUNT 6
#define OFF_CURRENT_L1 0          // 630 (0x0276)
#define OFF_CURRENT_L2 1          // 631 (0x0277)
#define OFF_CURRENT_L3 2          // 632 (0x0278)
#define OFF_INVERTER_L1_POWER_D 3 // 633 (0x0279)
#define OFF_INVERTER_L2_POWER_D 4 // 634 (0x027A)
#define OFF_INVERTER_L3_POWER_D 5 // 635 (0x027B)

// BLOCK 4: LOAD AC TELEMETRY (644 - 653)
#define BE_START 644
#define BE_COUNT 10
#define OFF_LOAD_VOLTAGE_L1 0  // 644 (0x0284)
#define OFF_LOAD_VOLTAGE_L2 1  // 645 (0x0285)
#define OFF_LOAD_VOLTAGE_L3 2  // 646 (0x0286)
#define OFF_LOAD_L1_POWER 6    // 650 (0x028A)
#define OFF_LOAD_L2_POWER 7    // 651 (0x028B)
#define OFF_LOAD_L3_POWER 8    // 652 (0x028C)
#define OFF_TOTAL_LOAD_POWER 9 // 653 (0x028D)

// BLOCK 5: SOLAR MPPT DYNAMIC METRICS (672 - 680)
#define BF_START 672
#define BF_COUNT 8
#define OFF_PV1_POWER 0   // 672 (0x02A0)
#define OFF_PV2_POWER 1   // 673 (0x02A1)
#define OFF_PV1_VOLTAGE 4 // 676 (0x02A4)
#define OFF_PV1_CURRENT 5 // 677 (0x02A5)
#define OFF_PV2_VOLTAGE 6 // 678 (0x02A6)
#define OFF_PV2_CURRENT 7 // 679 (0x02A7)

// BLOCK 6: HISTORICAL ENERGIES (514 - 537)
#define BA_START 514
#define BA_COUNT 24
#define OFF_DAILY_BAT_CHARGE 0    // 514 (0x0202)
#define OFF_DAILY_BAT_DISCHARGE 1 // 515 (0x0203)
#define OFF_TOTAL_BAT_CHARGE 2    // 516-517 (0x0204)
#define OFF_TOTAL_BAT_DISCHARGE 4 // 518-519 (0x0206)
#define OFF_DAILY_ENERGY_BOUGHT 6 // 520 (0x0208)
#define OFF_DAILY_ENERGY_SOLD 7   // 521 (0x0209)
#define OFF_TOTAL_ENERGY_BOUGHT 8 // 522-523 (0x020A)
#define OFF_TOTAL_ENERGY_SOLD 10  // 524-525 (0x020C)
#define OFF_TOTAL_GRID_PROD 10    // 524-525 (0x020C)
#define OFF_DAILY_LOAD_CONS 12    // 526 (0x020E)
#define OFF_TOTAL_LOAD_CONS 13    // 527-528 (0x020F)
#define OFF_DAILY_PRODUCTION 15   // 529 (0x0211)
#define OFF_TOTAL_PRODUCTION 20   // 534-535 (0x0216-0x0217)

// BLOCK 7: INVERTER INTERNAL TEMPERATURES (540 - 542)
#define BG_START 540
#define BG_COUNT 2
#define OFF_DC_TEMPERATURE 0
#define OFF_AC_TEMPERATURE 1

// ----------------------------------------------------------------------------
// REVISED BLOCK 8: EXTRACTING SYSTEM SETTINGS FROM THE 166-172 REGISTER CHUNK
// Adjusted to query standard SG05 internal configuration maps
// ----------------------------------------------------------------------------
#define BH_START 166           // 0x00A6
#define BH_COUNT 7             // Sequential register span
#define OFF_TOU_SOC_STAGE1 0   // 166 (0x00A6) - Time of Use SOC 1
#define OFF_TOU_SOC_STAGE2 1   // 167 (0x00A7) - Time of Use SOC 2
#define OFF_TOU_SOC_STAGE3 2   // 168 (0x00A8) - Time of Use SOC 3
#define OFF_TOU_SOC_STAGE4 3   // 169 (0x00A9) - Time of Use SOC 4
#define OFF_TOU_SOC_STAGE5 4   // 170 (0x00AA) - Time of Use SOC 5
#define OFF_TOU_SOC_STAGE6 5   // 171 (0x00AB) - Time of Use SOC 6
#define OFF_ENERGY_WORK_MODE 6 // 172 (0x00AC) - Energy Operation Mode Index

#endif // CONFIG_MODBUS_H

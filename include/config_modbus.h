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
#define OFF_BAT_TEMPERATURE 0 // 586
#define OFF_BAT_VOLTAGE 1     // 587
#define OFF_BAT_SOC 2         // 588
#define OFF_BAT_POWER 4       // 590
#define OFF_BAT_CURRENT 5     // 591

// BLOCK 2A: GRID AC PART 1 (598 - 617)
#define B2A_START 598
#define B2A_COUNT 20
#define OFF_GRID_VOLTAGE_L1 0  // 598
#define OFF_GRID_VOLTAGE_L2 1  // 599
#define OFF_GRID_VOLTAGE_L3 2  // 600
#define OFF_INTERNAL_CT_L1 6   // 604
#define OFF_INTERNAL_CT_L2 7   // 605
#define OFF_INTERNAL_CT_L3 8   // 606
#define OFF_GRID_CURRENT_L1 14 // 612
#define OFF_GRID_CURRENT_L2 15 // 613
#define OFF_GRID_CURRENT_L3 16 // 614
#define OFF_EXTERNAL_CT_L1 18  // 616
#define OFF_EXTERNAL_CT_L2 19  // 617

// BLOCK 2B: GRID AC PART 2 (618 - 635)
#define B2B_START 618
#define B2B_COUNT 18
#define OFF_EXTERNAL_CT_L3 0     // 618
#define OFF_TOTAL_GRID_POWER 7   // 625
#define OFF_INVERTER_L1_POWER 15 // 633
#define OFF_INVERTER_L2_POWER 16 // 634
#define OFF_INVERTER_L3_POWER 17 // 635

// BLOCK 3: INVERTER PHASE CURRENT (630 - 635)
#define BD_START 630
#define BD_COUNT 6
#define OFF_CURRENT_L1 0          // 630
#define OFF_CURRENT_L2 1          // 631
#define OFF_CURRENT_L3 2          // 632
#define OFF_INVERTER_L1_POWER_D 3 // 633
#define OFF_INVERTER_L2_POWER_D 4 // 634
#define OFF_INVERTER_L3_POWER_D 5 // 635

// BLOCK 4: LOAD AC TELEMETRY (644 - 653)
#define BE_START 644
#define BE_COUNT 10
#define OFF_LOAD_VOLTAGE_L1 0  // 644
#define OFF_LOAD_VOLTAGE_L2 1  // 645
#define OFF_LOAD_VOLTAGE_L3 2  // 646
#define OFF_LOAD_L1_POWER 6    // 650
#define OFF_LOAD_L2_POWER 7    // 651
#define OFF_LOAD_L3_POWER 8    // 652
#define OFF_TOTAL_LOAD_POWER 9 // 653

// BLOCK 5: SOLAR MPPT DYNAMIC METRICS (672 - 680)
#define BF_START 672
#define BF_COUNT 8
#define OFF_PV1_POWER 0   // 672
#define OFF_PV2_POWER 1   // 673
#define OFF_PV1_VOLTAGE 4 // 676
#define OFF_PV1_CURRENT 5 // 677
#define OFF_PV2_VOLTAGE 6 // 678
#define OFF_PV2_CURRENT 7 // 679

// BLOCK 6: HISTORICAL ENERGIES (514 - 537)
#define BA_START 514
#define BA_COUNT 24
#define OFF_DAILY_BAT_CHARGE 0    // 514
#define OFF_DAILY_BAT_DISCHARGE 1 // 515
#define OFF_TOTAL_BAT_CHARGE 2    // 516
#define OFF_TOTAL_BAT_DISCHARGE 4 // 518
#define OFF_DAILY_ENERGY_BOUGHT 6 // 520
#define OFF_DAILY_ENERGY_SOLD 7   // 521
#define OFF_TOTAL_ENERGY_BOUGHT 8 // 522
#define OFF_TOTAL_ENERGY_SOLD 10  // 524
#define OFF_TOTAL_GRID_PROD 10    // 524
#define OFF_DAILY_LOAD_CONS 12    // 526
#define OFF_TOTAL_LOAD_CONS 13    // 527
#define OFF_DAILY_PRODUCTION 15   // 529
#define OFF_TOTAL_PRODUCTION 20   // 534

// BLOCK 7: INVERTER INTERNAL TEMPERATURES (540 - 542)
#define BG_START 540
#define BG_COUNT 2
#define OFF_DC_TEMPERATURE 0
#define OFF_AC_TEMPERATURE 1

// ----------------------------------------------------------------------------
// REVISED BLOCK 8: SYSTEM SETTINGS VERIFIED VIA SCREENSHOT LAYOUT (127 - 135)
// Target registers adjusted for newer firmware branches handling ToU tables
// ----------------------------------------------------------------------------
#define BH_START 127           // 0x007F
#define BH_COUNT 9             // Sequential register span (127 to 135)
#define OFF_ENERGY_WORK_MODE 0 // 127 (0x007F) - Energy Operation Mode Index
// Deplasamentele de la 128 si 129 sunt omise din citire deoarece reprezinta
// timpii, sarim direct la adresa 130
#define OFF_TOU_SOC_STAGE1 3 // 130 (0x0082) - Time of Use SOC 1
#define OFF_TOU_SOC_STAGE2 4 // 131 (0x0083) - Time of Use SOC 2
#define OFF_TOU_SOC_STAGE3 5 // 132 (0x0084) - Time of Use SOC 3
#define OFF_TOU_SOC_STAGE4 6 // 133 (0x0085) - Time of Use SOC 4
#define OFF_TOU_SOC_STAGE5 7 // 134 (0x0086) - Time of Use SOC 5
#define OFF_TOU_SOC_STAGE6 8 // 135 (0x0087) - Time of Use SOC 6

#endif // CONFIG_MODBUS_H

#include <gtest/gtest.h>
#include <cmath>
#include "common.h"
#include "frames.h"

namespace esphome::seplos_bms_ble::testing {

// ── Cell voltages ─────────────────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, CellVoltages) {
  TestableSeplosBmsBle bms;
  sensor::Sensor cells[8];
  for (int i = 0; i < 8; i++)
    bms.set_cell_voltage_sensor(i, &cells[i]);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_NEAR(cells[0].state, 3.304f, 0.001f);
  EXPECT_NEAR(cells[1].state, 3.306f, 0.001f);
  EXPECT_NEAR(cells[2].state, 3.302f, 0.001f);
  EXPECT_NEAR(cells[3].state, 3.308f, 0.001f);
  EXPECT_NEAR(cells[4].state, 3.304f, 0.001f);
  EXPECT_NEAR(cells[5].state, 3.305f, 0.001f);
  EXPECT_NEAR(cells[6].state, 3.303f, 0.001f);
  EXPECT_NEAR(cells[7].state, 3.307f, 0.001f);
}

TEST(SeplosBmsBleStatusTest, CellVoltageStats) {
  TestableSeplosBmsBle bms;
  sensor::Sensor min_v, max_v, min_cell, max_cell, delta, avg;
  bms.set_min_cell_voltage_sensor(&min_v);
  bms.set_max_cell_voltage_sensor(&max_v);
  bms.set_min_voltage_cell_sensor(&min_cell);
  bms.set_max_voltage_cell_sensor(&max_cell);
  bms.set_delta_cell_voltage_sensor(&delta);
  bms.set_average_cell_voltage_sensor(&avg);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_NEAR(min_v.state, 3.302f, 0.001f);
  EXPECT_NEAR(max_v.state, 3.308f, 0.001f);
  EXPECT_FLOAT_EQ(min_cell.state, 3.0f);
  EXPECT_FLOAT_EQ(max_cell.state, 4.0f);
  EXPECT_NEAR(delta.state, 0.006f, 0.001f);
  EXPECT_NEAR(avg.state, 3.305f, 0.001f);
}

// ── Temperatures ──────────────────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, Temperatures) {
  TestableSeplosBmsBle bms;
  sensor::Sensor t0, t1, ambient, mosfet, avg_cell_temp;
  bms.set_temperature_sensor(0, &t0);
  bms.set_temperature_sensor(1, &t1);
  bms.set_ambient_temperature_sensor(&ambient);
  bms.set_mosfet_temperature_sensor(&mosfet);
  bms.set_average_cell_temperature_sensor(&avg_cell_temp);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_NEAR(t0.state, 25.1f, 0.1f);
  EXPECT_NEAR(t1.state, 24.5f, 0.1f);
  EXPECT_NEAR(ambient.state, 30.0f, 0.1f);
  EXPECT_NEAR(mosfet.state, 35.0f, 0.1f);
  EXPECT_NEAR(avg_cell_temp.state, 24.8f, 0.1f);
}

// ── Current and power ─────────────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, CurrentAndPower) {
  TestableSeplosBmsBle bms;
  sensor::Sensor current, power, charging_power, discharging_power;
  bms.set_current_sensor(&current);
  bms.set_power_sensor(&power);
  bms.set_charging_power_sensor(&charging_power);
  bms.set_discharging_power_sensor(&discharging_power);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_NEAR(current.state, -5.00f, 0.01f);
  EXPECT_NEAR(power.state, -240.00f, 1.0f);
  EXPECT_NEAR(charging_power.state, 0.0f, 0.01f);
  EXPECT_NEAR(discharging_power.state, 240.00f, 1.0f);
}

// ── Charging/discharging binary sensors ───────────────────────────────────────

TEST(SeplosBmsBleStatusTest, ChargingDischargingBinary) {
  TestableSeplosBmsBle bms;
  binary_sensor::BinarySensor charging, discharging;
  bms.set_charging_binary_sensor(&charging);
  bms.set_discharging_binary_sensor(&discharging);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_FALSE(charging.state);
  EXPECT_TRUE(discharging.state);
}

// ── Total voltage ─────────────────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, TotalVoltage) {
  TestableSeplosBmsBle bms;
  sensor::Sensor total;
  bms.set_total_voltage_sensor(&total);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_NEAR(total.state, 48.00f, 0.01f);
}

// ── Capacity ──────────────────────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, Capacity) {
  TestableSeplosBmsBle bms;
  sensor::Sensor cap_rem, batt_cap, nom_cap;
  bms.set_capacity_remaining_sensor(&cap_rem);
  bms.set_battery_capacity_sensor(&batt_cap);
  bms.set_nominal_capacity_sensor(&nom_cap);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_NEAR(cap_rem.state, 100.00f, 0.01f);
  EXPECT_NEAR(batt_cap.state, 200.00f, 0.01f);
  EXPECT_NEAR(nom_cap.state, 200.00f, 0.01f);
}

// ── State of charge and health ────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, StateOfChargeAndHealth) {
  TestableSeplosBmsBle bms;
  sensor::Sensor soc, soh, cycles;
  bms.set_state_of_charge_sensor(&soc);
  bms.set_state_of_health_sensor(&soh);
  bms.set_charging_cycles_sensor(&cycles);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_NEAR(soc.state, 50.0f, 0.1f);
  EXPECT_NEAR(soh.state, 99.9f, 0.1f);
  EXPECT_FLOAT_EQ(cycles.state, 100.0f);
}

// ── Port voltage ──────────────────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, PortVoltage) {
  TestableSeplosBmsBle bms;
  sensor::Sensor port;
  bms.set_port_voltage_sensor(&port);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_NEAR(port.state, 48.00f, 0.01f);
}

// ── Switches ──────────────────────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, Switches) {
  TestableSeplosBmsBle bms;
  TestableSwitch discharge_sw, charge_sw, current_limit_sw, heating_sw;
  bms.set_discharging_switch(&discharge_sw);
  bms.set_charging_switch(&charge_sw);
  bms.set_current_limit_switch(&current_limit_sw);
  bms.set_heating_switch(&heating_sw);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_TRUE(discharge_sw.state);
  EXPECT_TRUE(charge_sw.state);
  EXPECT_FALSE(current_limit_sw.state);
  EXPECT_FALSE(heating_sw.state);
}

// ── Alarm events ──────────────────────────────────────────────────────────────

TEST(SeplosBmsBleStatusTest, AlarmEvents) {
  TestableSeplosBmsBle bms;
  sensor::Sensor ev1, ev2, ev3, ev4, ev5, ev6, ev7, ev8;
  bms.set_alarm_event1_bitmask_sensor(&ev1);
  bms.set_alarm_event2_bitmask_sensor(&ev2);
  bms.set_alarm_event3_bitmask_sensor(&ev3);
  bms.set_alarm_event4_bitmask_sensor(&ev4);
  bms.set_alarm_event5_bitmask_sensor(&ev5);
  bms.set_alarm_event6_bitmask_sensor(&ev6);
  bms.set_alarm_event7_bitmask_sensor(&ev7);
  bms.set_alarm_event8_bitmask_sensor(&ev8);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_FLOAT_EQ(ev1.state, 0.0f);
  EXPECT_FLOAT_EQ(ev2.state, 0.0f);
  EXPECT_FLOAT_EQ(ev3.state, 0.0f);
  EXPECT_FLOAT_EQ(ev4.state, 0.0f);
  EXPECT_FLOAT_EQ(ev5.state, 0.0f);
  EXPECT_FLOAT_EQ(ev6.state, 0.0f);
  EXPECT_FLOAT_EQ(ev7.state, 0.0f);
  EXPECT_FLOAT_EQ(ev8.state, 0.0f);
}

TEST(SeplosBmsBleStatusTest, ConsolidatedAlarmTexts) {
  // Alarm events 1-8 of SINGLE_MACHINE_FRAME start at offset 71
  std::vector<uint8_t> frame = SINGLE_MACHINE_FRAME;
  frame[71] = 0x10;  // alarm event 1 bit 4: cell voltage difference fault
  frame[74] = 0x30;  // alarm event 4 bits 4, 5: MOSFET overtemperature protection, MOSFET high temperature alarm
  frame[78] = 0x01;  // alarm event 8 bit 0: EEPROM storage fault

  TestableSeplosBmsBle bms;
  text_sensor::TextSensor alarms;
  bms.set_alarms_text_sensor(&alarms);

  bms.decode(frame);

  EXPECT_EQ(alarms.state,
            "Cell voltage difference fault;MOSFET overtemperature protection;MOSFET high temperature alarm;"
            "EEPROM storage fault");
}

TEST(SeplosBmsBleStatusTest, ConsolidatedAlarms) {
  TestableSeplosBmsBle bms;
  text_sensor::TextSensor alarms;
  bms.set_alarms_text_sensor(&alarms);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_EQ(alarms.state, "No alarms");
}

// ── Balancing and disconnection states ────────────────────────────────────────

// Offsets in SINGLE_MACHINE_FRAME (8 cells, 4 temperatures, 8 custom alarms)
static constexpr size_t BALANCING_OFFSET = 79;
static constexpr size_t DISCONNECTION_OFFSET = 80;

// Extends SINGLE_MACHINE_FRAME to 16 cells: two balancing and two disconnection bytes
static std::vector<uint8_t> make_16_cell_frame() {
  std::vector<uint8_t> frame = SINGLE_MACHINE_FRAME;
  frame[9] = 16;
  for (int i = 0; i < 8; i++) {  // cell voltages 9-16 (3.304V)
    frame.insert(frame.begin() + 26 + 2 * i, {0x0C, 0xE8});
  }
  frame.insert(frame.begin() + 78, 8, 0x00);  // cell voltage alarms 9-16
  frame.insert(frame.begin() + 104, 0x00);    // balancing state cells 9-16
  frame.insert(frame.begin() + 106, 0x00);    // disconnection state cells 9-16
  return frame;
}

TEST(SeplosBmsBleStatusTest, NoBalancingOrDisconnection) {
  TestableSeplosBmsBle bms;
  binary_sensor::BinarySensor balancing;
  bms.set_balancing_binary_sensor(&balancing);
  sensor::Sensor balancing_bitmask, disconnection_bitmask;
  bms.set_balancing_bitmask_sensor(&balancing_bitmask);
  bms.set_disconnection_bitmask_sensor(&disconnection_bitmask);

  bms.decode(SINGLE_MACHINE_FRAME);

  EXPECT_FALSE(balancing.state);
  EXPECT_FLOAT_EQ(balancing_bitmask.state, 0.0f);
  EXPECT_FLOAT_EQ(disconnection_bitmask.state, 0.0f);
}

TEST(SeplosBmsBleStatusTest, BalancingAndDisconnection) {
  std::vector<uint8_t> frame = SINGLE_MACHINE_FRAME;
  frame[BALANCING_OFFSET] = 0x05;      // cells 1 and 3 balancing
  frame[DISCONNECTION_OFFSET] = 0x80;  // cell 8 disconnected

  TestableSeplosBmsBle bms;
  binary_sensor::BinarySensor balancing;
  bms.set_balancing_binary_sensor(&balancing);
  sensor::Sensor balancing_bitmask, disconnection_bitmask;
  bms.set_balancing_bitmask_sensor(&balancing_bitmask);
  bms.set_disconnection_bitmask_sensor(&disconnection_bitmask);

  bms.decode(frame);

  EXPECT_TRUE(balancing.state);
  EXPECT_FLOAT_EQ(balancing_bitmask.state, 0x05);
  EXPECT_FLOAT_EQ(disconnection_bitmask.state, 0x80);
}

// Bit n is cell n+1, like the seplos_bms component: the first byte is the low byte
TEST(SeplosBmsBleStatusTest, SixteenCellBitmaskByteOrder) {
  std::vector<uint8_t> frame = make_16_cell_frame();
  frame[103] = 0x01;  // balancing: cell 1
  frame[104] = 0x80;  // balancing: cell 16
  frame[105] = 0x00;
  frame[106] = 0x02;  // disconnection: cell 10

  TestableSeplosBmsBle bms;
  sensor::Sensor cells[16];
  for (int i = 0; i < 16; i++)
    bms.set_cell_voltage_sensor(i, &cells[i]);
  sensor::Sensor balancing_bitmask, disconnection_bitmask;
  bms.set_balancing_bitmask_sensor(&balancing_bitmask);
  bms.set_disconnection_bitmask_sensor(&disconnection_bitmask);

  bms.decode(frame);

  EXPECT_NEAR(cells[15].state, 3.304f, 0.001f);  // frame layout sanity check
  EXPECT_FLOAT_EQ(balancing_bitmask.state, 0x8001);
  EXPECT_FLOAT_EQ(disconnection_bitmask.state, 0x0200);
}

TEST(SeplosBmsBleStatusTest, BalancingStatesOutOfFrameAreIgnored) {
  std::vector<uint8_t> frame = SINGLE_MACHINE_FRAME;
  frame[70] = 0xFF;  // custom alarm volume pushes the balancing states past the frame end

  TestableSeplosBmsBle bms;
  sensor::Sensor balancing_bitmask;
  bms.set_balancing_bitmask_sensor(&balancing_bitmask);

  EXPECT_NO_FATAL_FAILURE(bms.decode(frame));
  EXPECT_TRUE(std::isnan(balancing_bitmask.state));
}

// ── Null sensors do not crash ─────────────────────────────────────────────────

TEST(SeplosBmsBleSafetyTest, NullSensorsDoNotCrash) {
  TestableSeplosBmsBle bms;

  EXPECT_NO_FATAL_FAILURE(bms.decode(SINGLE_MACHINE_FRAME));
}

}  // namespace esphome::seplos_bms_ble::testing

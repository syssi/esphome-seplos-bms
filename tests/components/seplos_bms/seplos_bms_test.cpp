#include <gtest/gtest.h>
#include <cmath>
#include "common.h"
#include "frames.h"

namespace esphome::seplos_bms::testing {

// ── Cell voltages ─────────────────────────────────────────────────────────────

TEST(SeplosBmsTelemetryTest, CellVoltages) {
  TestableSeplosBms bms;
  sensor::Sensor cells[16];
  for (int i = 0; i < 16; i++)
    bms.set_cell_voltage_sensor(i, &cells[i]);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_NEAR(cells[0].state, 3.287f, 0.001f);
  EXPECT_NEAR(cells[1].state, 3.305f, 0.001f);
  EXPECT_NEAR(cells[2].state, 3.316f, 0.001f);
  EXPECT_NEAR(cells[3].state, 3.286f, 0.001f);
  EXPECT_NEAR(cells[4].state, 3.311f, 0.001f);
  EXPECT_NEAR(cells[15].state, 3.288f, 0.001f);
}

TEST(SeplosBmsTelemetryTest, CellVoltageStats) {
  TestableSeplosBms bms;
  sensor::Sensor min_v, max_v, min_cell, max_cell, delta, avg;
  bms.set_min_cell_voltage_sensor(&min_v);
  bms.set_max_cell_voltage_sensor(&max_v);
  bms.set_min_voltage_cell_sensor(&min_cell);
  bms.set_max_voltage_cell_sensor(&max_cell);
  bms.set_delta_cell_voltage_sensor(&delta);
  bms.set_average_cell_voltage_sensor(&avg);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_NEAR(min_v.state, 3.286f, 0.001f);
  EXPECT_NEAR(max_v.state, 3.316f, 0.001f);
  EXPECT_FLOAT_EQ(min_cell.state, 4.0f);
  EXPECT_FLOAT_EQ(max_cell.state, 3.0f);
  EXPECT_NEAR(delta.state, 0.030f, 0.001f);
  EXPECT_NEAR(avg.state, 3.300f, 0.001f);
}

// ── Temperatures ──────────────────────────────────────────────────────────────

TEST(SeplosBmsTelemetryTest, Temperatures) {
  TestableSeplosBms bms;
  sensor::Sensor t[6];
  for (int i = 0; i < 6; i++)
    bms.set_temperature_sensor(i, &t[i]);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_NEAR(t[0].state, 25.1f, 0.1f);
  EXPECT_NEAR(t[1].state, 24.5f, 0.1f);
  EXPECT_NEAR(t[2].state, 23.6f, 0.1f);
  EXPECT_NEAR(t[3].state, 25.1f, 0.1f);
  EXPECT_NEAR(t[4].state, 25.0f, 0.1f);
  EXPECT_NEAR(t[5].state, 24.7f, 0.1f);
}

// ── Current and power ─────────────────────────────────────────────────────────

TEST(SeplosBmsTelemetryTest, CurrentAndPower) {
  TestableSeplosBms bms;
  sensor::Sensor current, power, charging_power, discharging_power;
  bms.set_current_sensor(&current);
  bms.set_power_sensor(&power);
  bms.set_charging_power_sensor(&charging_power);
  bms.set_discharging_power_sensor(&discharging_power);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_NEAR(current.state, -6.76f, 0.01f);
  EXPECT_NEAR(power.state, -356.93f, 1.0f);
  EXPECT_NEAR(charging_power.state, 0.0f, 0.01f);
  EXPECT_NEAR(discharging_power.state, 356.93f, 1.0f);
}

// ── Voltage ───────────────────────────────────────────────────────────────────

TEST(SeplosBmsTelemetryTest, TotalVoltage) {
  TestableSeplosBms bms;
  sensor::Sensor total;
  bms.set_total_voltage_sensor(&total);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_NEAR(total.state, 52.80f, 0.01f);
}

// ── Capacity ──────────────────────────────────────────────────────────────────

TEST(SeplosBmsTelemetryTest, Capacity) {
  TestableSeplosBms bms;
  sensor::Sensor residual, battery, rated;
  bms.set_residual_capacity_sensor(&residual);
  bms.set_battery_capacity_sensor(&battery);
  bms.set_rated_capacity_sensor(&rated);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_NEAR(residual.state, 133.90f, 0.01f);
  EXPECT_NEAR(battery.state, 170.00f, 0.01f);
  EXPECT_NEAR(rated.state, 180.00f, 0.01f);
}

// ── State of charge and health ────────────────────────────────────────────────

TEST(SeplosBmsTelemetryTest, StateOfChargeAndHealth) {
  TestableSeplosBms bms;
  sensor::Sensor soc, soh, cycles;
  bms.set_state_of_charge_sensor(&soc);
  bms.set_state_of_health_sensor(&soh);
  bms.set_charging_cycles_sensor(&cycles);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_NEAR(soc.state, 78.7f, 0.1f);
  EXPECT_NEAR(soh.state, 100.0f, 0.1f);
  EXPECT_FLOAT_EQ(cycles.state, 70.0f);
}

// ── Port voltage ──────────────────────────────────────────────────────────────

TEST(SeplosBmsTelemetryTest, PortVoltage) {
  TestableSeplosBms bms;
  sensor::Sensor port;
  bms.set_port_voltage_sensor(&port);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_NEAR(port.state, 52.79f, 0.01f);
}

// ── Online status ─────────────────────────────────────────────────────────────

TEST(SeplosBmsTelemetryTest, OnlineStatus) {
  TestableSeplosBms bms;
  binary_sensor::BinarySensor online;
  bms.set_online_status_binary_sensor(&online);

  bms.on_seplos_modbus_data(TELEMETRY_FRAME);

  EXPECT_TRUE(online.state);
}

// ── Alarm frame ───────────────────────────────────────────────────────────────

// Offset of each alarm event byte relative to alarm event 1
enum AlarmEvent : size_t {
  EVENT1 = 0,
  EVENT2 = 1,
  EVENT3 = 2,
  EVENT4 = 3,
  EVENT5 = 4,
  EVENT6 = 5,
  EVENT7 = 12,
  EVENT8 = 13
};

static std::vector<uint8_t> alarm_frame_with(size_t event, uint8_t value) {
  std::vector<uint8_t> frame = ALARM_FRAME;
  frame[ALARM_FRAME_EVENTS_OFFSET + event] = value;
  return frame;
}

struct ProtectionSensors {
  binary_sensor::BinarySensor voltage, temperature, current, soc;

  void attach(TestableSeplosBms &bms) {
    bms.set_voltage_protection_binary_sensor(&this->voltage);
    bms.set_temperature_protection_binary_sensor(&this->temperature);
    bms.set_current_protection_binary_sensor(&this->current);
    bms.set_soc_protection_binary_sensor(&this->soc);
  }
};

struct AlarmSensors {
  binary_sensor::BinarySensor warning, protection, system_fault;
  text_sensor::TextSensor errors, warning_text, protection_text, system_fault_text;

  void attach(TestableSeplosBms &bms) {
    bms.set_warning_binary_sensor(&this->warning);
    bms.set_protection_binary_sensor(&this->protection);
    bms.set_system_fault_binary_sensor(&this->system_fault);
    bms.set_errors_text_sensor(&this->errors);
    bms.set_warning_text_sensor(&this->warning_text);
    bms.set_protection_text_sensor(&this->protection_text);
    bms.set_system_fault_text_sensor(&this->system_fault_text);
  }
};

TEST(SeplosBmsAlarmTest, NoAlarms) {
  TestableSeplosBms bms;
  ProtectionSensors protection;
  protection.attach(bms);
  AlarmSensors alarms;
  alarms.attach(bms);
  sensor::Sensor event1, event6;
  bms.set_alarm_event1_bitmask_sensor(&event1);
  bms.set_alarm_event6_bitmask_sensor(&event6);

  bms.on_seplos_modbus_data(ALARM_FRAME);

  EXPECT_EQ(alarms.errors.state, "");
  EXPECT_EQ(alarms.warning_text.state, "");
  EXPECT_EQ(alarms.protection_text.state, "");
  EXPECT_EQ(alarms.system_fault_text.state, "");
  EXPECT_FALSE(alarms.warning.state);
  EXPECT_FALSE(alarms.protection.state);
  EXPECT_FALSE(alarms.system_fault.state);
  EXPECT_FALSE(protection.voltage.state);
  EXPECT_FALSE(protection.temperature.state);
  EXPECT_FALSE(protection.current.state);
  EXPECT_FALSE(protection.soc.state);
  EXPECT_FLOAT_EQ(event1.state, 0.0f);
  EXPECT_FLOAT_EQ(event6.state, 0.0f);
}

TEST(SeplosBmsAlarmTest, SwitchAndSystemStates) {
  TestableSeplosBms bms;
  binary_sensor::BinarySensor charging, discharging, balancing;
  bms.set_charging_binary_sensor(&charging);
  bms.set_discharging_binary_sensor(&discharging);
  bms.set_balancing_binary_sensor(&balancing);
  sensor::Sensor system_status;
  bms.set_system_status_bitmask_sensor(&system_status);

  bms.on_seplos_modbus_data(ALARM_FRAME);

  EXPECT_TRUE(charging.state);
  EXPECT_TRUE(discharging.state);
  EXPECT_FALSE(balancing.state);
  EXPECT_FLOAT_EQ(system_status.state, 2.0f);
}

TEST(SeplosBmsAlarmTest, BalancingAndDisconnectionBitmasks) {
  std::vector<uint8_t> frame = ALARM_FRAME;
  frame[ALARM_FRAME_EVENTS_OFFSET + 7] = 0x04;   // cell 3 balancing
  frame[ALARM_FRAME_EVENTS_OFFSET + 8] = 0x01;   // cell 9 balancing
  frame[ALARM_FRAME_EVENTS_OFFSET + 11] = 0x02;  // cell 10 disconnected

  TestableSeplosBms bms;
  binary_sensor::BinarySensor balancing;
  bms.set_balancing_binary_sensor(&balancing);
  sensor::Sensor balancing_bitmask, disconnection_bitmask;
  bms.set_balancing_bitmask_sensor(&balancing_bitmask);
  bms.set_disconnection_bitmask_sensor(&disconnection_bitmask);

  bms.on_seplos_modbus_data(frame);

  EXPECT_TRUE(balancing.state);
  EXPECT_FLOAT_EQ(balancing_bitmask.state, 0x0104);
  EXPECT_FLOAT_EQ(disconnection_bitmask.state, 0x0200);
}

TEST(SeplosBmsAlarmTest, TextsPerCategory) {
  std::vector<uint8_t> frame = ALARM_FRAME;
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT2] = 0x06;  // cell overvoltage protection, cell low voltage alarm
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT5] = 0x01;  // charge overcurrent alarm
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT6] = 0x02;  // intermittent recharge waiting
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT8] = 0x01;  // EEPROM storage fault

  TestableSeplosBms bms;
  AlarmSensors alarms;
  alarms.attach(bms);

  bms.on_seplos_modbus_data(frame);

  EXPECT_EQ(alarms.errors.state, "Cell overvoltage protection; Cell low voltage alarm; Charge overcurrent alarm; "
                                 "Intermittent recharge waiting; EEPROM storage fault");
  EXPECT_EQ(alarms.warning_text.state, "Cell low voltage alarm; Charge overcurrent alarm");
  EXPECT_EQ(alarms.protection_text.state, "Cell overvoltage protection");
  EXPECT_EQ(alarms.system_fault_text.state, "EEPROM storage fault");
  EXPECT_TRUE(alarms.warning.state);
  EXPECT_TRUE(alarms.protection.state);
  EXPECT_TRUE(alarms.system_fault.state);
}

TEST(SeplosBmsAlarmTest, MultipleBitsOfOneEvent) {
  TestableSeplosBms bms;
  AlarmSensors alarms;
  alarms.attach(bms);

  bms.on_seplos_modbus_data(alarm_frame_with(EVENT1, 0x83));

  EXPECT_EQ(alarms.system_fault_text.state,
            "Voltage sensor fault; Temperature sensor fault; Current limit switch fault");
  EXPECT_EQ(alarms.errors.state, alarms.system_fault_text.state);
}

TEST(SeplosBmsAlarmTest, EnvironmentTemperature) {
  TestableSeplosBms bms;
  AlarmSensors alarms;
  alarms.attach(bms);
  ProtectionSensors protection;
  protection.attach(bms);

  bms.on_seplos_modbus_data(alarm_frame_with(EVENT4, 0x03));

  EXPECT_EQ(alarms.errors.state, "Environment high temperature alarm; Environment overtemperature protection");
  EXPECT_EQ(alarms.warning_text.state, "Environment high temperature alarm");
  EXPECT_EQ(alarms.protection_text.state, "Environment overtemperature protection");
  EXPECT_TRUE(protection.temperature.state);
}

// Internal bits ("Inside bit") are kept out of the texts and the summary binary sensors, but not out of the
// bitmasks
TEST(SeplosBmsAlarmTest, InternalBitsAreSkipped) {
  std::vector<uint8_t> frame = ALARM_FRAME;
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT6] = 0x80;  // inside bit
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT7] = 0xCF;  // all inside bits
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT8] = 0xC0;  // all inside bits

  TestableSeplosBms bms;
  AlarmSensors alarms;
  alarms.attach(bms);
  sensor::Sensor event7;
  bms.set_alarm_event7_bitmask_sensor(&event7);

  bms.on_seplos_modbus_data(frame);

  EXPECT_EQ(alarms.errors.state, "");
  EXPECT_FALSE(alarms.warning.state);
  EXPECT_FALSE(alarms.protection.state);
  EXPECT_FALSE(alarms.system_fault.state);
  EXPECT_FLOAT_EQ(event7.state, 0xCF);

  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT7] = 0xDF;  // plus bit 4: automatic charging waiting
  bms.on_seplos_modbus_data(frame);

  EXPECT_EQ(alarms.errors.state, "Automatic charging waiting");
}

TEST(SeplosBmsAlarmTest, SecondaryTripAndCalendar) {
  std::vector<uint8_t> frame = ALARM_FRAME;
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT4] = 0x80;  // secondary trip protection
  frame[ALARM_FRAME_EVENTS_OFFSET + EVENT8] = 0x20;  // calendar not synchronized

  TestableSeplosBms bms;
  AlarmSensors alarms;
  alarms.attach(bms);

  bms.on_seplos_modbus_data(frame);

  EXPECT_EQ(alarms.protection_text.state, "Secondary trip protection");
  EXPECT_EQ(alarms.system_fault_text.state, "Calendar not synchronized");
}

// Every bit belongs to exactly one category. States (waiting, heating) are listed in errors only.
TEST(SeplosBmsAlarmTest, CategoryOfEveryBit) {
  struct Masks {
    AlarmEvent event;
    uint8_t warning, protection, system_fault, state, internal;
  };
  const Masks events[] = {
      {EVENT1, 0x00, 0x00, 0xFF, 0x00, 0x00}, {EVENT2, 0x55, 0xAA, 0x00, 0x00, 0x00},
      {EVENT3, 0x55, 0xAA, 0x00, 0x00, 0x00}, {EVENT4, 0x25, 0x9A, 0x00, 0x40, 0x00},
      {EVENT5, 0x05, 0xFA, 0x00, 0x00, 0x00}, {EVENT6, 0x04, 0x39, 0x40, 0x02, 0x80},
      {EVENT7, 0x00, 0x00, 0x00, 0x30, 0xCF}, {EVENT8, 0x00, 0x00, 0x3F, 0x00, 0xC0},
  };

  for (const auto &e : events) {
    ASSERT_EQ(e.warning | e.protection | e.system_fault | e.state | e.internal, 0xFF);
    for (uint8_t bit = 0; bit < 8; bit++) {
      const uint8_t value = 1 << bit;
      TestableSeplosBms bms;
      AlarmSensors alarms;
      alarms.attach(bms);

      bms.on_seplos_modbus_data(alarm_frame_with(e.event, value));

      SCOPED_TRACE(::testing::Message() << "event offset " << e.event << ", bit " << int(bit));
      EXPECT_EQ(alarms.warning.state, (value & e.warning) != 0);
      EXPECT_EQ(alarms.protection.state, (value & e.protection) != 0);
      EXPECT_EQ(alarms.system_fault.state, (value & e.system_fault) != 0);
      EXPECT_EQ(alarms.warning_text.state.empty(), (value & e.warning) == 0);
      EXPECT_EQ(alarms.protection_text.state.empty(), (value & e.protection) == 0);
      EXPECT_EQ(alarms.system_fault_text.state.empty(), (value & e.system_fault) == 0);
      EXPECT_EQ(alarms.errors.state.empty(), (value & e.internal) != 0);
    }
  }
}

// Regression: a pack waiting for an intermittent recharge reported soc_protection for hours
TEST(SeplosBmsAlarmTest, IntermittentRechargeWaitingIsNoSocProtection) {
  TestableSeplosBms bms;
  ProtectionSensors protection;
  protection.attach(bms);
  AlarmSensors alarms;
  alarms.attach(bms);

  bms.on_seplos_modbus_data(alarm_frame_with(EVENT6, 0x02));

  EXPECT_EQ(alarms.errors.state, "Intermittent recharge waiting");
  EXPECT_FALSE(protection.soc.state);
  EXPECT_FALSE(alarms.warning.state);
  EXPECT_FALSE(alarms.protection.state);
}

TEST(SeplosBmsAlarmTest, ResidualCapacityProtectionIsSocProtection) {
  TestableSeplosBms bms;
  ProtectionSensors protection;
  protection.attach(bms);

  bms.on_seplos_modbus_data(alarm_frame_with(EVENT6, 0x08));

  EXPECT_TRUE(protection.soc.state);
}

// Each alarm event byte interleaves warnings and protections: only protection bits may
// turn a protection binary sensor on.
TEST(SeplosBmsAlarmTest, ProtectionSensorsIgnoreWarningBits) {
  struct Case {
    AlarmEvent event;
    uint8_t protection_mask;
    binary_sensor::BinarySensor ProtectionSensors::*sensor;
  };
  const Case cases[] = {
      {EVENT2, 0xAA, &ProtectionSensors::voltage},     {EVENT3, 0xAA, &ProtectionSensors::temperature},
      {EVENT4, 0x1A, &ProtectionSensors::temperature}, {EVENT5, 0xFA, &ProtectionSensors::current},
      {EVENT6, 0x08, &ProtectionSensors::soc},
  };

  for (const auto &c : cases) {
    for (uint8_t bit = 0; bit < 8; bit++) {
      const uint8_t value = 1 << bit;
      TestableSeplosBms bms;
      ProtectionSensors protection;
      protection.attach(bms);

      bms.on_seplos_modbus_data(alarm_frame_with(c.event, value));

      EXPECT_EQ((protection.*c.sensor).state, (value & c.protection_mask) != 0)
          << "event index " << c.event << ", bit " << int(bit);
    }
  }
}

TEST(SeplosBmsAlarmTest, ProtectionSensorsAreIndependent) {
  TestableSeplosBms bms;
  ProtectionSensors protection;
  protection.attach(bms);

  bms.on_seplos_modbus_data(alarm_frame_with(EVENT2, 0x02));  // cell overvoltage protection

  EXPECT_TRUE(protection.voltage.state);
  EXPECT_FALSE(protection.temperature.state);
  EXPECT_FALSE(protection.current.state);
  EXPECT_FALSE(protection.soc.state);
}

TEST(SeplosBmsAlarmTest, SixteenCellFrame) {
  // 16 cells, 6 temperature sensors: alarm event 1 starts at 9 + 16 + 1 + 6 + 3 = 35
  std::vector<uint8_t> frame(55, 0x00);
  frame[0] = 0x20;
  frame[2] = 0x46;
  frame[8] = 16;
  frame[25] = 6;
  frame[33] = 20;
  frame[35] = 0x01;  // alarm event 1: voltage sensor fault
  frame[41] = 0x01;  // on-off state: discharge switch on

  TestableSeplosBms bms;
  AlarmSensors alarms;
  alarms.attach(bms);
  binary_sensor::BinarySensor charging, discharging;
  bms.set_charging_binary_sensor(&charging);
  bms.set_discharging_binary_sensor(&discharging);

  bms.on_seplos_modbus_data(frame);

  EXPECT_EQ(alarms.errors.state, "Voltage sensor fault");
  EXPECT_TRUE(discharging.state);
  EXPECT_FALSE(charging.state);
}

TEST(SeplosBmsAlarmTest, TruncatedFrameIsIgnored) {
  std::vector<uint8_t> frame(ALARM_FRAME.begin(), ALARM_FRAME.begin() + 40);

  TestableSeplosBms bms;
  sensor::Sensor event1;
  bms.set_alarm_event1_bitmask_sensor(&event1);

  EXPECT_NO_FATAL_FAILURE(bms.on_seplos_modbus_data(frame));
  EXPECT_TRUE(std::isnan(event1.state));
}

TEST(SeplosBmsAlarmTest, InvalidTemperatureCountIsIgnored) {
  std::vector<uint8_t> frame = ALARM_FRAME;
  frame[24] = 9;  // more than 8 temperature sensors

  TestableSeplosBms bms;
  sensor::Sensor event1;
  bms.set_alarm_event1_bitmask_sensor(&event1);

  bms.on_seplos_modbus_data(frame);

  EXPECT_TRUE(std::isnan(event1.state));
}

// ── Offline ───────────────────────────────────────────────────────────────────

// While offline the alarm states are unknown: the binary sensors must not report "no protection active"
TEST(SeplosBmsOfflineTest, AlarmStatesBecomeUnknown) {
  TestableSeplosBms bms;
  binary_sensor::BinarySensor online, charging;
  bms.set_online_status_binary_sensor(&online);
  bms.set_charging_binary_sensor(&charging);
  ProtectionSensors protection;
  protection.attach(bms);
  AlarmSensors alarms;
  alarms.attach(bms);
  sensor::Sensor event2;
  bms.set_alarm_event2_bitmask_sensor(&event2);

  bms.on_seplos_modbus_data(alarm_frame_with(EVENT2, 0x02));  // cell overvoltage protection
  ASSERT_TRUE(alarms.protection.state);
  ASSERT_TRUE(protection.voltage.has_state());

  bms.miss_responses(4);
  EXPECT_TRUE(online.state);
  EXPECT_TRUE(alarms.protection.state);

  bms.miss_responses(1);
  EXPECT_TRUE(online.has_state());
  EXPECT_FALSE(online.state);
  EXPECT_FALSE(charging.has_state());
  EXPECT_FALSE(protection.voltage.has_state());
  EXPECT_FALSE(protection.temperature.has_state());
  EXPECT_FALSE(protection.current.has_state());
  EXPECT_FALSE(protection.soc.has_state());
  EXPECT_FALSE(alarms.warning.has_state());
  EXPECT_FALSE(alarms.protection.has_state());
  EXPECT_FALSE(alarms.system_fault.has_state());
  EXPECT_EQ(alarms.errors.state, "Offline");
  EXPECT_EQ(alarms.protection_text.state, "Offline");
  EXPECT_TRUE(std::isnan(event2.state));

  // Back online: the next alarm frame restores the states
  bms.on_seplos_modbus_data(alarm_frame_with(EVENT2, 0x02));
  EXPECT_TRUE(online.state);
  EXPECT_TRUE(alarms.protection.has_state());
  EXPECT_TRUE(alarms.protection.state);
  EXPECT_EQ(alarms.protection_text.state, "Cell overvoltage protection");
}

// ── Null sensors do not crash ─────────────────────────────────────────────────

TEST(SeplosBmsSafetyTest, NullSensorsDoNotCrash) {
  TestableSeplosBms bms;

  EXPECT_NO_FATAL_FAILURE(bms.on_seplos_modbus_data(TELEMETRY_FRAME));
  EXPECT_NO_FATAL_FAILURE(bms.on_seplos_modbus_data(ALARM_FRAME));
}

}  // namespace esphome::seplos_bms::testing

#include "seplos_bms.h"
#include "esphome/core/log.h"
#include "esphome/core/helpers.h"

// Fallback for ESPHome < 2026.10.0
#ifndef ESPHOME_LOG_TAG
#define ESPHOME_LOG_TAG(name, tag) static const char *const name = tag
#endif

namespace esphome::seplos_bms {

ESPHOME_LOG_TAG(TAG, "seplos_bms");

static constexpr size_t MAX_HEX_DUMP_BYTES = 100;

static void log_hex_chunked(const char *tag, const uint8_t *data, size_t size) {
  char buf[format_hex_pretty_size(100)];
  for (size_t i = 0; i < size; i += 100) {
    size_t len = std::min<size_t>(100, size - i);
    ESP_LOGVV(tag, "  %s", format_hex_pretty_to(buf, sizeof(buf), data + i, len, '.'));
  }
}

static constexpr uint8_t MAX_NO_RESPONSE_COUNT = 5;

// Each alarm event byte interleaves warnings ("alarm") and protective actions ("protection").
// Only the protection bits drive the protection binary sensors.
// alarm_event2: bits 1, 3, 5, 7 (cell/pack over-/undervoltage protection)
static constexpr uint8_t VOLTAGE_PROTECTION_MASK = 0xAA;
// alarm_event3: bits 1, 3, 5, 7 (charge/discharge over-/undertemperature protection)
static constexpr uint8_t TEMPERATURE_PROTECTION_MASK = 0xAA;
// alarm_event4: bits 1, 3 (environment over-/undertemperature protection), 4 (MOSFET overtemperature protection)
static constexpr uint8_t ENVIRONMENT_TEMPERATURE_PROTECTION_MASK = 0x1A;
// alarm_event5: bits 1, 3 (overcurrent protection), 4, 5 (transient/short circuit protection), 6, 7 (lockouts)
static constexpr uint8_t CURRENT_PROTECTION_MASK = 0xFA;
// alarm_event6: bit 3 (residual capacity protection)
static constexpr uint8_t SOC_PROTECTION_MASK = 0x08;

// What a set alarm event bit means for the user
enum class AlarmCategory : uint8_t {
  INTERNAL,      // undocumented bit used internally by the BMS ("Inside bit")
  STATE,         // operating state, e.g. waiting for a recharge
  WARNING,       // a limit was reached, the BMS did not act yet
  PROTECTION,    // the BMS acted, e.g. by opening the charge or discharge switch
  SYSTEM_FAULT,  // hardware, storage, clock or calibration fault of the BMS
};

struct AlarmBit {
  const char *name;
  AlarmCategory category;
};

// clang-format off
// Meaning of each bit of the alarm events 1-8 (Table 13 of the protocol). Internal bits ("Inside bit")
// are kept out of the text sensors, but still published by the bitmask sensors.
static constexpr AlarmBit ALARM_EVENT_BITS[8][8] = {
    {  // Alarm event 1: hardware faults
        {"Voltage sensor fault", AlarmCategory::SYSTEM_FAULT},
        {"Temperature sensor fault", AlarmCategory::SYSTEM_FAULT},
        {"Current sensor fault", AlarmCategory::SYSTEM_FAULT},
        {"Key switch fault", AlarmCategory::SYSTEM_FAULT},
        {"Cell voltage difference fault", AlarmCategory::SYSTEM_FAULT},
        {"Charge switch fault", AlarmCategory::SYSTEM_FAULT},
        {"Discharge switch fault", AlarmCategory::SYSTEM_FAULT},
        {"Current limit switch fault", AlarmCategory::SYSTEM_FAULT}
    },
    {  // Alarm event 2: cell and pack voltage
        {"Cell high voltage alarm", AlarmCategory::WARNING},
        {"Cell overvoltage protection", AlarmCategory::PROTECTION},
        {"Cell low voltage alarm", AlarmCategory::WARNING},
        {"Cell undervoltage protection", AlarmCategory::PROTECTION},
        {"Pack high voltage alarm", AlarmCategory::WARNING},
        {"Pack overvoltage protection", AlarmCategory::PROTECTION},
        {"Pack low voltage alarm", AlarmCategory::WARNING},
        {"Pack undervoltage protection", AlarmCategory::PROTECTION}
    },
    {  // Alarm event 3: cell temperature
        {"Charge high temperature alarm", AlarmCategory::WARNING},
        {"Charge overtemperature protection", AlarmCategory::PROTECTION},
        {"Charge low temperature alarm", AlarmCategory::WARNING},
        {"Charge undertemperature protection", AlarmCategory::PROTECTION},
        {"Discharge high temperature alarm", AlarmCategory::WARNING},
        {"Discharge overtemperature protection", AlarmCategory::PROTECTION},
        {"Discharge low temperature alarm", AlarmCategory::WARNING},
        {"Discharge undertemperature protection", AlarmCategory::PROTECTION}
    },
    {  // Alarm event 4: environment and power temperature
        {"Environment high temperature alarm", AlarmCategory::WARNING},
        {"Environment overtemperature protection", AlarmCategory::PROTECTION},
        {"Environment low temperature alarm", AlarmCategory::WARNING},
        {"Environment undertemperature protection", AlarmCategory::PROTECTION},
        {"MOSFET overtemperature protection", AlarmCategory::PROTECTION},
        {"MOSFET high temperature alarm", AlarmCategory::WARNING},
        {"Cell low temperature heating", AlarmCategory::STATE},
        {"Secondary trip protection", AlarmCategory::PROTECTION}
    },
    {  // Alarm event 5: current
        {"Charge overcurrent alarm", AlarmCategory::WARNING},
        {"Charge overcurrent protection", AlarmCategory::PROTECTION},
        {"Discharge overcurrent alarm", AlarmCategory::WARNING},
        {"Discharge overcurrent protection", AlarmCategory::PROTECTION},
        {"Transient overcurrent protection", AlarmCategory::PROTECTION},
        {"Output short circuit protection", AlarmCategory::PROTECTION},
        {"Transient overcurrent lockout", AlarmCategory::PROTECTION},
        {"Output short circuit lockout", AlarmCategory::PROTECTION}
    },
    {  // Alarm event 6: charge and output
        {"Charge high voltage protection", AlarmCategory::PROTECTION},
        {"Intermittent recharge waiting", AlarmCategory::STATE},
        {"Residual capacity alarm", AlarmCategory::WARNING},
        {"Residual capacity protection", AlarmCategory::PROTECTION},
        {"Cell low voltage charging prohibition", AlarmCategory::PROTECTION},
        {"Output reverse polarity protection", AlarmCategory::PROTECTION},
        {"Output connection fault", AlarmCategory::SYSTEM_FAULT},
        {nullptr, AlarmCategory::INTERNAL}
    },
    {  // Alarm event 7: charging wait states
        {nullptr, AlarmCategory::INTERNAL},
        {nullptr, AlarmCategory::INTERNAL},
        {nullptr, AlarmCategory::INTERNAL},
        {nullptr, AlarmCategory::INTERNAL},
        {"Automatic charging waiting", AlarmCategory::STATE},
        {"Manual charging waiting", AlarmCategory::STATE},
        {nullptr, AlarmCategory::INTERNAL},
        {nullptr, AlarmCategory::INTERNAL}
    },
    {  // Alarm event 8: storage, clock and calibration
        {"EEPROM storage fault", AlarmCategory::SYSTEM_FAULT},
        {"Real-time clock error", AlarmCategory::SYSTEM_FAULT},
        {"Voltage calibration not performed", AlarmCategory::SYSTEM_FAULT},
        {"Current calibration not performed", AlarmCategory::SYSTEM_FAULT},
        {"Zero calibration not performed", AlarmCategory::SYSTEM_FAULT},
        {"Calendar not synchronized", AlarmCategory::SYSTEM_FAULT},
        {nullptr, AlarmCategory::INTERNAL},
        {nullptr, AlarmCategory::INTERNAL}
    }
};
// clang-format on

void SeplosBms::on_seplos_modbus_data(const std::vector<uint8_t> &data) {
  this->reset_online_status_tracker_();

  // Alarm frames (CID2=0x44 response) are structurally smaller than telemetry frames.
  // For M=8..16 cells, N=6 temps: alarm max=55 bytes, telemetry min=61 bytes.
  // num_of_cells   telemetry_frame_size   alarm_frame_size
  // 8              ~65                    43-45
  // 14             77                     51
  // 15             79                     52-54
  // 16             81                     55
  if (data.size() >= 9 && data.size() < 60 && data[8] >= 8 && data[8] <= 16) {
    this->on_alarm_data_(data);
    return;
  }

  if (data.size() >= 44 && data[8] >= 8 && data[8] <= 16) {
    this->on_telemetry_data_(data);
    return;
  }

  char hex_buf[format_hex_pretty_size(MAX_HEX_DUMP_BYTES)];
  ESP_LOGW(TAG, "Unhandled data received (data_len: 0x%02X): %s", data[5], format_hex_pretty_to(hex_buf, data, '.'));
}

void SeplosBms::on_telemetry_data_(const std::vector<uint8_t> &data) {
  auto seplos_get_16bit = [&](size_t i) -> uint16_t {
    return (uint16_t(data[i + 0]) << 8) | (uint16_t(data[i + 1]) << 0);
  };

  ESP_LOGI(TAG, "Telemetry frame (%zu bytes) received", data.size());
  log_hex_chunked(TAG, data.data(), data.size());

  // ->
  // 0x2000460010960001100CD70CE90CF40CD60CEF0CE50CE10CDC0CE90CF00CE80CEF0CEA0CDA0CDE0CD8060BA60BA00B970BA60BA50BA2FD5C14A0344E0A426803134650004603E8149F0000000000000000
  // 0x26004600307600011000000000000000000000000000000000000000000000000000000000000000000608530853085308530BAC0B9000000000002D0213880001E6B8
  //
  // *Data*
  //
  // Byte   Address Content: Description                      Decoded content               Coeff./Unit
  //   0    0x20             Protocol version      VER        2.0
  //   1    0x00             Device address        ADR
  //   2    0x46             Device type           CID1       Lithium iron phosphate battery BMS
  //   3    0x00             Function code         CID2       0x00: Normal, 0x01 VER error, 0x02 Chksum error, ...
  //   4    0x10             Data length checksum  LCHKSUM
  //   5    0x96             Data length           LENID      150 / 2 = 75
  //   6      0x00           Data flag
  //   7      0x01           Command group
  ESP_LOGV(TAG, "Command group: %d", data[7]);
  //   8      0x10           Number of cells                  16
  uint8_t cells = (this->override_cell_count_) ? this->override_cell_count_ : data[8];

  ESP_LOGV(TAG, "Number of cells: %d", cells);
  //   9      0x0C 0xD7      Cell voltage 1                   3287 * 0.001f = 3.287         V
  //   11     0x0C 0xE9      Cell voltage 2                   3305 * 0.001f = 3.305         V
  //   ...    ...            ...
  //   39     0x0C 0xD8      Cell voltage 16                                                V
  float min_cell_voltage = 100.0f;
  float max_cell_voltage = -100.0f;
  float average_cell_voltage = 0.0f;
  uint8_t min_voltage_cell = 0;
  uint8_t max_voltage_cell = 0;
  for (uint8_t i = 0; i < std::min((uint8_t) 16, cells); i++) {
    float cell_voltage = (float) seplos_get_16bit(9 + (i * 2)) * 0.001f;
    average_cell_voltage = average_cell_voltage + cell_voltage;
    if (cell_voltage < min_cell_voltage) {
      min_cell_voltage = cell_voltage;
      min_voltage_cell = i + 1;
    }
    if (cell_voltage > max_cell_voltage) {
      max_cell_voltage = cell_voltage;
      max_voltage_cell = i + 1;
    }
    this->publish_state_(this->cells_[i].cell_voltage_sensor_, cell_voltage);
  }
  average_cell_voltage = average_cell_voltage / cells;

  this->publish_state_(this->min_cell_voltage_sensor_, min_cell_voltage);
  this->publish_state_(this->max_cell_voltage_sensor_, max_cell_voltage);
  this->publish_state_(this->max_voltage_cell_sensor_, (float) max_voltage_cell);
  this->publish_state_(this->min_voltage_cell_sensor_, (float) min_voltage_cell);
  this->publish_state_(this->delta_cell_voltage_sensor_, max_cell_voltage - min_cell_voltage);
  this->publish_state_(this->average_cell_voltage_sensor_, average_cell_voltage);

  uint8_t offset = 9 + (cells * 2);

  //   41     0x06           Number of temperatures           6                             V
  uint8_t temperature_sensors = data[offset];
  ESP_LOGV(TAG, "Number of temperature sensors: %d", temperature_sensors);

  //   42     0x0B 0xA6      Temperature sensor 1             (2982 - 2731) * 0.1f = 25.1          °C
  //   44     0x0B 0xA0      Temperature sensor 2             (2976 - 2731) * 0.1f = 24.5          °C
  //   46     0x0B 0x97      Temperature sensor 3             (2967 - 2731) * 0.1f = 23.6          °C
  //   48     0x0B 0xA6      Temperature sensor 4             (2982 - 2731) * 0.1f = 25.1          °C
  //   50     0x0B 0xA5      Environment temperature          (2981 - 2731) * 0.1f = 25.0          °C
  //   52     0x0B 0xA2      Mosfet temperature               (2978 - 2731) * 0.1f = 24.7          °C
  for (uint8_t i = 0; i < std::min((uint8_t) 6, temperature_sensors); i++) {
    float raw_temperature = (float) seplos_get_16bit(offset + 1 + (i * 2));
    this->publish_state_(this->temperatures_[i].temperature_sensor_, (raw_temperature - 2731.0f) * 0.1f);
  }
  offset = offset + 1 + (temperature_sensors * 2);

  //   54     0xFD 0x5C      Charge/discharge current         signed int?                   A
  float current = (float) ((int16_t) seplos_get_16bit(offset)) * 0.01f;
  this->publish_state_(this->current_sensor_, current);

  //   56     0x14 0xA0      Total battery voltage            5280 * 0.01f = 52.80          V
  float total_voltage = (float) seplos_get_16bit(offset + 2) * 0.01f;
  this->publish_state_(this->total_voltage_sensor_, total_voltage);

  float power = total_voltage * current;
  this->publish_state_(this->power_sensor_, power);
  this->publish_state_(this->charging_power_sensor_, std::max(0.0f, power));               // 500W vs 0W -> 500W
  this->publish_state_(this->discharging_power_sensor_, std::abs(std::min(0.0f, power)));  // -500W vs 0W -> 500W

  //   58     0x34 0x4E      Residual capacity                13390 * 0.01f = 133.90        Ah
  this->publish_state_(this->residual_capacity_sensor_, (float) seplos_get_16bit(offset + 4) * 0.01f);

  //   60     0x0A           Custom number                    10
  //   61     0x42 0x68      Battery capacity                 17000 * 0.01f = 170.00        Ah
  this->publish_state_(this->battery_capacity_sensor_, (float) seplos_get_16bit(offset + 7) * 0.01f);

  //   63     0x03 0x13      Stage of charge                  787 * 0.1f = 78.7             %
  this->publish_state_(this->state_of_charge_sensor_, (float) seplos_get_16bit(offset + 9) * 0.1f);

  //   65     0x46 0x50      Rated capacity                   18000 * 0.01f = 180.00        Ah
  this->publish_state_(this->rated_capacity_sensor_, (float) seplos_get_16bit(offset + 11) * 0.01f);

  if (data.size() < offset + 13 + 2) {
    return;
  }

  //   67     0x00 0x46      Number of cycles                 70
  this->publish_state_(this->charging_cycles_sensor_, (float) seplos_get_16bit(offset + 13));

  if (data.size() < offset + 15 + 2) {
    return;
  }

  //   69     0x03 0xE8      State of health                  1000 * 0.1f = 100.0           %
  this->publish_state_(this->state_of_health_sensor_, (float) seplos_get_16bit(offset + 15) * 0.1f);

  if (data.size() < offset + 17 + 2) {
    return;
  }

  //   71     0x14 0x9F      Port voltage                     5279 * 0.01f = 52.79          V
  this->publish_state_(this->port_voltage_sensor_, (float) seplos_get_16bit(offset + 17) * 0.01f);

  //   73     0x00 0x00      Reserved
  //   75     0x00 0x00      Reserved
  //   77     0x00 0x00      Reserved
  //   79     0x00 0x00      Reserved
}

void SeplosBms::on_alarm_data_(const std::vector<uint8_t> &data) {
  ESP_LOGI(TAG, "Alarm frame (%zu bytes) received", data.size());
  log_hex_chunked(TAG, data.data(), data.size());

  // Frame layout (Table 11 of SEPLOS BMS Communication Protocol V2.0):
  //   data[6]       = DATA FLAG
  //   data[7]       = COMMAND GROUP (pack address)
  //   data[8]       = M  (number of cell alarm bytes, typically 15 or 16)
  //   data[9..8+M]  = M cell alarm bytes (0x00=normal, 0x01=lower, 0x02=upper, 0xF0=other)
  //   data[9+M]     = N  (number of temperature alarm bytes, typically 6)
  //   data[10+M..9+M+N] = N temperature alarm bytes
  //   data[10+M+N]  = charge/discharge current alarm
  //   data[11+M+N]  = total battery voltage alarm
  //   data[12+M+N]  = P  (number of custom bit alarms = 20)
  //   data[13+M+N]  = alarm event 1  (HW faults)
  //   data[14+M+N]  = alarm event 2  (voltage)
  //   data[15+M+N]  = alarm event 3  (cell temperature)
  //   data[16+M+N]  = alarm event 4  (environment temperature)
  //   data[17+M+N]  = alarm event 5  (current protection)
  //   data[18+M+N]  = alarm event 6  (charge/output protection)
  //   data[19+M+N]  = on-off state   (switch states)
  //   data[20+M+N]  = equilibrium state 1 (cells 1-8)
  //   data[21+M+N]  = equilibrium state 2 (cells 9-16)
  //   data[22+M+N]  = system state
  //   data[23+M+N]  = disconnection state 1 (cells 1-8)
  //   data[24+M+N]  = disconnection state 2 (cells 9-16)
  //   data[25+M+N]  = alarm event 7  (charging wait states)
  //   data[26+M+N]  = alarm event 8  (calibration faults)
  //   data[27+M+N..32+M+N] = reservation (6 bytes)

  if (data.size() < 9) {
    ESP_LOGW(TAG, "Alarm frame too short");
    return;
  }

  uint8_t cell_count = data[8];
  if (cell_count < 8 || cell_count > 16) {
    ESP_LOGW(TAG, "Alarm frame: invalid cell count %d", cell_count);
    return;
  }

  const size_t temp_count_offset = 9 + cell_count;
  if (data.size() <= temp_count_offset) {
    ESP_LOGW(TAG, "Alarm frame too short for temperature count");
    return;
  }

  uint8_t temp_count = data[temp_count_offset];
  if (temp_count > 8) {
    ESP_LOGW(TAG, "Alarm frame: invalid temperature count %d", temp_count);
    return;
  }

  // alarm_events_offset = start of alarm event 1, must have 14 bytes for events 1-8 + states
  const size_t alarm_events_offset = 9 + cell_count + 1 + temp_count + 3;
  if (data.size() < alarm_events_offset + 14) {
    ESP_LOGW(TAG, "Alarm frame too short for alarm events (size=%d, need=%d)", (int) data.size(),
             (int) (alarm_events_offset + 14));
    return;
  }

  uint8_t alarm_event1 = data[alarm_events_offset + 0];   // HW faults
  uint8_t alarm_event2 = data[alarm_events_offset + 1];   // voltage alarms
  uint8_t alarm_event3 = data[alarm_events_offset + 2];   // cell temperature
  uint8_t alarm_event4 = data[alarm_events_offset + 3];   // environment temperature
  uint8_t alarm_event5 = data[alarm_events_offset + 4];   // current protection
  uint8_t alarm_event6 = data[alarm_events_offset + 5];   // charge/output protection
  uint8_t on_off_state = data[alarm_events_offset + 6];   // switch states
  uint8_t eq_state1 = data[alarm_events_offset + 7];      // balancing cells 1-8
  uint8_t eq_state2 = data[alarm_events_offset + 8];      // balancing cells 9-16
  uint8_t system_state = data[alarm_events_offset + 9];   // system operational state
  uint8_t dis_state1 = data[alarm_events_offset + 10];    // disconnection cells 1-8
  uint8_t dis_state2 = data[alarm_events_offset + 11];    // disconnection cells 9-16
  uint8_t alarm_event7 = data[alarm_events_offset + 12];  // charging wait states
  uint8_t alarm_event8 = data[alarm_events_offset + 13];  // calibration faults

  // Voltage alarms (alarm_event2, Table 13)
  ESP_LOGD(TAG, "Alarm event 2 (voltage): 0x%02X", alarm_event2);
  ESP_LOGD(TAG, "  Bit0 Cell high voltage alarm: %s", ONOFF(alarm_event2 & 0x01));
  ESP_LOGD(TAG, "  Bit1 Cell overvoltage protection: %s", ONOFF(alarm_event2 & 0x02));
  ESP_LOGD(TAG, "  Bit2 Cell low voltage alarm: %s", ONOFF(alarm_event2 & 0x04));
  ESP_LOGD(TAG, "  Bit3 Cell undervoltage protection: %s", ONOFF(alarm_event2 & 0x08));
  ESP_LOGD(TAG, "  Bit4 Total voltage high alarm: %s", ONOFF(alarm_event2 & 0x10));
  ESP_LOGD(TAG, "  Bit5 Total voltage overvoltage protection: %s", ONOFF(alarm_event2 & 0x20));
  ESP_LOGD(TAG, "  Bit6 Total voltage low alarm: %s", ONOFF(alarm_event2 & 0x40));
  ESP_LOGD(TAG, "  Bit7 Total voltage undervoltage protection: %s", ONOFF(alarm_event2 & 0x80));
  this->publish_state_(this->voltage_protection_binary_sensor_, (alarm_event2 & VOLTAGE_PROTECTION_MASK) != 0);

  // Temperature alarms (alarm_event3, Table 13)
  ESP_LOGD(TAG, "Alarm event 3 (temperature): 0x%02X", alarm_event3);
  ESP_LOGD(TAG, "  Bit0 Charge high temperature alarm: %s", ONOFF(alarm_event3 & 0x01));
  ESP_LOGD(TAG, "  Bit1 Charge over temperature protection: %s", ONOFF(alarm_event3 & 0x02));
  ESP_LOGD(TAG, "  Bit2 Charge low temperature alarm: %s", ONOFF(alarm_event3 & 0x04));
  ESP_LOGD(TAG, "  Bit3 Charge under temperature protection: %s", ONOFF(alarm_event3 & 0x08));
  ESP_LOGD(TAG, "  Bit4 Discharge high temperature alarm: %s", ONOFF(alarm_event3 & 0x10));
  ESP_LOGD(TAG, "  Bit5 Discharge over temperature protection: %s", ONOFF(alarm_event3 & 0x20));
  ESP_LOGD(TAG, "  Bit6 Discharge low temperature alarm: %s", ONOFF(alarm_event3 & 0x40));
  ESP_LOGD(TAG, "  Bit7 Discharge under temperature protection: %s", ONOFF(alarm_event3 & 0x80));
  this->publish_state_(this->temperature_protection_binary_sensor_,
                       (alarm_event3 & TEMPERATURE_PROTECTION_MASK) != 0 ||
                           (alarm_event4 & ENVIRONMENT_TEMPERATURE_PROTECTION_MASK) != 0);

  // Current protection (alarm_event5, Table 13)
  ESP_LOGD(TAG, "Alarm event 5 (current): 0x%02X", alarm_event5);
  ESP_LOGD(TAG, "  Bit0 Charging overcurrent alarm: %s", ONOFF(alarm_event5 & 0x01));
  ESP_LOGD(TAG, "  Bit1 Charging overcurrent protection: %s", ONOFF(alarm_event5 & 0x02));
  ESP_LOGD(TAG, "  Bit2 Discharge overcurrent alarm: %s", ONOFF(alarm_event5 & 0x04));
  ESP_LOGD(TAG, "  Bit3 Discharge overcurrent protection: %s", ONOFF(alarm_event5 & 0x08));
  ESP_LOGD(TAG, "  Bit4 Transient overcurrent protection: %s", ONOFF(alarm_event5 & 0x10));
  ESP_LOGD(TAG, "  Bit5 Output short circuit protection: %s", ONOFF(alarm_event5 & 0x20));
  ESP_LOGD(TAG, "  Bit6 Transient overcurrent lockout: %s", ONOFF(alarm_event5 & 0x40));
  ESP_LOGD(TAG, "  Bit7 Output short circuit lockout: %s", ONOFF(alarm_event5 & 0x80));
  this->publish_state_(this->current_protection_binary_sensor_, (alarm_event5 & CURRENT_PROTECTION_MASK) != 0);

  // Output/SOC protection (alarm_event6, Table 13)
  ESP_LOGD(TAG, "Alarm event 6 (output): 0x%02X", alarm_event6);
  ESP_LOGD(TAG, "  Bit0 Charging high voltage protection: %s", ONOFF(alarm_event6 & 0x01));
  ESP_LOGD(TAG, "  Bit1 Intermittent recharge waiting: %s", ONOFF(alarm_event6 & 0x02));
  ESP_LOGD(TAG, "  Bit2 Residual capacity alarm: %s", ONOFF(alarm_event6 & 0x04));
  ESP_LOGD(TAG, "  Bit3 Residual capacity protection: %s", ONOFF(alarm_event6 & 0x08));
  ESP_LOGD(TAG, "  Bit4 Cell low voltage charging prohibition: %s", ONOFF(alarm_event6 & 0x10));
  ESP_LOGD(TAG, "  Bit5 Output reverse polarity protection: %s", ONOFF(alarm_event6 & 0x20));
  ESP_LOGD(TAG, "  Bit6 Output connection fault: %s", ONOFF(alarm_event6 & 0x40));
  this->publish_state_(this->soc_protection_binary_sensor_, (alarm_event6 & SOC_PROTECTION_MASK) != 0);

  // Switch states (on-off state, Table 13)
  ESP_LOGD(TAG, "On-off state: 0x%02X", on_off_state);
  ESP_LOGD(TAG, "  Bit0 Discharge switch: %s", ONOFF(on_off_state & 0x01));
  ESP_LOGD(TAG, "  Bit1 Charge switch: %s", ONOFF(on_off_state & 0x02));
  ESP_LOGD(TAG, "  Bit2 Current limit switch: %s", ONOFF(on_off_state & 0x04));
  ESP_LOGD(TAG, "  Bit3 Heating switch: %s", ONOFF(on_off_state & 0x08));
  this->publish_state_(this->discharging_binary_sensor_, (on_off_state & 0x01) != 0);
  this->publish_state_(this->charging_binary_sensor_, (on_off_state & 0x02) != 0);

  // Alarm event bitmask sensors
  this->publish_state_(this->alarm_event1_bitmask_sensor_, (float) alarm_event1);
  this->publish_state_(this->alarm_event2_bitmask_sensor_, (float) alarm_event2);
  this->publish_state_(this->alarm_event3_bitmask_sensor_, (float) alarm_event3);
  this->publish_state_(this->alarm_event4_bitmask_sensor_, (float) alarm_event4);
  this->publish_state_(this->alarm_event5_bitmask_sensor_, (float) alarm_event5);
  this->publish_state_(this->alarm_event6_bitmask_sensor_, (float) alarm_event6);
  this->publish_state_(this->alarm_event7_bitmask_sensor_, (float) alarm_event7);
  this->publish_state_(this->alarm_event8_bitmask_sensor_, (float) alarm_event8);

  // Balancing states
  uint16_t balancing_combined = uint16_t(eq_state1) | (uint16_t(eq_state2) << 8);
  ESP_LOGD(TAG, "Balancing: eq1=0x%02X eq2=0x%02X combined=0x%04X", eq_state1, eq_state2, balancing_combined);
  this->publish_state_(this->balancing_bitmask_sensor_, (float) balancing_combined);
  this->publish_state_(this->balancing_binary_sensor_, balancing_combined != 0);

  // System state
  ESP_LOGD(TAG, "System state: 0x%02X", system_state);
  ESP_LOGD(TAG, "  Bit0 Discharge: %s", ONOFF(system_state & 0x01));
  ESP_LOGD(TAG, "  Bit1 Charge: %s", ONOFF(system_state & 0x02));
  ESP_LOGD(TAG, "  Bit2 Floating charge: %s", ONOFF(system_state & 0x04));
  ESP_LOGD(TAG, "  Bit4 Standby: %s", ONOFF(system_state & 0x10));
  ESP_LOGD(TAG, "  Bit5 Shutdown: %s", ONOFF(system_state & 0x20));
  this->publish_state_(this->system_status_bitmask_sensor_, (float) system_state);

  // Disconnection states
  uint16_t disconnection_combined = uint16_t(dis_state1) | (uint16_t(dis_state2) << 8);
  ESP_LOGD(TAG, "Disconnection: dis1=0x%02X dis2=0x%02X combined=0x%04X", dis_state1, dis_state2,
           disconnection_combined);
  this->publish_state_(this->disconnection_bitmask_sensor_, (float) disconnection_combined);

  const uint8_t alarm_events[8] = {alarm_event1, alarm_event2, alarm_event3, alarm_event4,
                                   alarm_event5, alarm_event6, alarm_event7, alarm_event8};
  this->publish_alarm_events_(alarm_events);
}

void SeplosBms::dump_config() {
  ESP_LOGCONFIG(TAG, "SeplosBms:");
  LOG_BINARY_SENSOR("", "Charging", this->charging_binary_sensor_);
  LOG_BINARY_SENSOR("", "Discharging", this->discharging_binary_sensor_);
  LOG_BINARY_SENSOR("", "Voltage Protection", this->voltage_protection_binary_sensor_);
  LOG_BINARY_SENSOR("", "Temperature Protection", this->temperature_protection_binary_sensor_);
  LOG_BINARY_SENSOR("", "Current Protection", this->current_protection_binary_sensor_);
  LOG_BINARY_SENSOR("", "SOC Protection", this->soc_protection_binary_sensor_);
  LOG_BINARY_SENSOR("", "Warning", this->warning_binary_sensor_);
  LOG_BINARY_SENSOR("", "Protection", this->protection_binary_sensor_);
  LOG_BINARY_SENSOR("", "System Fault", this->system_fault_binary_sensor_);
  LOG_SENSOR("", "Minimum Cell Voltage", this->min_cell_voltage_sensor_);
  LOG_SENSOR("", "Maximum Cell Voltage", this->max_cell_voltage_sensor_);
  LOG_SENSOR("", "Minimum Voltage Cell", this->min_voltage_cell_sensor_);
  LOG_SENSOR("", "Maximum Voltage Cell", this->max_voltage_cell_sensor_);
  LOG_SENSOR("", "Delta Cell Voltage", this->delta_cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 1", this->cells_[0].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 2", this->cells_[1].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 3", this->cells_[2].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 4", this->cells_[3].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 5", this->cells_[4].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 6", this->cells_[5].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 7", this->cells_[6].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 8", this->cells_[7].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 9", this->cells_[8].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 10", this->cells_[9].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 11", this->cells_[10].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 12", this->cells_[11].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 13", this->cells_[12].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 14", this->cells_[13].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 15", this->cells_[14].cell_voltage_sensor_);
  LOG_SENSOR("", "Cell Voltage 16", this->cells_[15].cell_voltage_sensor_);
  LOG_SENSOR("", "Temperature 1", this->temperatures_[0].temperature_sensor_);
  LOG_SENSOR("", "Temperature 2", this->temperatures_[1].temperature_sensor_);
  LOG_SENSOR("", "Temperature 3", this->temperatures_[2].temperature_sensor_);
  LOG_SENSOR("", "Temperature 4", this->temperatures_[3].temperature_sensor_);
  LOG_SENSOR("", "Temperature 5", this->temperatures_[4].temperature_sensor_);
  LOG_SENSOR("", "Temperature 6", this->temperatures_[5].temperature_sensor_);
  LOG_SENSOR("", "Total Voltage", this->total_voltage_sensor_);
  LOG_SENSOR("", "Current", this->current_sensor_);
  LOG_SENSOR("", "Power", this->power_sensor_);
  LOG_SENSOR("", "Charging Power", this->charging_power_sensor_);
  LOG_SENSOR("", "Discharging Power", this->discharging_power_sensor_);
  LOG_SENSOR("", "Charging cycles", this->charging_cycles_sensor_);
  LOG_SENSOR("", "State of charge", this->state_of_charge_sensor_);
  LOG_SENSOR("", "Residual capacity", this->residual_capacity_sensor_);
  LOG_SENSOR("", "Battery capacity", this->battery_capacity_sensor_);
  LOG_SENSOR("", "Rated capacity", this->rated_capacity_sensor_);
  LOG_SENSOR("", "Average Cell Voltage", this->average_cell_voltage_sensor_);
  LOG_SENSOR("", "State of health", this->state_of_health_sensor_);
  LOG_SENSOR("", "Port Voltage", this->port_voltage_sensor_);

  LOG_SENSOR("", "Alarm Event 1 Bitmask", this->alarm_event1_bitmask_sensor_);
  LOG_SENSOR("", "Alarm Event 2 Bitmask", this->alarm_event2_bitmask_sensor_);
  LOG_SENSOR("", "Alarm Event 3 Bitmask", this->alarm_event3_bitmask_sensor_);
  LOG_SENSOR("", "Alarm Event 4 Bitmask", this->alarm_event4_bitmask_sensor_);
  LOG_SENSOR("", "Alarm Event 5 Bitmask", this->alarm_event5_bitmask_sensor_);
  LOG_SENSOR("", "Alarm Event 6 Bitmask", this->alarm_event6_bitmask_sensor_);
  LOG_SENSOR("", "Alarm Event 7 Bitmask", this->alarm_event7_bitmask_sensor_);
  LOG_SENSOR("", "Alarm Event 8 Bitmask", this->alarm_event8_bitmask_sensor_);
  LOG_SENSOR("", "Balancing Bitmask", this->balancing_bitmask_sensor_);
  LOG_SENSOR("", "Disconnection Bitmask", this->disconnection_bitmask_sensor_);
  LOG_SENSOR("", "System Status Bitmask", this->system_status_bitmask_sensor_);

  LOG_BINARY_SENSOR("", "Balancing", this->balancing_binary_sensor_);

  LOG_TEXT_SENSOR("", "Errors", this->errors_text_sensor_);
  LOG_TEXT_SENSOR("", "Warning", this->warning_text_sensor_);
  LOG_TEXT_SENSOR("", "Protection", this->protection_text_sensor_);
  LOG_TEXT_SENSOR("", "System Fault", this->system_fault_text_sensor_);
}

float SeplosBms::get_setup_priority() const {
  // After UART bus
  return setup_priority::BUS - 1.0f;
}

void SeplosBms::update() {
  this->track_online_status_();

  // Alternate between the telemetry (0x42) and the alarm (0x44) request, so a single request is pending on the
  // bus at a time. The responses are routed by their length, not by the last request.
  this->send(this->request_alarms_ ? 0x44 : 0x42, this->pack_);
  this->request_alarms_ = !this->request_alarms_;
}

void SeplosBms::publish_state_(binary_sensor::BinarySensor *binary_sensor, const bool &state) {
  if (binary_sensor == nullptr)
    return;

  binary_sensor->publish_state(state);
}

void SeplosBms::invalidate_state_(binary_sensor::BinarySensor *binary_sensor) {
  if (binary_sensor == nullptr)
    return;

  binary_sensor->invalidate_state();
}

void SeplosBms::publish_state_(sensor::Sensor *sensor, float value) {
  if (sensor == nullptr)
    return;

  sensor->publish_state(value);
}

void SeplosBms::publish_state_(text_sensor::TextSensor *text_sensor, const std::string &state) {
  if (text_sensor == nullptr)
    return;

  text_sensor->publish_state(state);
}

void SeplosBms::track_online_status_() {
  if (this->no_response_count_ < MAX_NO_RESPONSE_COUNT) {
    this->no_response_count_++;
  }
  if (this->no_response_count_ == MAX_NO_RESPONSE_COUNT) {
    this->publish_device_unavailable_();
    this->no_response_count_++;
  }
}

void SeplosBms::reset_online_status_tracker_() {
  this->no_response_count_ = 0;
  this->publish_state_(this->online_status_binary_sensor_, true);
}

void SeplosBms::publish_device_unavailable_() {
  this->publish_state_(this->online_status_binary_sensor_, false);

  // The states are unknown while offline: false would report "no protection active"
  this->invalidate_state_(this->charging_binary_sensor_);
  this->invalidate_state_(this->discharging_binary_sensor_);
  this->invalidate_state_(this->balancing_binary_sensor_);
  this->invalidate_state_(this->voltage_protection_binary_sensor_);
  this->invalidate_state_(this->temperature_protection_binary_sensor_);
  this->invalidate_state_(this->current_protection_binary_sensor_);
  this->invalidate_state_(this->soc_protection_binary_sensor_);
  this->invalidate_state_(this->warning_binary_sensor_);
  this->invalidate_state_(this->protection_binary_sensor_);
  this->invalidate_state_(this->system_fault_binary_sensor_);

  this->publish_state_(this->errors_text_sensor_, "Offline");
  this->publish_state_(this->warning_text_sensor_, "Offline");
  this->publish_state_(this->protection_text_sensor_, "Offline");
  this->publish_state_(this->system_fault_text_sensor_, "Offline");

  this->publish_state_(this->min_cell_voltage_sensor_, NAN);
  this->publish_state_(this->max_cell_voltage_sensor_, NAN);
  this->publish_state_(this->min_voltage_cell_sensor_, NAN);
  this->publish_state_(this->max_voltage_cell_sensor_, NAN);
  this->publish_state_(this->delta_cell_voltage_sensor_, NAN);
  this->publish_state_(this->average_cell_voltage_sensor_, NAN);
  this->publish_state_(this->total_voltage_sensor_, NAN);
  this->publish_state_(this->current_sensor_, NAN);
  this->publish_state_(this->power_sensor_, NAN);
  this->publish_state_(this->charging_power_sensor_, NAN);
  this->publish_state_(this->discharging_power_sensor_, NAN);
  this->publish_state_(this->state_of_charge_sensor_, NAN);
  this->publish_state_(this->residual_capacity_sensor_, NAN);
  this->publish_state_(this->battery_capacity_sensor_, NAN);
  this->publish_state_(this->rated_capacity_sensor_, NAN);
  this->publish_state_(this->charging_cycles_sensor_, NAN);
  this->publish_state_(this->state_of_health_sensor_, NAN);
  this->publish_state_(this->port_voltage_sensor_, NAN);

  // Alarm event bitmask sensors
  this->publish_state_(this->alarm_event1_bitmask_sensor_, NAN);
  this->publish_state_(this->alarm_event2_bitmask_sensor_, NAN);
  this->publish_state_(this->alarm_event3_bitmask_sensor_, NAN);
  this->publish_state_(this->alarm_event4_bitmask_sensor_, NAN);
  this->publish_state_(this->alarm_event5_bitmask_sensor_, NAN);
  this->publish_state_(this->alarm_event6_bitmask_sensor_, NAN);
  this->publish_state_(this->alarm_event7_bitmask_sensor_, NAN);
  this->publish_state_(this->alarm_event8_bitmask_sensor_, NAN);

  // Balancing and disconnection sensors
  this->publish_state_(this->balancing_bitmask_sensor_, NAN);
  this->publish_state_(this->disconnection_bitmask_sensor_, NAN);
  this->publish_state_(this->system_status_bitmask_sensor_, NAN);

  for (auto &temperature : this->temperatures_) {
    this->publish_state_(temperature.temperature_sensor_, NAN);
  }

  for (auto &cell : this->cells_) {
    this->publish_state_(cell.cell_voltage_sensor_, NAN);
  }
}

void SeplosBms::publish_alarm_events_(const uint8_t *alarm_events) {
  std::string errors, warnings, protections, system_faults;
  auto append = [](std::string &text, const char *name) {
    if (!text.empty())
      text.append("; ");
    text.append(name);
  };

  for (uint8_t event = 0; event < 8; event++) {
    for (uint8_t bit = 0; bit < 8; bit++) {
      if ((alarm_events[event] & (1 << bit)) == 0)
        continue;

      const AlarmBit &alarm = ALARM_EVENT_BITS[event][bit];
      switch (alarm.category) {
        case AlarmCategory::INTERNAL:
          continue;
        case AlarmCategory::STATE:
          break;
        case AlarmCategory::WARNING:
          append(warnings, alarm.name);
          break;
        case AlarmCategory::PROTECTION:
          append(protections, alarm.name);
          break;
        case AlarmCategory::SYSTEM_FAULT:
          append(system_faults, alarm.name);
          break;
      }
      append(errors, alarm.name);
    }
  }

  this->publish_state_(this->warning_binary_sensor_, !warnings.empty());
  this->publish_state_(this->protection_binary_sensor_, !protections.empty());
  this->publish_state_(this->system_fault_binary_sensor_, !system_faults.empty());
  this->publish_state_(this->errors_text_sensor_, errors);
  this->publish_state_(this->warning_text_sensor_, warnings);
  this->publish_state_(this->protection_text_sensor_, protections);
  this->publish_state_(this->system_fault_text_sensor_, system_faults);
}

}  // namespace esphome::seplos_bms

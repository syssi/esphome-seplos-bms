#pragma once
#include "esphome/components/seplos_bms/seplos_bms.h"

namespace esphome::seplos_bms::testing {

class TestableSeplosBms : public SeplosBms {
 public:
  void update() override {}

  // Simulates update cycles without a response from the BMS
  void miss_responses(int count) {
    for (int i = 0; i < count; i++)
      this->track_online_status_();
  }
};

}  // namespace esphome::seplos_bms::testing

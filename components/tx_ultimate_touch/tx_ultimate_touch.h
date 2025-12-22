#pragma once

#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/output/binary_output.h"

namespace esphome {
namespace tx_ultimate_touch {

// UART Protocol Constants
static constexpr uint8_t FRAME_HEADER_0 = 0xAA;
static constexpr uint8_t FRAME_HEADER_1 = 0x55;
static constexpr uint8_t FRAME_SIZE = 8;  // Minimum bytes needed for touch data

// Touch states from MCU
static constexpr uint8_t TOUCH_STATE_RELEASE = 1;
static constexpr uint8_t TOUCH_STATE_PRESS = 2;
static constexpr uint8_t TOUCH_STATE_SWIPE = 3;
static constexpr uint8_t TOUCH_STATE_MULTI_TOUCH = 11;
static constexpr uint8_t TOUCH_STATE_SWIPE_RIGHT = 12;
static constexpr uint8_t TOUCH_STATE_SWIPE_LEFT = 13;

// Long press offset
static constexpr uint8_t LONG_PRESS_OFFSET = 16;

// Maximum vibration pattern steps (fixed size avoids heap allocation)
static constexpr uint8_t MAX_VIBRATION_STEPS = 8;

/**
 * Touch event data - compact structure
 */
struct TouchPoint {
  uint8_t x;              // Touch position (1-10)
  uint8_t button;         // Mapped button (1-4)
  uint8_t state;          // Touch state
  uint8_t touch_count;    // Multi-touch count
  bool is_long_press;
};

/**
 * Fixed-size vibration pattern - no heap allocation
 */
struct VibrationPattern {
  uint16_t durations[MAX_VIBRATION_STEPS];
  uint8_t length;
  
  VibrationPattern() : length(0) {}
  VibrationPattern(std::initializer_list<uint16_t> init) : length(0) {
    for (auto d : init) {
      if (length < MAX_VIBRATION_STEPS) durations[length++] = d;
    }
  }
  
  bool empty() const { return length == 0; }
  uint8_t size() const { return length; }
};

// Predefined patterns (commonly used only)
namespace patterns {
  inline VibrationPattern double_tap() { return {50, 50, 50}; }
  inline VibrationPattern triple_tap() { return {50, 50, 50, 50, 50}; }
}

/**
 * TX Ultimate Touch Component - Optimized for MCU
 */
class TxUltimateTouchComponent : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_gang_count(uint8_t count) { gang_count_ = count; }
  void set_vibrator_output(output::BinaryOutput *output) { vibrator_ = output; }

  void vibrate(uint16_t duration_ms);
  void vibrate_pattern(const VibrationPattern &pattern);
  void stop_vibration();

  Trigger<TouchPoint> *get_press_trigger() { return &press_trigger_; }
  Trigger<TouchPoint> *get_release_trigger() { return &release_trigger_; }
  Trigger<TouchPoint> *get_long_press_trigger() { return &long_press_trigger_; }
  Trigger<TouchPoint> *get_multi_touch_trigger() { return &multi_touch_trigger_; }
  Trigger<TouchPoint> *get_swipe_left_trigger() { return &swipe_left_trigger_; }
  Trigger<TouchPoint> *get_swipe_right_trigger() { return &swipe_right_trigger_; }

 protected:
  void process_frame_();
  int get_touch_state_();
  int get_touch_position_();
  uint8_t position_to_button_(uint8_t pos) const;
  void update_vibration_();

  // Configuration
  uint8_t gang_count_{1};
  
  // Hardware
  output::BinaryOutput *vibrator_{nullptr};
  
  // UART buffer (15 bytes like reference implementation)
  uint8_t buf_[15];
  uint8_t idx_{0};
  bool frame_processed_{false};
  
  // Vibration state
  VibrationPattern pattern_;
  uint32_t vib_start_{0};
  uint8_t vib_step_{0};
  bool vib_active_{false};
  
  // Event triggers
  Trigger<TouchPoint> press_trigger_;
  Trigger<TouchPoint> release_trigger_;
  Trigger<TouchPoint> long_press_trigger_;
  Trigger<TouchPoint> multi_touch_trigger_;
  Trigger<TouchPoint> swipe_left_trigger_;
  Trigger<TouchPoint> swipe_right_trigger_;
};

}  // namespace tx_ultimate_touch
}  // namespace esphome

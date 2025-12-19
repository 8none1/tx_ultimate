#pragma once

#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/output/binary_output.h"
#include <vector>

namespace esphome {
namespace tx_ultimate_touch {

static const char *const TAG = "tx_ultimate_touch";

/**
 * UART Protocol Constants
 * 
 * Frame format from touch MCU:
 * - Bytes 0-3: Header (0xAA 0x55 0x01 0x02)
 * - Byte 4: Touch state
 * - Byte 5: Additional state data / position for some events
 * - Byte 6: Touch position (1-10 from left to right)
 * - Bytes 6-7: Touch bitmap for multi-touch detection
 */
static constexpr uint8_t FRAME_HEADER_0 = 0xAA;  // 170 decimal
static constexpr uint8_t FRAME_HEADER_1 = 0x55;  // 85 decimal
static constexpr uint8_t FRAME_HEADER_2 = 0x01;
static constexpr uint8_t FRAME_HEADER_3 = 0x02;
static constexpr size_t FRAME_BUFFER_SIZE = 15;

// Touch states from the MCU
static constexpr uint8_t TOUCH_STATE_RELEASE = 1;
static constexpr uint8_t TOUCH_STATE_PRESS = 2;
static constexpr uint8_t TOUCH_STATE_SWIPE = 3;
static constexpr uint8_t TOUCH_STATE_MULTI_TOUCH = 11;
static constexpr uint8_t TOUCH_STATE_SWIPE_RIGHT = 12;
static constexpr uint8_t TOUCH_STATE_SWIPE_LEFT = 13;

// Long press is detected when release position >= 17
static constexpr uint8_t LONG_PRESS_OFFSET = 16;

/**
 * Touch event data passed to callbacks
 */
struct TouchPoint {
  uint8_t x;              // Touch position (1-10, left to right)
  uint8_t button;         // Mapped button number (1-4 based on gang count)
  uint8_t state;          // Raw state from MCU
  uint8_t touch_count;    // Number of simultaneous touch points (for multi-touch)
  bool is_long_press;     // Whether this was a long press release
  
  // Helper to get state as string for logging
  const char *state_str() const {
    switch (state) {
      case TOUCH_STATE_RELEASE: return is_long_press ? "LONG_PRESS_RELEASE" : "RELEASE";
      case TOUCH_STATE_PRESS: return "PRESS";
      case TOUCH_STATE_SWIPE: return "SWIPE";
      case TOUCH_STATE_MULTI_TOUCH: return "MULTI_TOUCH";
      case TOUCH_STATE_SWIPE_RIGHT: return "SWIPE_RIGHT";
      case TOUCH_STATE_SWIPE_LEFT: return "SWIPE_LEFT";
      default: return "UNKNOWN";
    }
  }
};

/**
 * Vibration pattern definition
 * Durations alternate between on and off, starting with on.
 * Example: {50, 30, 50} = 50ms on, 30ms off, 50ms on
 */
struct VibrationPattern {
  std::vector<uint16_t> durations;
  
  VibrationPattern() = default;
  VibrationPattern(std::initializer_list<uint16_t> init) : durations(init) {}
  
  bool empty() const { return durations.empty(); }
  size_t size() const { return durations.size(); }
};

/**
 * Predefined vibration patterns
 * 
 * The vibrator is a simple on/off motor (GPIO21), not PWM.
 * Patterns are created by timed on/off sequences.
 */
namespace patterns {
  // Single pulses of varying length
  inline VibrationPattern single_short() { return {50}; }
  inline VibrationPattern single_medium() { return {100}; }
  inline VibrationPattern single_long() { return {200}; }
  
  // Multiple taps
  inline VibrationPattern double_tap() { return {50, 50, 50}; }
  inline VibrationPattern triple_tap() { return {50, 50, 50, 50, 50}; }
  
  // Feedback patterns
  inline VibrationPattern success() { return {30, 30, 30, 30, 100}; }   // short-short-long
  inline VibrationPattern error_pattern() { return {150, 50, 30, 50, 30}; }     // long-short-short
  inline VibrationPattern warning() { return {100, 100, 100}; }         // medium-medium
  
  // Gentle patterns
  inline VibrationPattern pulse() { return {20, 20, 30, 20, 40, 20, 30, 20, 20}; }
  inline VibrationPattern heartbeat() { return {60, 60, 100, 200}; }    // like a heartbeat
}

/**
 * TX Ultimate Touch Component
 * 
 * Handles UART communication with the TX Ultimate's touch MCU.
 * Provides callbacks for various touch events and vibration control.
 * 
 * Touch events:
 * - on_press: Finger touches surface (fires immediately)
 * - on_release: Finger lifts (after short press, swipe, or multi-touch)
 * - on_long_press_release: Finger lifts after holding ~5 seconds
 * - on_multi_touch: Multiple fingers detected simultaneously
 * - on_swipe_left: Finger swiped left (followed by on_release)
 * - on_swipe_right: Finger swiped right (followed by on_release)
 * 
 * The touch surface has 10 sensor points (x: 1-10, left to right).
 * These are mapped to buttons (1-N) based on gang_count configuration.
 */
class TxUltimateTouchComponent : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  // Configuration setters (called from Python during code generation)
  void set_gang_count(uint8_t count) { this->gang_count_ = count; }
  void set_vibrator_output(output::BinaryOutput *output) { this->vibrator_ = output; }

  // Vibration control - callable from lambdas in YAML
  void vibrate(uint16_t duration_ms);
  void vibrate_pattern(const VibrationPattern &pattern);
  void stop_vibration();

  // Trigger getters for automations
  Trigger<TouchPoint> *get_press_trigger() { return &this->press_trigger_; }
  Trigger<TouchPoint> *get_release_trigger() { return &this->release_trigger_; }
  Trigger<TouchPoint> *get_long_press_trigger() { return &this->long_press_trigger_; }
  Trigger<TouchPoint> *get_multi_touch_trigger() { return &this->multi_touch_trigger_; }
  Trigger<TouchPoint> *get_swipe_left_trigger() { return &this->swipe_left_trigger_; }
  Trigger<TouchPoint> *get_swipe_right_trigger() { return &this->swipe_right_trigger_; }

 protected:
  // UART processing
  void handle_uart_();
  void handle_frame_();
  bool validate_header_() const;
  
  // Touch state interpretation (following SmartHome-yourself's reverse engineering)
  uint8_t get_touch_state_() const;
  uint8_t get_touch_position_() const;
  
  // Touch event handling
  void send_touch_event_(TouchPoint tp);
  uint8_t position_to_button_(uint8_t position) const;
  uint8_t count_touch_points_() const;
  
  // Vibration state machine
  void update_vibration_();

  // Configuration
  uint8_t gang_count_{1};
  
  // Hardware
  output::BinaryOutput *vibrator_{nullptr};
  
  // UART parsing - simple approach like SmartHome-yourself
  uint8_t frame_buffer_[FRAME_BUFFER_SIZE]{};
  size_t frame_index_{0};
  
  // Boot byte capture for debugging
  bool boot_capture_enabled_{false};
  uint32_t boot_capture_start_{0};
  std::vector<uint8_t> boot_bytes_;
  
  // Vibration state machine
  bool vibration_active_{false};
  uint32_t vibration_phase_start_{0};
  VibrationPattern current_pattern_;
  size_t pattern_step_{0};
  bool motor_on_{false};
  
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

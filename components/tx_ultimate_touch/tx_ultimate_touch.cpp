#include "tx_ultimate_touch.h"
#include "esphome/core/log.h"

namespace esphome {
namespace tx_ultimate_touch {

static const char *const TAG = "tx_touch";

void TxUltimateTouchComponent::setup() {
  ESP_LOGCONFIG(TAG, "TX Ultimate Touch ready (gang=%d)", gang_count_);
}

void TxUltimateTouchComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "TX Ultimate Touch:");
  ESP_LOGCONFIG(TAG, "  Gangs: %d", gang_count_);
  this->check_uart_settings(115200, 1, uart::UART_CONFIG_PARITY_NONE, 8);
}

void TxUltimateTouchComponent::loop() {
  // Vibration state machine
  if (vib_active_) update_vibration_();
  
  // Read UART - optimized inline processing
  while (this->available()) {
    uint8_t byte = this->read();
    
    // On header byte, process previous frame and reset
    if (byte == FRAME_HEADER_0) {
      if (idx_ >= 7) process_frame_();
      idx_ = 0;
    }
    
    // Store byte
    if (idx_ < FRAME_SIZE) buf_[idx_++] = byte;
  }
}

void TxUltimateTouchComponent::process_frame_() {
  // Validate header: AA 55 01 02
  if (buf_[0] != FRAME_HEADER_0 || buf_[1] != FRAME_HEADER_1 ||
      buf_[2] != 0x01 || buf_[3] != 0x02) return;
  
  uint8_t state = buf_[4];
  uint8_t data = buf_[5];
  uint8_t pos = buf_[6];
  
  // Interpret state (TX-Ultimate-Easy logic)
  if (state == TOUCH_STATE_PRESS && data != 0) state = TOUCH_STATE_RELEASE;
  if (state == TOUCH_STATE_RELEASE && data == TOUCH_STATE_MULTI_TOUCH) state = TOUCH_STATE_MULTI_TOUCH;
  if (state == TOUCH_STATE_SWIPE) state = data;  // data contains actual swipe direction
  
  // Validate state
  if (state != TOUCH_STATE_PRESS && state != TOUCH_STATE_RELEASE &&
      state != TOUCH_STATE_SWIPE_LEFT && state != TOUCH_STATE_SWIPE_RIGHT &&
      state != TOUCH_STATE_MULTI_TOUCH) return;
  
  // Get position
  uint8_t position = (state == TOUCH_STATE_PRESS) ? pos : data;
  
  // Long press detection
  bool long_press = false;
  if (state == TOUCH_STATE_RELEASE && position > LONG_PRESS_OFFSET) {
    position -= LONG_PRESS_OFFSET;
    long_press = true;
  }
  
  // Clamp position
  if (position > 10) position = 10;
  if (position < 1 && state != TOUCH_STATE_MULTI_TOUCH) position = 1;
  
  // Build TouchPoint
  TouchPoint tp;
  tp.x = position;
  tp.state = state;
  tp.is_long_press = long_press;
  tp.button = position_to_button_(position);
  tp.touch_count = 1;
  
  // Multi-touch: the bitmap in bytes 6-7 represents active touch positions
  // but is unreliable for counting actual fingers (often shows noise).
  // Just report 2 for any multi-touch event like TX-Ultimate-Easy does.
  if (state == TOUCH_STATE_MULTI_TOUCH) {
    tp.touch_count = 2;  // Fixed value - hardware doesn't reliably count fingers
  }
  
  // Fire appropriate trigger
  switch (state) {
    case TOUCH_STATE_PRESS:
      press_trigger_.trigger(tp);
      break;
    case TOUCH_STATE_RELEASE:
      (long_press ? long_press_trigger_ : release_trigger_).trigger(tp);
      break;
    case TOUCH_STATE_SWIPE_LEFT:
      swipe_left_trigger_.trigger(tp);
      break;
    case TOUCH_STATE_SWIPE_RIGHT:
      swipe_right_trigger_.trigger(tp);
      break;
    case TOUCH_STATE_MULTI_TOUCH:
      multi_touch_trigger_.trigger(tp);
      break;
  }
}

// Lookup table for position->button mapping (faster than division)
// Index 0 unused, positions 1-10 map to buttons for each gang count
static const uint8_t BUTTON_MAP_2[11] = {1, 1,1,1,1,1, 2,2,2,2,2};  // 2-gang
static const uint8_t BUTTON_MAP_3[11] = {1, 1,1,1, 2,2,2, 3,3,3,3}; // 3-gang
static const uint8_t BUTTON_MAP_4[11] = {1, 1,1,1, 2,2, 3,3,3, 4,4}; // 4-gang

uint8_t TxUltimateTouchComponent::position_to_button_(uint8_t pos) const {
  if (pos == 0 || pos > 10) return 1;
  if (gang_count_ == 1) return 1;
  if (gang_count_ == 2) return BUTTON_MAP_2[pos];
  if (gang_count_ == 3) return BUTTON_MAP_3[pos];
  if (gang_count_ == 4) return BUTTON_MAP_4[pos];
  return 1;
}

// Vibration
void TxUltimateTouchComponent::vibrate(uint16_t ms) {
  if (!vibrator_) return;
  stop_vibration();
  pattern_ = VibrationPattern{ms};
  vib_step_ = 0;
  vib_active_ = true;
  vib_start_ = millis();
  vibrator_->turn_on();
}

void TxUltimateTouchComponent::vibrate_pattern(const VibrationPattern &p) {
  if (!vibrator_ || p.empty()) return;
  stop_vibration();
  pattern_ = p;
  vib_step_ = 0;
  vib_active_ = true;
  vib_start_ = millis();
  vibrator_->turn_on();
}

void TxUltimateTouchComponent::stop_vibration() {
  if (vibrator_) vibrator_->turn_off();
  vib_active_ = false;
}

void TxUltimateTouchComponent::update_vibration_() {
  uint32_t elapsed = millis() - vib_start_;
  
  if (vib_step_ >= pattern_.size()) {
    stop_vibration();
    return;
  }
  
  if (elapsed >= pattern_.durations[vib_step_]) {
    vib_step_++;
    vib_start_ = millis();
    
    if (vib_step_ >= pattern_.size()) {
      stop_vibration();
    } else {
      // Odd steps = off, even = on
      if (vib_step_ & 1) vibrator_->turn_off();
      else vibrator_->turn_on();
    }
  }
}

}  // namespace tx_ultimate_touch
}  // namespace esphome

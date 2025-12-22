#include "tx_ultimate_touch.h"
#include "esphome/core/log.h"

namespace esphome {
namespace tx_ultimate_touch {

static const char *const TAG = "tx_touch";

void TxUltimateTouchComponent::setup() {
  // Flush any stale data from UART buffer on startup
  int flushed = 0;
  while (this->available()) {
    this->read();
    flushed++;
  }
  if (flushed > 0) {
    ESP_LOGW(TAG, "Flushed %d stale bytes from UART buffer on startup", flushed);
  }
  idx_ = 0;  // Reset buffer index
  frame_processed_ = false;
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
  
  // Read UART and process frames immediately when complete
  while (this->available()) {
    uint8_t byte = this->read();
    
    // On header byte (0xAA), start new frame
    if (byte == FRAME_HEADER_0) {
      idx_ = 0;
      frame_processed_ = false;
    }
    
    // Store byte in buffer
    if (idx_ < 15) {
      buf_[idx_++] = byte;
    }
    
    // Process frame as soon as we have 8 bytes (minimum valid frame)
    // Frame format: AA 55 01 02 [state] [data] [pos] [checksum]
    if (idx_ >= 8 && !frame_processed_) {
      process_frame_();
      frame_processed_ = true;
    }
  }
}

// Get touch state - matches reference implementation EXACTLY
int TxUltimateTouchComponent::get_touch_state_() {
  int state = buf_[4];
  
  // If raw state is PRESS (2) but buf_[5] != 0, it's actually RELEASE
  if (state == TOUCH_STATE_PRESS && buf_[5] != 0) {
    state = TOUCH_STATE_RELEASE;
  }
  
  // If raw state is RELEASE (1) and buf_[5] == 11, it's MULTI_TOUCH
  if (state == TOUCH_STATE_RELEASE && buf_[5] == TOUCH_STATE_MULTI_TOUCH) {
    state = TOUCH_STATE_MULTI_TOUCH;
  }
  
  // If raw state is SWIPE (3), check buf_[5] for direction
  if (state == TOUCH_STATE_SWIPE) {
    if (buf_[5] == TOUCH_STATE_SWIPE_RIGHT) {
      state = TOUCH_STATE_SWIPE_RIGHT;
    } else if (buf_[5] == TOUCH_STATE_SWIPE_LEFT) {
      state = TOUCH_STATE_SWIPE_LEFT;
    }
  }
  
  return state;
}

// Get touch position - matches reference implementation EXACTLY
int TxUltimateTouchComponent::get_touch_position_() {
  int raw_state = buf_[4];  // Use RAW state from buffer, not interpreted state
  
  // Reference: position is in buf_[5] for RELEASE, ALL_FIELDS, SWIPE
  // Position is in buf_[6] for PRESS and default
  switch (raw_state) {
    case TOUCH_STATE_RELEASE:      // raw 1
      return buf_[5];
    default:
      // PRESS (2) and SWIPE (3) use buf_[6]
      return buf_[6];
  }
}

void TxUltimateTouchComponent::process_frame_() {
  // Validate header: AA 55 01 02
  if (buf_[0] != FRAME_HEADER_0 || buf_[1] != FRAME_HEADER_1 ||
      buf_[2] != 0x01 || buf_[3] != 0x02) return;
  
  // Debug: log raw frame bytes
  ESP_LOGD(TAG, "Frame: %02X %02X %02X %02X %02X %02X %02X %02X", 
           buf_[0], buf_[1], buf_[2], buf_[3], buf_[4], buf_[5], buf_[6], buf_[7]);
  
  // Get interpreted state (using reference logic)
  int state = get_touch_state_();
  
  // Validate state
  if (state != TOUCH_STATE_PRESS && state != TOUCH_STATE_RELEASE &&
      state != TOUCH_STATE_SWIPE_LEFT && state != TOUCH_STATE_SWIPE_RIGHT &&
      state != TOUCH_STATE_MULTI_TOUCH) return;
  
  // Get position (using reference logic)
  int position = get_touch_position_();
  
  // Debug: log raw vs interpreted
  ESP_LOGD(TAG, "Raw: buf[4]=%d buf[5]=%d buf[6]=%d -> state=%d pos=%d", 
           buf_[4], buf_[5], buf_[6], state, position);
  
  // Validate position (reference: allow negative only for multi-touch)
  if (position < 0 && state != TOUCH_STATE_MULTI_TOUCH) return;
  
  // Long press detection - position >= 17 means long press
  bool long_press = false;
  if (state == TOUCH_STATE_RELEASE && position >= 17) {
    position -= 16;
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
  tp.touch_count = (state == TOUCH_STATE_MULTI_TOUCH) ? 2 : 1;
  
  // Log and fire appropriate trigger
  switch (state) {
    case TOUCH_STATE_PRESS:
      ESP_LOGD(TAG, "Press (x=%d, btn=%d)", tp.x, tp.button);
      press_trigger_.trigger(tp);
      break;
    case TOUCH_STATE_RELEASE:
      if (long_press) {
        ESP_LOGD(TAG, "Long Press (x=%d, btn=%d)", tp.x, tp.button);
        long_press_trigger_.trigger(tp);
      } else {
        ESP_LOGD(TAG, "Release FIRING: x=%d btn=%d state=%d", tp.x, tp.button, tp.state);
        ESP_LOGD(TAG, "  TouchPoint addr=%p x_addr=%p btn_addr=%p", 
                 (void*)&tp, (void*)&tp.x, (void*)&tp.button);
        release_trigger_.trigger(tp);
      }
      break;
    case TOUCH_STATE_SWIPE_LEFT:
      ESP_LOGD(TAG, "Swipe Left (x=%d)", tp.x);
      swipe_left_trigger_.trigger(tp);
      break;
    case TOUCH_STATE_SWIPE_RIGHT:
      ESP_LOGD(TAG, "Swipe Right (x=%d)", tp.x);
      swipe_right_trigger_.trigger(tp);
      break;
    case TOUCH_STATE_MULTI_TOUCH:
      ESP_LOGD(TAG, "Multi Touch");
      multi_touch_trigger_.trigger(tp);
      break;
  }
}

// Lookup table for position->button mapping
// Per TX-Ultimate-Easy docs: x=1 (LEFT) to x=10 (RIGHT)
// Button 1 = LEFT relay, Button 3 = RIGHT relay
static const uint8_t BUTTON_MAP_2[11] = {1, 1,1,1,1,1, 2,2,2,2,2};  // 2-gang: 1-5→btn1, 6-10→btn2
static const uint8_t BUTTON_MAP_3[11] = {1, 1,1,1, 2,2,2, 3,3,3,3}; // 3-gang: 1-3→btn1, 4-6→btn2, 7-10→btn3
static const uint8_t BUTTON_MAP_4[11] = {1, 1,1, 2,2, 3,3,3, 4,4,4}; // 4-gang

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

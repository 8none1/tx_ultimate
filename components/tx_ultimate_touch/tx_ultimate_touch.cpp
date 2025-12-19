#include "tx_ultimate_touch.h"
#include "esphome/core/log.h"

namespace esphome {
namespace tx_ultimate_touch {

void TxUltimateTouchComponent::setup() {
  ESP_LOGI(TAG, "TX Ultimate Touch initializing...");
  ESP_LOGI(TAG, "  Gang count: %d", this->gang_count_);
  ESP_LOGI(TAG, "  Vibrator: %s", this->vibrator_ != nullptr ? "configured" : "not configured");
  
  // Check if UART parent is properly set
  if (this->parent_ == nullptr) {
    ESP_LOGE(TAG, "ERROR: UART parent not set! UART communication will not work.");
  } else {
    ESP_LOGI(TAG, "  UART parent: configured");
    ESP_LOGI(TAG, "  Waiting for touch panel data...");
  }
  
  // Capture initial boot bytes - delay a bit to let touch MCU send its init data
  this->boot_capture_enabled_ = true;
  this->boot_capture_start_ = millis();
}

void TxUltimateTouchComponent::loop() {
  uint32_t now = millis();
  
  // Boot capture mode: dump ALL bytes for the first 5 seconds
  if (this->boot_capture_enabled_) {
    int avail = this->available();
    if (avail > 0) {
      ESP_LOGW(TAG, "=== BOOT CAPTURE: %d bytes available ===", avail);
      while (this->available()) {
        uint8_t byte = this->read();
        this->boot_bytes_.push_back(byte);
      }
    }
    
    // After 5 seconds, dump everything we captured
    if (now - this->boot_capture_start_ >= 5000) {
      this->boot_capture_enabled_ = false;
      ESP_LOGW(TAG, "=== BOOT CAPTURE COMPLETE: %d total bytes ===", this->boot_bytes_.size());
      
      // Dump in hex format, 16 bytes per line
      for (size_t i = 0; i < this->boot_bytes_.size(); i += 16) {
        char hex_line[80] = {0};
        char *ptr = hex_line;
        for (size_t j = i; j < i + 16 && j < this->boot_bytes_.size(); j++) {
          ptr += sprintf(ptr, "%02X ", this->boot_bytes_[j]);
        }
        ESP_LOGW(TAG, "  [%03d]: %s", i, hex_line);
      }
      
      // Clear the buffer
      this->boot_bytes_.clear();
    }
    return;  // Don't do normal processing during boot capture
  }
  
  // Periodic status check (every 10 seconds)
  static uint32_t last_status = 0;
  static uint32_t bytes_received = 0;
  
  if (now - last_status >= 10000) {
    ESP_LOGI(TAG, "Status: bytes_received=%u in last 10s, available=%d", 
             bytes_received, this->available());
    bytes_received = 0;
    last_status = now;
  }
  
  // Debug: Log every byte we receive
  static uint32_t last_log = 0;
  int avail = this->available();
  if (avail > 0) {
    bytes_received += avail;
    if (now - last_log > 100) {  // Don't spam logs
      ESP_LOGW(TAG, "UART bytes available: %d", avail);
      last_log = now;
    }
  }
  
  // Process any pending UART data
  this->handle_uart_();
  
  // Update vibration state machine
  this->update_vibration_();
}

void TxUltimateTouchComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "TX Ultimate Touch:");
  ESP_LOGCONFIG(TAG, "  Gang count: %d", this->gang_count_);
  ESP_LOGCONFIG(TAG, "  Vibrator: %s", this->vibrator_ != nullptr ? "yes" : "no");
  ESP_LOGCONFIG(TAG, "  UART: %s", this->parent_ != nullptr ? "connected" : "NOT CONNECTED!");
}

// ============================================================================
// UART Processing
// ============================================================================

void TxUltimateTouchComponent::handle_uart_() {
  // Read all available bytes, processing frames as we find them
  // Frame starts with 0xAA (170 decimal)
  
  while (this->available()) {
    uint8_t byte = this->read();
    
    // DEBUG: Log every byte received
    ESP_LOGW(TAG, "UART RX: 0x%02X (%d) index=%d", byte, byte, this->frame_index_);
    
    // If we see the start byte, process any pending frame and start fresh
    if (byte == FRAME_HEADER_0) {
      if (this->frame_index_ > 0) {
        // Process the previous frame before starting new one
        this->handle_frame_();
      }
      this->frame_index_ = 0;
    }
    
    // Store byte in buffer
    if (this->frame_index_ < FRAME_BUFFER_SIZE) {
      this->frame_buffer_[this->frame_index_++] = byte;
    }
  }
  
  // Process any remaining complete frame
  if (this->frame_index_ > 0) {
    this->handle_frame_();
    this->frame_index_ = 0;
  }
}

bool TxUltimateTouchComponent::validate_header_() const {
  // Check for valid header: 0xAA 0x55 0x01 0x02
  if (this->frame_index_ < 4) {
    return false;
  }
  
  return (this->frame_buffer_[0] == FRAME_HEADER_0 &&
          this->frame_buffer_[1] == FRAME_HEADER_1 &&
          this->frame_buffer_[2] == FRAME_HEADER_2 &&
          this->frame_buffer_[3] == FRAME_HEADER_3);
}

void TxUltimateTouchComponent::handle_frame_() {
  // Log raw frame for debugging (using LOGD temporarily to diagnose touch issues)
  if (this->frame_index_ > 0) {
    ESP_LOGD(TAG, "Raw frame (%d bytes):", this->frame_index_);
    for (size_t i = 0; i < this->frame_index_; i++) {
      ESP_LOGD(TAG, "  [%d] = %d (0x%02X)", i, this->frame_buffer_[i], this->frame_buffer_[i]);
    }
  }
  
  // Validate header
  if (!this->validate_header_()) {
    ESP_LOGD(TAG, "Invalid header, ignoring frame");
    return;
  }
  
  // Get state and validate
  uint8_t state = this->get_touch_state_();
  
  if (state != TOUCH_STATE_PRESS &&
      state != TOUCH_STATE_RELEASE &&
      state != TOUCH_STATE_SWIPE_LEFT &&
      state != TOUCH_STATE_SWIPE_RIGHT &&
      state != TOUCH_STATE_MULTI_TOUCH) {
    ESP_LOGV(TAG, "Unknown touch state: %d", state);
    return;
  }
  
  // Build touch point
  TouchPoint tp;
  tp.x = this->get_touch_position_();
  tp.state = state;
  tp.is_long_press = false;
  tp.touch_count = 1;
  
  // Check for long press (position >= 17 on release means long press)
  if (state == TOUCH_STATE_RELEASE && tp.x >= LONG_PRESS_OFFSET) {
    tp.x = tp.x - LONG_PRESS_OFFSET;
    tp.is_long_press = true;
  }
  
  // Count touch points for multi-touch
  if (state == TOUCH_STATE_MULTI_TOUCH) {
    tp.touch_count = this->count_touch_points_();
  }
  
  // Map position to button
  tp.button = this->position_to_button_(tp.x);
  
  // Validate position for non-multi-touch events
  if (state != TOUCH_STATE_MULTI_TOUCH && this->frame_index_ > 6 && this->frame_buffer_[6] < 0) {
    ESP_LOGV(TAG, "Invalid touch position");
    return;
  }
  
  // Send the touch event
  this->send_touch_event_(tp);
}

uint8_t TxUltimateTouchComponent::get_touch_state_() const {
  if (this->frame_index_ < 5) {
    return 0;
  }
  
  uint8_t state = this->frame_buffer_[4];
  uint8_t byte5 = (this->frame_index_ > 5) ? this->frame_buffer_[5] : 0;
  
  // Press with non-zero byte5 is actually a release
  if (state == TOUCH_STATE_PRESS && byte5 != 0) {
    state = TOUCH_STATE_RELEASE;
  }
  
  // Release with byte5 == 11 is multi-touch
  if (state == TOUCH_STATE_RELEASE && byte5 == TOUCH_STATE_MULTI_TOUCH) {
    state = TOUCH_STATE_MULTI_TOUCH;
  }
  
  // Swipe direction is in byte5
  if (state == TOUCH_STATE_SWIPE) {
    if (byte5 == TOUCH_STATE_SWIPE_RIGHT) {
      state = TOUCH_STATE_SWIPE_RIGHT;
    } else if (byte5 == TOUCH_STATE_SWIPE_LEFT) {
      state = TOUCH_STATE_SWIPE_LEFT;
    }
  }
  
  return state;
}

uint8_t TxUltimateTouchComponent::get_touch_position_() const {
  if (this->frame_index_ < 6) {
    return 0;
  }
  
  uint8_t state = this->frame_buffer_[4];
  
  // For release, multi-touch, and swipe events, position is in byte 5
  // For press events, position is in byte 6
  switch (state) {
    case TOUCH_STATE_RELEASE:
    case TOUCH_STATE_MULTI_TOUCH:
    case TOUCH_STATE_SWIPE:
      return this->frame_buffer_[5];
    default:
      return (this->frame_index_ > 6) ? this->frame_buffer_[6] : 0;
  }
}

uint8_t TxUltimateTouchComponent::count_touch_points_() const {
  // Multi-touch count can be derived from touch bitmap in bytes 6-7
  // For now, return a simple count. The exact algorithm may need
  // refinement based on actual hardware testing.
  
  if (this->frame_index_ < 8) {
    return 1;
  }
  
  // Count bits set in the touch bitmap
  uint8_t count = 0;
  uint8_t byte6 = this->frame_buffer_[6];
  uint8_t byte7 = this->frame_buffer_[7];
  
  // Count set bits (simple population count)
  for (int i = 0; i < 8; i++) {
    if (byte6 & (1 << i)) count++;
    if (byte7 & (1 << i)) count++;
  }
  
  // Minimum of 2 for multi-touch event
  return (count < 2) ? 2 : count;
}

void TxUltimateTouchComponent::send_touch_event_(TouchPoint tp) {
  ESP_LOGD(TAG, "Touch event: %s at position %d (button %d)%s, touch_count=%d",
           tp.state_str(), tp.x, tp.button,
           tp.is_long_press ? " [LONG]" : "",
           tp.touch_count);
  
  switch (tp.state) {
    case TOUCH_STATE_PRESS:
      ESP_LOGD(TAG, "Triggering on_press");
      this->press_trigger_.trigger(tp);
      break;
      
    case TOUCH_STATE_RELEASE:
      if (tp.is_long_press) {
        ESP_LOGD(TAG, "Triggering on_long_press_release");
        this->long_press_trigger_.trigger(tp);
      } else {
        ESP_LOGD(TAG, "Triggering on_release");
        this->release_trigger_.trigger(tp);
      }
      break;
      
    case TOUCH_STATE_MULTI_TOUCH:
      ESP_LOGD(TAG, "Triggering on_multi_touch (count=%d)", tp.touch_count);
      this->multi_touch_trigger_.trigger(tp);
      // Multi-touch also completes with a release
      ESP_LOGD(TAG, "Triggering on_release (after multi_touch)");
      this->release_trigger_.trigger(tp);
      break;
      
    case TOUCH_STATE_SWIPE_LEFT:
      ESP_LOGD(TAG, "Triggering on_swipe_left");
      this->swipe_left_trigger_.trigger(tp);
      // Swipe also completes with a release for consistent behavior
      ESP_LOGD(TAG, "Triggering on_release (after swipe_left)");
      this->release_trigger_.trigger(tp);
      break;
      
    case TOUCH_STATE_SWIPE_RIGHT:
      ESP_LOGD(TAG, "Triggering on_swipe_right");
      this->swipe_right_trigger_.trigger(tp);
      // Swipe also completes with a release for consistent behavior
      ESP_LOGD(TAG, "Triggering on_release (after swipe_right)");
      this->release_trigger_.trigger(tp);
      break;
      
    default:
      break;
  }
}

uint8_t TxUltimateTouchComponent::position_to_button_(uint8_t position) const {
  // Map touch position (1-10) to button number (1-N) based on gang count
  // The touch surface is divided into equal segments
  
  if (position == 0 || this->gang_count_ == 0) {
    return 1;
  }
  
  // Calculate which segment the position falls into
  // Position 1-10 maps to buttons 1-N where N is gang_count
  float segment_size = 10.0f / this->gang_count_;
  uint8_t button = static_cast<uint8_t>((position - 1) / segment_size) + 1;
  
  // Clamp to valid range
  if (button > this->gang_count_) {
    button = this->gang_count_;
  }
  if (button < 1) {
    button = 1;
  }
  
  return button;
}

// ============================================================================
// Vibration Control
// ============================================================================

void TxUltimateTouchComponent::vibrate(uint16_t duration_ms) {
  if (this->vibrator_ == nullptr) {
    ESP_LOGW(TAG, "Vibrator not configured");
    return;
  }
  
  // Simple single-pulse vibration
  VibrationPattern pattern;
  pattern.durations.push_back(duration_ms);
  this->vibrate_pattern(pattern);
}

void TxUltimateTouchComponent::vibrate_pattern(const VibrationPattern &pattern) {
  if (this->vibrator_ == nullptr) {
    ESP_LOGW(TAG, "Vibrator not configured");
    return;
  }
  
  if (pattern.empty()) {
    ESP_LOGW(TAG, "Empty vibration pattern");
    return;
  }
  
  ESP_LOGD(TAG, "Starting vibration pattern with %d steps", pattern.size());
  
  this->current_pattern_ = pattern;
  this->pattern_step_ = 0;
  this->vibration_active_ = true;
  this->vibration_phase_start_ = millis();
  
  // Start with motor on (first duration is always "on")
  this->motor_on_ = true;
  this->vibrator_->turn_on();
}

void TxUltimateTouchComponent::stop_vibration() {
  if (this->vibrator_ != nullptr) {
    this->vibrator_->turn_off();
  }
  this->vibration_active_ = false;
  this->motor_on_ = false;
  this->pattern_step_ = 0;
}

void TxUltimateTouchComponent::update_vibration_() {
  if (!this->vibration_active_ || this->vibrator_ == nullptr) {
    return;
  }
  
  if (this->pattern_step_ >= this->current_pattern_.size()) {
    // Pattern complete
    this->stop_vibration();
    return;
  }
  
  uint32_t now = millis();
  uint32_t elapsed = now - this->vibration_phase_start_;
  uint16_t current_duration = this->current_pattern_.durations[this->pattern_step_];
  
  if (elapsed >= current_duration) {
    // Move to next step
    this->pattern_step_++;
    
    if (this->pattern_step_ >= this->current_pattern_.size()) {
      // Pattern complete
      this->stop_vibration();
      return;
    }
    
    // Toggle motor state (odd steps = off, even steps = on)
    this->motor_on_ = !this->motor_on_;
    if (this->motor_on_) {
      this->vibrator_->turn_on();
    } else {
      this->vibrator_->turn_off();
    }
    
    this->vibration_phase_start_ = now;
  }
}

}  // namespace tx_ultimate_touch
}  // namespace esphome

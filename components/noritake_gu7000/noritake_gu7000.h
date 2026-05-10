#pragma once

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/components/display/display_buffer.h"
#include "esphome/components/uart/uart.h"

namespace esphome {
namespace noritake_gu7000 {

// Driver for Noritake-itron GU-7000 series VFD modules over their async-serial
// interface (default 38400 8N1). Tested target: GU128x32D-7000 (128x32 monochrome).
//
// Wire layout (3 signals + power):
//   SIN     — UART TX from MCU into the VFD's serial input
//   SBUSY   — input from the VFD; high while its receive buffer is full
//             (CMOS variants -7003/-7903; the RS-232 -7000 inverts this and
//             needs a level shifter on all three signals)
//   /RESET  — output from the MCU; pulled low for ~1 ms to hard-reset the panel
//
// The driver exposes the panel as a binary `display:` platform, so all the
// usual `it.print()`, `it.line()`, `it.image()` etc. lambdas work. On every
// `update()` we push the entire framebuffer with one `1F 28 66 11 ...` real-
// time bit-image draw command. Buffer layout is column-major (col × pages),
// MSB = topmost pixel of each 8-pixel page — i.e. exactly the byte order the
// VFD expects, so we can `write_array(buffer_, …)` with no transposition.
class NoritakeGU7000 : public display::DisplayBuffer, public uart::UARTDevice {
 public:
  void setup() override;
  void update() override;
  void dump_config() override;
  void fill(Color color) override;
  float get_setup_priority() const override { return setup_priority::PROCESSOR; }

  display::DisplayType get_display_type() override {
    return display::DisplayType::DISPLAY_TYPE_BINARY;
  }

  void set_busy_pin(GPIOPin *pin) { this->busy_pin_ = pin; }
  void set_reset_pin(GPIOPin *pin) { this->reset_pin_ = pin; }
  void set_dimensions(int width, int height) {
    this->width_ = width;
    this->height_ = height;
  }
  void set_brightness(uint8_t level) { this->brightness_ = level; }

  int get_width_internal() override { return this->width_; }
  int get_height_internal() override { return this->height_; }

  void HOT draw_absolute_pixel_internal(int x, int y, Color color) override;

 protected:
  size_t pages_() const { return size_t(this->height_) / 8; }
  size_t buffer_length_() const {
    return size_t(this->width_) * this->pages_();
  }

  void hardware_reset_();
  void wait_not_busy_(uint32_t timeout_ms = 50);
  void send_command_(const uint8_t *data, size_t len);
  void send_full_frame_();

  GPIOPin *busy_pin_{nullptr};
  GPIOPin *reset_pin_{nullptr};
  int width_{128};
  int height_{32};
  uint8_t brightness_{8};   // 1..8, 8 = 100 %
};

}  // namespace noritake_gu7000
}  // namespace esphome

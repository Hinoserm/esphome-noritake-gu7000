#include "noritake_gu7000.h"

#include "esphome/core/log.h"

namespace esphome {
namespace noritake_gu7000 {

static const char *const TAG = "noritake_gu7000";

// The panel's serial input FIFO is documented as 12 bytes on -7000/-7003
// and 60 bytes on the -7000B. Chunking to 8 keeps a comfortable margin on
// any variant before we re-poll SBUSY.
static constexpr size_t TX_CHUNK = 8;

void NoritakeGU7000::setup() {
  ESP_LOGCONFIG(TAG, "Setting up Noritake GU-7000 (%dx%d)...", this->width_, this->height_);

  if (this->reset_pin_ != nullptr) this->reset_pin_->setup();
  if (this->busy_pin_ != nullptr) this->busy_pin_->setup();

  // Allocate the framebuffer. Layout is column-major: byte index
  // `col * pages + page`, with MSB = topmost pixel of that page. That matches
  // the wire format of the `1F 28 66 11` draw command exactly, so transmit is
  // a flat `write_array` of the buffer.
  this->init_internal_(this->buffer_length_());

  this->hardware_reset_();

  // Software init — only commands explicitly documented for this module.
  static const uint8_t INIT_INITIALIZE[] = {0x1B, 0x40};        // ESC @  reset to defaults
  static const uint8_t INIT_CLEAR[]      = {0x0C};              // FF     clear screen / home
  this->send_command_(INIT_INITIALIZE, sizeof(INIT_INITIALIZE));
  this->send_command_(INIT_CLEAR,      sizeof(INIT_CLEAR));

  const uint8_t bri = std::max<uint8_t>(1, std::min<uint8_t>(8, this->brightness_));
  const uint8_t INIT_BRIGHTNESS[] = {0x1F, 0x58, bri};          // US X n  brightness 1..8
  this->send_command_(INIT_BRIGHTNESS, sizeof(INIT_BRIGHTNESS));

  this->setup_done_ = true;
}

void NoritakeGU7000::set_brightness(uint8_t level) {
  if (level < 1) level = 1;
  if (level > 8) level = 8;
  this->brightness_ = level;
  if (this->setup_done_) {
    const uint8_t cmd[] = {0x1F, 0x58, level};
    this->send_command_(cmd, sizeof(cmd));
  }
}

void NoritakeGU7000::update() {
  this->do_update_();        // run the user's lambda → fills `this->buffer_`
  this->send_full_frame_();  // push the framebuffer to the panel
}

void NoritakeGU7000::dump_config() {
  LOG_DISPLAY("", "Noritake GU-7000", this);
  ESP_LOGCONFIG(TAG, "  Resolution: %dx%d", this->width_, this->height_);
  ESP_LOGCONFIG(TAG, "  Brightness: %u/8", this->brightness_);
  LOG_PIN("  Reset pin: ", this->reset_pin_);
  LOG_PIN("  Busy pin: ", this->busy_pin_);
  LOG_UPDATE_INTERVAL(this);
  // No fixed-baud check — GU-7000 modules are factory-set to a baud rate by
  // DIP switch (default on most modern stock is 115200; older runs were 38400).
  // The user's UART config is authoritative.
}

void NoritakeGU7000::fill(Color color) {
  if (this->get_clipping().is_set()) {
    Display::fill(color);
    return;
  }
  const uint8_t v = color.is_on() ? 0xFF : 0x00;
  for (size_t i = 0, n = this->buffer_length_(); i < n; i++) this->buffer_[i] = v;
}

void HOT NoritakeGU7000::draw_absolute_pixel_internal(int x, int y, Color color) {
  if (x < 0 || x >= this->width_ || y < 0 || y >= this->height_) return;

  const size_t page  = size_t(y) >> 3;
  const size_t pages = this->pages_();
  const size_t idx   = size_t(x) * pages + page;
  const uint8_t mask = uint8_t(0x80U >> (uint8_t(y) & 0x07));   // MSB = top
  if (color.is_on()) {
    this->buffer_[idx] |= mask;
  } else {
    this->buffer_[idx] &= ~mask;
  }
}

void NoritakeGU7000::hardware_reset_() {
  if (this->reset_pin_ == nullptr) return;
  // Per APN200 / official Noritake Arduino driver: pulse /RESET low ≥ 1 ms,
  // then wait ≥ 100 ms for internal init before talking to the panel.
  this->reset_pin_->digital_write(false);
  delay(2);
  this->reset_pin_->digital_write(true);
  delay(120);
}

void NoritakeGU7000::wait_not_busy_(uint32_t timeout_ms) {
  if (this->busy_pin_ == nullptr) return;
  const uint32_t deadline = millis() + timeout_ms;
  while (this->busy_pin_->digital_read()) {
    if (int32_t(millis() - deadline) > 0) {
      ESP_LOGV(TAG, "SBUSY held >%u ms; sending anyway", unsigned(timeout_ms));
      return;
    }
    delayMicroseconds(50);
  }
}

void NoritakeGU7000::send_command_(const uint8_t *data, size_t len) {
  size_t pos = 0;
  while (pos < len) {
    this->wait_not_busy_();
    const size_t n = std::min(TX_CHUNK, len - pos);
    this->write_array(data + pos, n);
    pos += n;
  }
}

void NoritakeGU7000::send_full_frame_() {
  // 1) Move the cursor to the top-left. Y is in 8-pixel pages, not pixels.
  //    `1F 24 xL xH yL yH`
  static const uint8_t SET_CURSOR_HOME[] = {0x1F, 0x24, 0x00, 0x00, 0x00, 0x00};
  this->send_command_(SET_CURSOR_HOME, sizeof(SET_CURSOR_HOME));

  // 2) Real-time bit-image draw at the cursor:
  //    `1F 28 66 11  wL wH  hL hH  g  d1..dk`
  //    w = image width in pixels (little-endian)
  //    h = image height in pages (little-endian, h pixels = h*8)
  //    g = grayscale level (0x01 for monochrome panels)
  //    k = w * h bytes, column-major, MSB = topmost pixel of each 8-px page
  const uint16_t w = uint16_t(this->width_);
  const uint16_t h = uint16_t(this->pages_());
  const uint8_t hdr[9] = {
      0x1F, 0x28, 0x66, 0x11,
      uint8_t(w & 0xFF), uint8_t(w >> 8),
      uint8_t(h & 0xFF), uint8_t(h >> 8),
      0x01,
  };
  this->send_command_(hdr, sizeof(hdr));
  this->send_command_(this->buffer_, this->buffer_length_());
}

}  // namespace noritake_gu7000
}  // namespace esphome

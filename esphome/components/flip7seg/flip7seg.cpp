#include "flip7seg.h"
#include "esphome/core/log.h"

#include <cstdarg>
#include <cstring>

namespace esphome {
namespace flip7seg {

static const char *const TAG = "flip7seg";

// Control byte layout (see flip7seg.h).
static const uint8_t CTRL_DR = 1 << 0;  // drive row side    -> set segment
static const uint8_t CTRL_DC = 1 << 4;  // drive column side -> reset segment
static const uint8_t CTRL_IDLE = 0x00;  // nothing driven

// Segment bit (0bPABCDEFG, index 0 = G .. 6 = A) -> row address on the board.
static const uint8_t ROW_FOR_BIT[7] = {
    1,  // G
    3,  // F
    5,  // E
    6,  // D
    4,  // C
    2,  // B
    0,  // A
};
static const char SEG_NAME[7] = {'G', 'F', 'E', 'D', 'C', 'B', 'A'};

static const uint8_t SEGMENT_MASK = 0x7F;  // no decimal point on this display
static const uint32_t TEST_STEP_MS = 400;

//      A
//     ---
//  F |   | B
//     -G-
//  E |   | C
//     ---
//      D
// 0bPABCDEFG. Glyphs ported from the legacy firmware (user/flip7seg.c
// to7Segment), letters are case-insensitive there; a few extra symbols are
// taken from ESPHome's tm1637 table.
static const uint8_t NO_GLYPH = 0xFF;                     // table marker
static const uint8_t UNKNOWN_GLYPH = 0b01001001;          // legacy "unknown" glyph (A, D, G)
static const uint8_t ASCII_TO_RAW[] PROGMEM = {
    0b00000000,  // ' '
    0b10100000,  // '!'
    0b00100010,  // '"'
    NO_GLYPH,  // '#'
    NO_GLYPH,  // '$'
    0b01001001,  // '%'
    NO_GLYPH,  // '&'
    0b00000010,  // "'"
    0b01001110,  // '('
    0b01111000,  // ')'
    0b01000000,  // '*'
    NO_GLYPH,  // '+'
    0b00010000,  // ','
    0b00000001,  // '-'
    0b10000000,  // '.'
    0b00100101,  // '/'
    0b01111110,  // '0'
    0b00110000,  // '1'
    0b01101101,  // '2'
    0b01111001,  // '3'
    0b00110011,  // '4'
    0b01011011,  // '5'
    0b01011111,  // '6'
    0b01110000,  // '7'
    0b01111111,  // '8'
    0b01111011,  // '9'
    0b01001000,  // ':'
    0b01011000,  // ';'
    NO_GLYPH,  // '<'
    0b00001001,  // '='
    NO_GLYPH,  // '>'
    0b11100000,  // '?'
    0b01111101,  // '@'
    0b01110111,  // 'A'
    0b00011111,  // 'B'
    0b00001101,  // 'C'
    0b00111101,  // 'D'
    0b01001111,  // 'E'
    0b01000111,  // 'F'
    0b01011110,  // 'G'
    0b00010111,  // 'H'
    0b00000110,  // 'I'
    0b01111100,  // 'J'
    0b01010111,  // 'K'
    0b00001110,  // 'L'
    0b01110110,  // 'M'
    0b00010101,  // 'N'
    0b00011101,  // 'O'
    0b01100111,  // 'P'
    0b01110011,  // 'Q'
    0b00000101,  // 'R'
    0b01011011,  // 'S'
    0b00001111,  // 'T'
    0b00011100,  // 'U'
    0b00011100,  // 'V'
    0b00111110,  // 'W'
    0b00110111,  // 'X'
    0b00110011,  // 'Y'
    0b01101101,  // 'Z'
    0b01001110,  // '['
    0b00010011,  // '\\'
    0b01111000,  // ']'
    0b01100010,  // '^'
    0b00001000,  // '_'
    0b00100000,  // '`'
    0b01110111,  // 'a'
    0b00011111,  // 'b'
    0b00001101,  // 'c'
    0b00111101,  // 'd'
    0b01001111,  // 'e'
    0b01000111,  // 'f'
    0b01011110,  // 'g'
    0b00010111,  // 'h'
    0b00000110,  // 'i'
    0b01111100,  // 'j'
    0b01010111,  // 'k'
    0b00001110,  // 'l'
    0b01110110,  // 'm'
    0b00010101,  // 'n'
    0b00011101,  // 'o'
    0b01100111,  // 'p'
    0b01110011,  // 'q'
    0b00000101,  // 'r'
    0b01011011,  // 's'
    0b00001111,  // 't'
    0b00011100,  // 'u'
    0b00011100,  // 'v'
    0b00111110,  // 'w'
    0b00110111,  // 'x'
    0b00110011,  // 'y'
    0b01101101,  // 'z'
    0b00110001,  // '{'
    0b00000110,  // '|'
    0b00000111,  // '}'
    0b01100011,  // '~'
};

void Flip7SegDisplay::setup() {
  this->latch_pin_->setup();
  this->latch_pin_->digital_write(false);
  this->data_pin_->setup();
  this->data_pin_->digital_write(false);
  this->clock_pin_->setup();
  this->clock_pin_->digital_write(false);
  // De-energise everything right away; the shift register content after
  // power-up is undefined.
  this->latch_(CTRL_IDLE);
  this->latch_pin_->digital_write(false);
  // Mechanical state unknown: first frame pulses every coil.
  this->force_refresh();
}

void Flip7SegDisplay::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Flip 7-segment display:\n"
                "  Digits: %u\n"
                "  Pulse length: %" PRIu32 " ms\n"
                "  Pulse gap: %" PRIu32 " ms",
                this->num_digits_, this->pulse_ms_, this->gap_ms_);
  LOG_PIN("  Data pin: ", this->data_pin_);
  LOG_PIN("  Clock pin: ", this->clock_pin_);
  LOG_PIN("  Latch pin: ", this->latch_pin_);
  LOG_UPDATE_INTERVAL(this);
}

void Flip7SegDisplay::update() {
  if (this->test_index_ >= 0)
    return;  // segment test owns the display
  memset(this->target_, 0, sizeof(this->target_));
  if (this->writer_.has_value())
    this->writer_.call(*this);

  uint8_t digit, bit;
  if (this->find_next_coil_(digit, bit))
    this->high_freq_.start();
}

void Flip7SegDisplay::loop() {
  const uint32_t now = micros();
  switch (this->state_) {
    case State::PULSING:
      if (now - this->state_start_ >= this->pulse_ms_ * 1000UL) {
        this->end_pulse_();
        this->state_ = State::GAP;
        this->state_start_ = now;
      }
      return;
    case State::GAP:
      if (now - this->state_start_ < this->gap_ms_ * 1000UL)
        return;
      this->state_ = State::IDLE;
      // fall through
    case State::IDLE:
      break;
  }

  uint8_t digit, bit;
  if (this->find_next_coil_(digit, bit)) {
    this->start_pulse_(digit, bit);
    return;
  }
  if (this->test_index_ >= 0) {
    if (millis() - this->test_last_ >= TEST_STEP_MS)
      this->step_test_();
    return;  // keep the loop fast while the test is running
  }
  if (this->pulse_count_ > 0) {
    ESP_LOGD(TAG, "Frame done, %" PRIu32 " coil pulse(s)", this->pulse_count_);
    this->pulse_count_ = 0;
  }
  this->high_freq_.stop();
}

bool Flip7SegDisplay::find_next_coil_(uint8_t &digit, uint8_t &bit) const {
  for (uint8_t d = 0; d < this->num_digits_; d++) {
    const uint8_t dirty = (~this->known_[d] | (this->target_[d] ^ this->current_[d])) & SEGMENT_MASK;
    if (dirty == 0)
      continue;
    for (int8_t b = 6; b >= 0; b--) {  // A first, G last
      if (dirty & (1 << b)) {
        digit = d;
        bit = b;
        return true;
      }
    }
  }
  return false;
}

void Flip7SegDisplay::start_pulse_(uint8_t digit, uint8_t bit) {
  const bool on = this->target_[digit] & (1 << bit);
  const uint8_t column = this->num_digits_ - digit;  // rightmost digit = column 1
  const uint8_t ctrl = (on ? CTRL_DR : CTRL_DC) | (ROW_FOR_BIT[bit] << 1) | (column << 5);
  ESP_LOGV(TAG, "Pulse digit %u (col %u) seg %c %s, ctrl=0x%02X", digit, column, SEG_NAME[bit], on ? "on" : "off",
           ctrl);
  this->pulse_digit_ = digit;
  this->pulse_bit_ = bit;
  this->pulse_on_ = on;
  this->latch_(ctrl);  // latch stays high for the duration of the pulse
  this->state_ = State::PULSING;
  this->state_start_ = micros();
  this->pulse_count_++;
}

void Flip7SegDisplay::end_pulse_() {
  this->latch_pin_->digital_write(false);
  // Release: latch an all-zero byte so no driver stays energised.
  this->latch_(CTRL_IDLE);
  delayMicroseconds(1);
  this->latch_pin_->digital_write(false);

  const uint8_t mask = 1 << this->pulse_bit_;
  const uint8_t d = this->pulse_digit_;
  if (this->pulse_on_)
    this->current_[d] |= mask;
  else
    this->current_[d] &= ~mask;
  this->known_[d] |= mask;
}

void Flip7SegDisplay::shift_out_(uint8_t data) {
  for (uint8_t i = 0; i < 8; i++) {  // LSB first, as the legacy firmware did
    this->data_pin_->digital_write(data & 0x01);
    this->clock_pin_->digital_write(true);
    delayMicroseconds(1);
    this->clock_pin_->digital_write(false);
    delayMicroseconds(1);
    data >>= 1;
  }
}

void Flip7SegDisplay::latch_(uint8_t data) {
  this->latch_pin_->digital_write(false);
  this->shift_out_(data);
  this->latch_pin_->digital_write(true);  // rising edge transfers data to outputs
}

uint8_t Flip7SegDisplay::print(uint8_t pos, const char *str) {
  for (; *str != '\0' && pos < this->num_digits_; str++, pos++) {
    uint8_t data = NO_GLYPH;
    if (*str >= ' ' && *str <= '~')
      data = progmem_read_byte(&ASCII_TO_RAW[*str - ' ']);
    if (data == NO_GLYPH) {
      ESP_LOGW(TAG, "No representation for character '%c'", *str);
      data = UNKNOWN_GLYPH;
    }
    this->target_[pos] = data & SEGMENT_MASK;
  }
  return pos;
}

uint8_t Flip7SegDisplay::printf(uint8_t pos, const char *format, ...) {
  va_list arg;
  va_start(arg, format);
  char buffer[32];
  int ret = vsnprintf(buffer, sizeof(buffer), format, arg);
  va_end(arg);
  return ret > 0 ? this->print(pos, buffer) : 0;
}

uint8_t Flip7SegDisplay::printf(const char *format, ...) {
  va_list arg;
  va_start(arg, format);
  char buffer[32];
  int ret = vsnprintf(buffer, sizeof(buffer), format, arg);
  va_end(arg);
  return ret > 0 ? this->print(0, buffer) : 0;
}

uint8_t Flip7SegDisplay::strftime(uint8_t pos, const char *format, ESPTime time) {
  char buffer[32];
  size_t ret = time.strftime(buffer, sizeof(buffer), format);
  return ret > 0 ? this->print(pos, buffer) : 0;
}

uint8_t Flip7SegDisplay::strftime(const char *format, ESPTime time) { return this->strftime(0, format, time); }

void Flip7SegDisplay::set_raw(uint8_t pos, uint8_t segments) {
  if (pos < this->num_digits_)
    this->target_[pos] = segments & SEGMENT_MASK;
}

void Flip7SegDisplay::force_refresh() {
  memset(this->known_, 0, sizeof(this->known_));
  this->high_freq_.start();
}

void Flip7SegDisplay::clear() {
  memset(this->target_, 0, sizeof(this->target_));
  this->high_freq_.start();
}

void Flip7SegDisplay::segment_test() {
  ESP_LOGI(TAG, "Segment test: digits left to right, segments A..G");
  this->test_index_ = 0;
  this->test_last_ = millis() - TEST_STEP_MS;
  this->clear();
}

void Flip7SegDisplay::step_test_() {
  this->test_last_ = millis();
  memset(this->target_, 0, sizeof(this->target_));
  const int16_t total = this->num_digits_ * 7;
  if (this->test_index_ >= total) {
    ESP_LOGI(TAG, "Segment test done");
    this->test_index_ = -1;
    this->update();
    return;
  }
  const uint8_t digit = this->test_index_ / 7;
  const uint8_t bit = 6 - (this->test_index_ % 7);  // A..G
  ESP_LOGI(TAG, "Segment test: digit %u segment %c", digit, SEG_NAME[bit]);
  this->target_[digit] = 1 << bit;
  this->test_index_++;
}

}  // namespace flip7seg
}  // namespace esphome

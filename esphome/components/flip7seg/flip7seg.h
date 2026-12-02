#pragma once

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/time.h"
#include "esphome/components/display/display.h"

namespace esphome {
namespace flip7seg {

class Flip7SegDisplay;
using flip7seg_writer_t = display::DisplayWriter<Flip7SegDisplay>;

/// Driver for an electromechanical (flip) 7-segment display.
///
/// Hardware: a shift register (74HC595-style, LSB first) feeds row/column
/// address decoders and H-bridge drivers. One control byte selects one coil:
///   bit 0      DR  - drive row side   -> segment set (visible)
///   bits 1..3  row address            -> segment (A=0 G=1 B=2 F=3 C=4 E=5 D=6)
///   bit 4      DC  - drive column side -> segment reset (hidden)
///   bits 5..7  column address         -> digit (1 = rightmost)
/// A coil is energised only while a byte with DR or DC is latched. After every
/// pulse an all-zero byte is latched so no driver stays on (the legacy firmware
/// left the last byte applied, which kept the drivers warm).
///
/// Frames are diffed against the known mechanical state and only changed coils
/// are pulsed, one at a time, from loop() without blocking.
class Flip7SegDisplay : public PollingComponent {
 public:
  static constexpr uint8_t MAX_DIGITS = 7;

  void set_writer(flip7seg_writer_t &&writer) { this->writer_ = writer; }
  void set_data_pin(GPIOPin *pin) { this->data_pin_ = pin; }
  void set_clock_pin(GPIOPin *pin) { this->clock_pin_ = pin; }
  void set_latch_pin(GPIOPin *pin) { this->latch_pin_ = pin; }
  void set_num_digits(uint8_t n) { this->num_digits_ = n; }
  /// Coil pulse length in ms (clamped to 1..50).
  void set_pulse_length(uint32_t ms) { this->pulse_ms_ = clamp<uint32_t>(ms, 1, 50); }
  /// Pause between two coil pulses in ms.
  void set_pulse_gap(uint32_t ms) { this->gap_ms_ = ms; }

  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::HARDWARE; }

  /// Print `str` starting at digit `pos` (0 = leftmost). One character per digit.
  uint8_t print(uint8_t pos, const char *str);
  uint8_t print(const char *str) { return this->print(0, str); }
  uint8_t printf(uint8_t pos, const char *format, ...) __attribute__((format(printf, 3, 4)));
  uint8_t printf(const char *format, ...) __attribute__((format(printf, 2, 3)));
  uint8_t strftime(uint8_t pos, const char *format, ESPTime time) __attribute__((format(strftime, 3, 0)));
  uint8_t strftime(const char *format, ESPTime time) __attribute__((format(strftime, 2, 0)));
  /// Set raw segments of digit `pos` (bit order 0bPABCDEFG, P is ignored).
  void set_raw(uint8_t pos, uint8_t segments);

  /// Forget the mechanical state and re-pulse every coil on the next frame.
  void force_refresh();
  /// Blank the display (until the next update()).
  void clear();
  /// Walk through all segments one by one (digit 0..n-1, A..G), then resume.
  void segment_test();
  bool is_busy() const { return this->state_ != State::IDLE; }

  uint8_t get_num_digits() const { return this->num_digits_; }
  /// Believed mechanical state of digit `pos` (0 = leftmost), 0bPABCDEFG.
  uint8_t get_segments(uint8_t pos) const { return pos < this->num_digits_ ? this->current_[pos] : 0; }
  /// Segments of digit `pos` whose mechanical state is known (bit set = known).
  uint8_t get_known(uint8_t pos) const { return pos < this->num_digits_ ? this->known_[pos] : 0; }

 protected:
  enum class State : uint8_t { IDLE, PULSING, GAP };

  void shift_out_(uint8_t data);
  void latch_(uint8_t data);
  bool find_next_coil_(uint8_t &digit, uint8_t &bit) const;
  void start_pulse_(uint8_t digit, uint8_t bit);
  void end_pulse_();
  void step_test_();

  GPIOPin *data_pin_{nullptr};
  GPIOPin *clock_pin_{nullptr};
  GPIOPin *latch_pin_{nullptr};
  uint8_t num_digits_{4};
  uint32_t pulse_ms_{5};
  uint32_t gap_ms_{2};
  flip7seg_writer_t writer_{};

  uint8_t target_[MAX_DIGITS]{};   ///< requested segments, 0bPABCDEFG
  uint8_t current_[MAX_DIGITS]{};  ///< believed mechanical state
  uint8_t known_[MAX_DIGITS]{};    ///< bit set = state of that segment is known

  State state_{State::IDLE};
  uint32_t state_start_{0};
  uint8_t pulse_digit_{0};
  uint8_t pulse_bit_{0};
  bool pulse_on_{false};
  uint32_t pulse_count_{0};

  int16_t test_index_{-1};  ///< -1 = no segment test running
  uint32_t test_last_{0};

  HighFrequencyLoopRequester high_freq_;
};

}  // namespace flip7seg
}  // namespace esphome

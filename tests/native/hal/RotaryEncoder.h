#pragma once

class RotaryEncoder {
 public:
  enum class LatchMode { FOUR3 };

  explicit RotaryEncoder(LatchMode) {}
  void tick(int, int) {
    position_ += directed_step;
    directed_step = 0;
  }
  long getPosition() const { return position_; }

  static inline int directed_step = 0;

 private:
  long position_ = 0;
};

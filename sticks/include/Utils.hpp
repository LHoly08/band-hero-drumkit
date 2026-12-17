#ifndef BH_UTILS
#define BH_UTILS

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "ButtonPress.hpp"
#include "SpherePosition.hpp"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace bh {

static constexpr std::uint64_t receiver_mac_value = BH_MAC;

constexpr std::array<std::uint8_t, 6> ReceiverMAC{
    static_cast<std::uint8_t>(receiver_mac_value >> 40),
    static_cast<std::uint8_t>(receiver_mac_value >> 32),
    static_cast<std::uint8_t>(receiver_mac_value >> 24),
    static_cast<std::uint8_t>(receiver_mac_value >> 16),
    static_cast<std::uint8_t>(receiver_mac_value >> 8),
    static_cast<std::uint8_t>(receiver_mac_value),
};

constexpr ::gpio_num_t STATE_BUTTON_PIN = ::GPIO_NUM_0;
constexpr ::gpio_num_t GREEN_LED_PIN = ::GPIO_NUM_20;
constexpr ::gpio_num_t RED_LED_PIN = ::GPIO_NUM_19;
constexpr ::gpio_num_t SENSOR_RESET_PIN = ::GPIO_NUM_21;

template <::gpio_num_t pin>
[[gnu::always_inline]]
inline ::esp_err_t set_led(bool on) noexcept {
  return ::gpio_set_level(pin, on ? 0 : 1);
}

constexpr std::uint32_t BUTTON_POLL_MS = 10;

inline void wait_for_button_release() noexcept {
  do {
    while (::gpio_get_level(bh::STATE_BUTTON_PIN) == 0) {
      ::vTaskDelay(pdMS_TO_TICKS(bh::BUTTON_DEBOUNCE_MS));
    }
    ::vTaskDelay(pdMS_TO_TICKS(bh::BUTTON_DEBOUNCE_MS));
  } while (::gpio_get_level(bh::STATE_BUTTON_PIN) == 0);
}

static_assert(sizeof(::TickType_t) == sizeof(std::uint32_t));

struct Coordinates {
  float pitch{};
  float yaw{};
  float roll{};

  Coordinates operator-(const Coordinates &other) const {
    return {.pitch = this->pitch - other.pitch,
            .yaw = this->yaw - other.yaw,
            .roll = this->roll - other.roll};
  }
};

enum class Direction : std::uint8_t {
  PositiveReal = 0,
  PositiveImag,
  NegativeReal,
  NegativeImag,
};

/* ----- Closest Direction Implementations ----- */

inline Direction closest_direction_reference(float radians) noexcept {
  constexpr float ONE_OVER_HALF_PI = 1.0f / (std::numbers::pi_v<float> * 0.5f);
  constexpr float TWO_PI = std::numbers::pi_v<float> * 2.0f;

  const float angle = std::remainder(radians, TWO_PI);
  const std::int32_t quadrant =
      static_cast<std::int32_t>(std::round(angle * ONE_OVER_HALF_PI));

  return static_cast<Direction>(quadrant & 0b11);
}

inline Direction closest_direction_threshold(float radians) noexcept {
  constexpr float QUARTER_PI = std::numbers::pi_v<float> / 4.0f;

  const float angle = std::abs(radians);

  if (angle < QUARTER_PI || angle >= 7.0f * QUARTER_PI) {
    return Direction::PositiveReal;
  }
  if (angle >= 3.0f * QUARTER_PI && angle <= 5.0f * QUARTER_PI) {
    return Direction::NegativeReal;
  }

  const bool positive = (radians > 0.0f) != (angle > 5.0f * QUARTER_PI);

  return positive ? Direction::PositiveImag : Direction::NegativeImag;
}

inline Direction closest_direction(float radians) noexcept {
  constexpr auto threshold = [](float multiplier) consteval -> std::uint32_t {
    constexpr float QUARTER_PI = std::numbers::pi_v<float> / 4.0f;
    return std::bit_cast<std::uint32_t>(multiplier * QUARTER_PI);
  };

  const auto bits = std::bit_cast<std::uint32_t>(radians);
  const auto magnitude = bits & 0x7FFFFFFFu;
  const bool negative = bits >> 31;

  if (magnitude < threshold(1.0f) || magnitude >= threshold(7.0f)) {
    return Direction::PositiveReal;
  }
  if (magnitude >= threshold(3.0f) && magnitude <= threshold(5.0f)) {
    return Direction::NegativeReal;
  }
  const bool positive = negative == (magnitude > threshold(5.0f));

  return positive ? Direction::PositiveImag : Direction::NegativeImag;
}

/* ----- End of Closest Direction Implementations ----- */

} // namespace bh

#endif

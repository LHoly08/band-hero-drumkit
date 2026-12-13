#ifndef BH_PLAY
#define BH_PLAY

#include "KitConfig.hpp"
#include "Pads.hpp"
#include "Utils.hpp"

#include "esp_attr.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_now.h"
#include "esp_wifi.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <inplace_vector>
#include <meta>
#include <ranges>
#include <string_view>
#include <utility>
#include <variant>

namespace bh {

template <bh::State S>
concept Playing =
    S == bh::State::PlayingSerial || S == bh::State::PlayingFreestyle ||
    S == bh::State::PlayingHub;

namespace detail {

template <bh::State S>
  requires Playing<S>
struct RequiredPacketType {
  using Packet_t = bh::Vec3;
};

template <> struct RequiredPacketType<bh::State::PlayingFreestyle> {
  using Packet_t = bh::Packet;
};

template <bh::State S>
  requires Playing<S>
class RequiredNote final {
public:
  [[gnu::always_inline]] inline constexpr void
  operator=(std::uint32_t n) noexcept {
    note = n;
  }
  [[gnu::always_inline]] inline constexpr bool
  operator!=(std::uint32_t n) noexcept {
    return note != n;
  }

private:
  std::uint32_t note{};
};

template <> class RequiredNote<bh::State::PlayingFreestyle> final {};

} // namespace detail

// Keep setup shared between playing modes.
[[gnu::noinline]]
void setup(void *context, bh::State state, const KitConfig &kit, bool *error,
           const char *&errorString) pre(context != nullptr);

template <bh::State S>
  requires Playing<S>
class Play {
public:
  Play(AtomicState &state, const KitConfig &kit, bool *error,
       const char *&errorString) noexcept pre(error != nullptr)
      pre(instance == nullptr);
  ~Play() noexcept;

  void loop() noexcept;

private:
  static Play<S> *instance;

  static void ReceivedCallback(const ::esp_now_recv_info_t *esp_now_info,
                               const std::uint8_t *data, int data_len) noexcept;

  friend void setup(void *context, bh::State state, const KitConfig &kit,
                    bool *error, const char *&errorString);

  AtomicState &m_state;
  const KitConfig &m_kit;
  using Note_t = detail::RequiredNote<S>;

  Note_t m_note{};

  using Packet_t = detail::RequiredPacketType<S>::Packet_t;
  bh::Queue<Packet_t, 5> m_queue;
  std::inplace_vector<bh::Pad<bh::PadType::Pedal, false>, 4> m_pedals;
  std::inplace_vector<bh::StickPlayable, 30> m_sticks;
  // Declared last: stops the worker before any pad PCM can be destroyed.
  bh::AudioPlayer m_audio;
};

template <bh::State S>
  requires Playing<S>
Play<S> *Play<S>::instance = nullptr;

// ----- Definitions -----

template <bh::State S>
  requires Playing<S>
Play<S>::Play(AtomicState &state, const KitConfig &kit, bool *error,
              const char *&errorString) noexcept
    : m_state(state), m_kit(kit) {

  if constexpr (S == bh::State::PlayingFreestyle) {
    const auto result = m_audio.start();

    if (result != ESP_OK) {
      *error = true;
      errorString = "Cannot start audio";
      ESP_LOGE("Play", "Cannot start audio: %s", ::esp_err_to_name(result));
      return;
    }
  }

  setup(this, S, kit, error, errorString);
}

template <bh::State S>
  requires Playing<S>
Play<S>::~Play() noexcept {
  if (instance == this) {
    ::esp_now_unregister_recv_cb();
    ::esp_now_deinit();
    ::esp_wifi_stop();
    ::esp_wifi_deinit();
    instance = nullptr;
  }
  if constexpr (S == bh::State::PlayingFreestyle) {
    m_audio.stop();
  }
}

template <bh::State S>
  requires Playing<S>
void Play<S>::ReceivedCallback(const ::esp_now_recv_info_t *esp_now_info,
                               const std::uint8_t *data,
                               int data_len) noexcept {
  if (instance == nullptr || esp_now_info == nullptr ||
      esp_now_info->src_addr == nullptr || data == nullptr ||
      data_len != sizeof(bh::Packet)) {
    return;
  }

  // Every stick sends XYZ followed by speed. Hub and serial modes queue only
  // the XYZ prefix.
  Packet_t packet;
  std::memcpy(&packet, data, sizeof(packet));

  instance->m_queue.push(packet);
}

template <bh::State S>
  requires Playing<S>
void Play<S>::loop() noexcept {

  [[maybe_unused]] const std::uint8_t pedalsSize = m_pedals.size();

  while (m_state.load(std::memory_order_relaxed) == S) {

    if constexpr (S == bh::State::PlayingFreestyle) {
      for (const auto &pedal : m_pedals) {
        pedal.play(m_audio);
      }
    }
    [[maybe_unused]] std::uint32_t val{};

    if constexpr (S != bh::State::PlayingFreestyle) {
      for (auto &&[i, pedal] :
           std::as_const(m_pedals) | std::ranges::views::enumerate) {
        val |= ((1u << i) * pedal.pressed());
      }
    }

    Packet_t packet{};
    while (m_queue.pop(&packet)) {

      if constexpr (S != bh::State::PlayingFreestyle) {

        // The wire format assigns the low bits to pedals, followed by one bit
        // per stick pad.

        for (auto &&[i, pad] :
             std::as_const(m_sticks) | std::ranges::views::enumerate) {
          const bool isInside = std::visit(
              [this, &packet](const auto &pad) -> bool {
                return pad.inside(packet, m_kit.tolerance, nullptr);
              },
              pad);

          if (isInside) {
            val |= (1u << (i + pedalsSize));
            break;
          }
        }

      } else { // ----- Play Freestyle -----

        for (const auto &pad : m_sticks) {
          std::visit(
              [this, &packet](const auto &pad) -> void {
                float radialSquared{};
                const bool hit =
                    pad.inside(packet.coords, m_kit.tolerance, &radialSquared);

                if (hit) {
                  pad.play(m_audio, radialSquared, packet.speed);
                }
              },
              pad);
        }
      }
    }
    if constexpr (S != bh::State::PlayingFreestyle) {
      if (m_note != val) {

        m_note = val;
        val <<= 2;

        if constexpr (S == bh::State::PlayingHub) {

          (void)::esp_now_send(m_kit.macAddress.data(),
                               reinterpret_cast<const std::uint8_t *>(&val),
                               sizeof(val));

        } else if constexpr (S == bh::State::PlayingSerial) {

          (void)std::fwrite(&val, 1, sizeof(val), stdout);
          (void)std::fflush(stdout);
        }
      }
    }
  }
}

// ----- End of Definitions -----

} // namespace bh

#endif

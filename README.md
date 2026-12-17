# band-hero-drumkit

Two independent ESP-IDF projects make up the drumkit:

- [`sticks/`](sticks/README.md): ESP32-C6 firmware for BNO085-equipped sticks.
  It estimates chest-relative tip positions and sends XYZ/speed hit packets
  over ESP-NOW. Debug builds also emit serial hit records.
- [`base/`](base/README.md): ESP32-S3 or classic ESP32 receiver. At startup it loads the SD
  card kit and opens configuration mode. Use the web editor to assign pads,
  then select freestyle I2S playback, serial output, or ESP-NOW hub output
  with the mode button. See the [base packet format](base/README.md#wireless-stick-input)
  for the player-ID conflict and how strikes are grouped before transmission.
- `shared/HitPacket.hpp`: the common 16-byte wire format. Flash matching base
  and stick firmware; legacy angle packets have the same size but different
  semantics.

## Build

Use an activated ESP-IDF 6 environment, CMake 3.31 or newer, and a C++26-capable
toolchain with GCC contracts and reflection support for both firmwares. Each
project has its own configuration and build directory; there is no combined
root build.

From the repository root, build the sticks:

```sh
cd sticks
idf.py -DMAC=001122334455 build
```

In a separate shell at the repository root, build the base. The default
target is ESP32-S3 with PSRAM and core-1 audio:

```sh
cd base
idf.py build
```

CMake downloads the pinned u8g2 component and Lua sources during the base's
initial configuration. See each project's README for wiring, configuration,
and current limitations. Use `-DDEBUG=ON` for sticks serial hit capture.
The repository currently contains no host test suites; stick hardware checks
are listed in [sticks/TESTING.md](sticks/TESTING.md).

For sticks, `MAC` identifies the receiving drum base. For the base, `MAC`
identifies the downstream game hub when using hub mode; configure it with
`idf.py -DMAC=001122334455 build` from `base/`. Both default to an all-zero
placeholder. On the stick, send `M` followed by a space and the base’s
12-digit station MAC over serial to save the receiver. On the base, set
**Hub MAC address** in the web editor and save the kit to override the build default.

## Hardware benchmark

The [inverse square root benchmark](benchmarks/inverse-sqrt/README.md)
compares the standard calculation with two fast approximations on the ESP32-C6
and ESP32-S3. It runs from RAM and reports cycles per input and numerical
error. Reset the board to resume the installed firmware.

## C++ namespace convention

Qualify symbols defined in another file, even when they belong to the current
namespace: `bh::` for project symbols, `std::` for the standard library, and
`::` for APIs and types in the global namespace. Keep same-file names
unqualified when lookup permits; avoid `using namespace` directives.

Retain required class and enum scopes, such as `Play<S>::loop()` and
`State::Config`. Macros have no namespace and stay unqualified, including
`ESP_ERROR_CHECK`, `pdMS_TO_TICKS`, and `stdout`.

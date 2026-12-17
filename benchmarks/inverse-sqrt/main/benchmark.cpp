#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "esp_cpu.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr int count = 128;
constexpr int trials = 31;
float inputs[count], outputs[count];
using Kernel = void (*)();

template<int steps>
float inverse(float x) {
    if constexpr (steps == 0) {
        return 1.0f / std::sqrt(x);
    }
    const float half = x * 0.5f;
    float y = std::bit_cast<float>(0x5F3759DFu -
                                   (std::bit_cast<std::uint32_t>(x) >> 1));
    for (int i = 0; i < steps; ++i) {
        y = y * (1.5f - half * y * y);
    }
    return y;
}

template<int steps>
[[gnu::noinline]] void batch() {
    for (int i = 0; i < count; ++i) {
        outputs[i] = inverse<steps>(inputs[i]);
    }
}

void measure(const char *label, Kernel kernel) {
    std::uint32_t cycles[trials];
    kernel();
    for (auto &elapsed : cycles) {
        const auto start = esp_cpu_get_cycle_count();
        asm volatile("" ::: "memory");
        kernel();
        asm volatile("" ::: "memory");
        elapsed = esp_cpu_get_cycle_count() - start;
    }
    std::sort(cycles, cycles + trials);
    double max_error = 0;
    for (int i = 0; i < count; ++i) {
        const double error = std::abs(outputs[i] * std::sqrt(double(inputs[i])) - 1.0);
        max_error = std::max(max_error, error);
    }
    std::printf("%s median=%.2f min=%.2f cycles/input max_rel_error=%.9g\n",
                label, double(cycles[trials / 2]) / count,
                double(cycles[0]) / count, max_error);
}
} // namespace

extern "C" void app_main() {
    // Repeat so a serial monitor can attach after the RAM upload.
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(2000));
        std::printf("\n%s inverse sqrt | %d batches of %d inputs\n",
                    CONFIG_IDF_TARGET, trials, count);
        for (bool calibration : {false, true}) {
            std::puts(calibration ? "Horizontal squared length [0.01, 1]"
                                  : "Quaternion squared norm [0.99, 1.01]");
            for (int i = 0; i < count; ++i) {
                const float t = float(i) / (count - 1);
                inputs[i] = calibration ? 0.01f + t * 0.99f : 0.99f + t * 0.02f;
            }
            inputs[count / 2] = 1.0f;
            measure("standard", batch<0>);
            measure("fast x2 ", batch<2>);
            measure("fast x3 ", batch<3>);
        }
    }
}

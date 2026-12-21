#include "controls.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

uint32_t nowMs() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

static constexpr gpio_num_t CALL = GPIO_NUM_1, END = GPIO_NUM_2;

void controlsBegin() {
    gpio_config_t c = {};
    c.pin_bit_mask = (1ULL << CALL) | (1ULL << END);
    c.mode = GPIO_MODE_INPUT;
    c.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&c));
}

// The two momentary switches are active low. A chord has both bits set.
static int buttons() {
    return (!gpio_get_level(CALL) ? 1 : 0) | (!gpio_get_level(END) ? 2 : 0);
}

bool bootResetRequested() {
    if (buttons() != 3) return false;
    const auto start = nowMs();
    while (buttons() == 3 && nowMs() - start < 15000) vTaskDelay(pdMS_TO_TICKS(10));
    const bool erase = nowMs() - start >= 15000;
    // A partial boot chord must not become a call or setup gesture on release.
    while (buttons()) vTaskDelay(pdMS_TO_TICKS(20));
    return erase;
}

static ButtonState buttonsState;

void requireFreshPress() {
    buttonsState.requireRelease();
}

Gesture controlsTick(bool idle) {
    return buttonsState.update(buttons(), nowMs(), idle);
}

#include "config_select.h"
#include "network.h"
#include "controls.h"
#include "audio.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include <cstring>
#include <cstdio>
#include <string>

// This task alone owns call state. Only a matching server acknowledgement starts audio.
enum class State { Idle, Pending, Outgoing, Incoming, Accepting, Active };
static State state = State::Idle;
static std::string callId;
static bool ready = false, peer = false, stopping = false;
static uint32_t ringAt = 0, pendingAt = 0, batteryAt = 0, flashAt = 0;
static unsigned batteryMv = 0, low = 0, flashes = 0;
static adc_oneshot_unit_handle_t adc = nullptr;
static adc_cali_handle_t cal = nullptr;
static constexpr gpio_num_t LINK = GPIO_NUM_6, CALL = GPIO_NUM_7, BAT = GPIO_NUM_3;

static void idle() {
    stopping = false;
    state = State::Idle;
    callId.clear();
    audioClear();
}

void onSocketLost() {
    ready = peer = false;
    idle();
}

static bool control(const char* type) {
    if (!ready) return false;
    cJSON* j = cJSON_CreateObject();
    if (!j) return false;
    const bool built = cJSON_AddStringToObject(j, "type", type) &&
                       (callId.empty() || cJSON_AddStringToObject(j, "callId", callId.c_str()));
    char* text = built ? cJSON_PrintUnformatted(j) : nullptr;
    const bool ok = text && sendText(text);
    cJSON_free(text);
    cJSON_Delete(j);
    return ok;
}

void sendAudio(const uint8_t* data, size_t size) {
    if (ready && !stopping && state == State::Active) sendBinary(data, size);
}

void onSocketMessage(uint8_t op, const uint8_t* data, size_t size) {
    if (op == 2) {
        if (ready && !stopping && state == State::Active) audioReceive(data, size);
        return;
    }
    if (op != 1) return;
    cJSON* j = cJSON_ParseWithLength(reinterpret_cast<const char*>(data), size);
    if (!j) return;
    const char* type = cJSON_GetStringValue(cJSON_GetObjectItem(j, "type"));
    const char* id = cJSON_GetStringValue(cJSON_GetObjectItem(j, "callId"));
    const std::string event = type ? type : "";
    const bool hasId = id && *id;
    if (event == "ready" && !ready) {
        ready = true;
        idle();
    } else if (event == "peer.status") {
        peer = cJSON_IsTrue(cJSON_GetObjectItem(j, "online"));
    } else if (event == "call.ended" && hasId && callId == id) {
        idle();
        audioTone(440, 180);
    } else if (event == "call.unavailable" && state == State::Pending) {
        idle();
        audioTone(220, 350);
    } else if (ready && !stopping && hasId) {
        if (event == "call.incoming" && (state == State::Idle || state == State::Pending)) {
            callId = id;
            state = State::Incoming;
            ringAt = nowMs() - 2000;
            // A green button already held for another reason must not answer on release.
            requireFreshPress();
        } else if (event == "call.outgoing" && state == State::Pending) {
            callId = id;
            state = State::Outgoing;
        } else if (event == "call.connected" && callId == id &&
                   (state == State::Accepting || state == State::Outgoing)) {
            audioClear();
            state = State::Active;
        }
    }
    cJSON_Delete(j);
}

static void batteryBegin() {
#if BATTERY_MONITOR_ENABLED
    adc_oneshot_unit_init_cfg_t unit = {};
    unit.unit_id = ADC_UNIT_1;
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit, &adc));
    adc_oneshot_chan_cfg_t channel = {};
    channel.atten = ADC_ATTEN_DB_12;
    channel.bitwidth = ADC_BITWIDTH_DEFAULT;
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, ADC_CHANNEL_0, &channel));
    adc_cali_curve_fitting_config_t fit = {};
    fit.unit_id = ADC_UNIT_1;
    fit.chan = ADC_CHANNEL_0;
    fit.atten = channel.atten;
    fit.bitwidth = channel.bitwidth;
    ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&fit, &cal));
#endif
}

// GPIO0 is deliberately ignored on the USB bench. The divider halves cell voltage.
static void batteryTick() {
    const auto now = nowMs();
    if (!adc || !cal || now - batteryAt < 1000) return;
    batteryAt = now;
    int raw, mv;
    if (adc_oneshot_read(adc, ADC_CHANNEL_0, &raw) != ESP_OK ||
        adc_cali_raw_to_voltage(cal, raw, &mv) != ESP_OK) return;
    const unsigned voltage = mv * 2;
    batteryMv = batteryMv ? (batteryMv * 3 + voltage) / 4 : voltage;
    low = batteryMv <= 3000 ? low + 1 : 0;
    if (low >= 5) {
        audioClear();
        if (state == State::Active) control("call.end");
        networkStop();
        gpio_set_level(LINK, 0);
        gpio_set_level(CALL, 0);
        gpio_set_level(BAT, 0);
        // Hold the amplifier mute where supported. Other loads can still drain the cell.
        gpio_hold_en(GPIO_NUM_16);
        gpio_deep_sleep_hold_en();
        esp_deep_sleep_start();
    }
    static uint32_t reported = 0;
    if (ready && now - reported >= 30000) {
        reported = now;
        char message[96];
        snprintf(message, sizeof(message), "{\"type\":\"device.status\",\"batteryMv\":%u}", batteryMv);
        sendText(message);
    }
}

static void leds() {
    const auto t = nowMs();
    const auto pulse = t % 3000;
    bool link = ready || pulse < 100 || (pulse >= 250 && pulse < 350);
    if (inSetup()) link = (t / 125) % 2;
    else if (!wifiOnline()) link = (t / 500) % 2;

    bool call = state == State::Active;
    if (state == State::Incoming || state == State::Accepting) call = (t / 125) % 2;
    if (state == State::Outgoing || state == State::Pending) call = (t / 500) % 2;
    bool bat = batteryMv && batteryMv <= 3400 && t % 5000 < 100;
    if (batteryMv && batteryMv <= 3200) bat = (t / 125) % 2;
    if (flashes) {
        const auto elapsed = t - flashAt;
        if (elapsed >= flashes * 500) flashes = 0;
        else bat = elapsed % 500 < 200;
    }
    gpio_set_level(LINK, link);
    gpio_set_level(CALL, call && !stopping);
    gpio_set_level(BAT, bat);
}

static void gesture(Gesture g) {
    if (g == Gesture::Restart) esp_restart();
    if (g == Gesture::Setup) {
        if (!inSetup()) startSetup();
        return;
    }
    if (inSetup()) {
        if (g == Gesture::End) stopSetup();
        return;
    }
    if (stopping) return;
    if (g == Gesture::Call) {
        if (state == State::Incoming) {
            audioClear();
            if (!control("call.accept")) return networkReconnect();
            state = State::Accepting;
            pendingAt = nowMs();
        } else if (state == State::Idle) {
            if (!ready || !peer) {
                audioTone(220, 300);
                return;
            }
            if (!control("call.request")) return networkReconnect();
            state = State::Pending;
            pendingAt = nowMs();
        }
    } else if (g == Gesture::End) {
        if (state == State::Pending) {
            // No call ID yet. Dropping this session cancels any in-flight request.
            networkReconnect();
        } else if (state != State::Idle) {
            stopping = true;
            audioClear();
            pendingAt = nowMs();
            const char* action = state == State::Active ? "call.end" :
                                 state == State::Outgoing ? "call.cancel" : "call.reject";
            if (!control(action)) networkReconnect();
        } else if (batteryMv) {
            flashes = batteryMv >= 3950 ? 4 : batteryMv >= 3750 ? 3 : batteryMv >= 3500 ? 2 : 1;
            flashAt = nowMs();
        }
    }
}

static bool validConfig() {
    return strlen(DEVICE_TOKEN) == 64 && strspn(DEVICE_TOKEN, "0123456789abcdefABCDEF") == 64 &&
           strlen(SETUP_PASSWORD) >= 8 && strlen(SETUP_PASSWORD) <= 63 &&
           strcmp(SETUP_PASSWORD, "replace-with-unique-password") != 0 &&
           (!strcmp(DEVICE_ID, "A") || !strcmp(DEVICE_ID, "B")) &&
           (strncmp(SERVER_URI, "wss://", 6) == 0 ||
            (ALLOW_INSECURE_WS && strncmp(SERVER_URI, "ws://", 5) == 0)) &&
           strcmp(SERVER_URI, "wss://phone.example.com/connect") != 0;
}

extern "C" void app_main() {
    gpio_config_t g = {};
    g.pin_bit_mask = (1ULL << LINK) | (1ULL << CALL) | (1ULL << BAT);
    g.mode = GPIO_MODE_OUTPUT;
    ESP_ERROR_CHECK(gpio_config(&g));
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(GPIO_NUM_16);
    controlsBegin();
    audioBegin();
    if (!validConfig()) {
        ESP_LOGE("tefi", "Check device ID, token, setup password and server URL in main/config.h");
        gpio_set_level(BAT, 1);
        return;
    }
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    batteryBegin();
    networkBegin(bootResetRequested());
    while (true) {
        networkTick();
        gesture(controlsTick(state == State::Idle));
        batteryTick();
        leds();
        const auto now = nowMs();
        if ((state == State::Pending || state == State::Accepting || stopping) && now - pendingAt > 5000) {
            networkReconnect();
        }
        if (!stopping && state == State::Incoming && now - ringAt >= 2000) {
            ringAt = now;
            audioTone(880, 350);
        }
        audioTick(!stopping && state == State::Active);
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

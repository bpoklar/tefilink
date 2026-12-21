#include "audio.h"
#include "controls.h"
#include "frames.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_err.h"
#include <cmath>
#include <cstring>

// One 20 ms packet is 320 mono samples. The shared I2S bus has two 32-bit slots.
static constexpr size_t SAMPLES = 320;
static constexpr size_t BYTES = SAMPLES * sizeof(int16_t);
static i2s_chan_handle_t tx = nullptr, rx = nullptr;
static int32_t input[2 * SAMPLES], output[2 * SAMPLES];
static int16_t pcm[SAMPLES];
static CaptureGate capture;
static int16_t playback[4][SAMPLES];
static unsigned head = 0, count = 0;
static uint32_t lastVoice = 0, toneStart = 0, toneDuration = 0;
static unsigned toneHz = 0, phase = 0;
static bool voiceSeen = false;

// GPIO16 drives the existing NPN transistor. HIGH pulls the amplifier SD pin low.
void audioMute(bool mute) {
    gpio_set_level(GPIO_NUM_16, mute);
}

void audioBegin() {
    ESP_ERROR_CHECK(gpio_set_direction(GPIO_NUM_16, GPIO_MODE_OUTPUT));
    audioMute(true);
    i2s_chan_config_t c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    c.dma_desc_num = DMA_BLOCKS;
    c.dma_frame_num = SAMPLES;
    c.auto_clear_after_cb = true; // Play silence instead of repeating old DMA audio on underrun.
    ESP_ERROR_CHECK(i2s_new_channel(&c, &tx, &rx));

    i2s_std_config_t s = {};
    s.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
    s.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    s.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    s.gpio_cfg.bclk = GPIO_NUM_19;
    s.gpio_cfg.ws = GPIO_NUM_18;
    s.gpio_cfg.dout = GPIO_NUM_14;
    s.gpio_cfg.din = GPIO_NUM_20;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &s));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx, &s));
    ESP_ERROR_CHECK(i2s_channel_enable(tx));
    ESP_ERROR_CHECK(i2s_channel_enable(rx));
}

void audioClear() {
    audioMute(true);
    capture.reset();
    head = count = 0;
    voiceSeen = false;
    toneDuration = 0;
}

void audioReceive(const uint8_t* data, size_t len) {
    if (len != BYTES) return;
    if (count == 4) {
        head = (head + 1) % 4;
        --count;
    }
    memcpy(playback[(head + count) % 4], data, BYTES);
    ++count;
}

void audioTone(unsigned frequency, unsigned durationMs) {
    toneHz = frequency;
    toneStart = nowMs();
    toneDuration = durationMs;
    phase = 0;
}

void audioTick(bool active) {
    static uint32_t next = 0;
    const auto now = nowMs();
    if (static_cast<int32_t>(now - next) < 0) return;
    next = now + 20;
    if (now - toneStart >= toneDuration) toneDuration = 0;

    memset(output, 0, sizeof(output));
    if (active && count) {
        for (size_t i = 0; i < SAMPLES; ++i) {
            int32_t sample = playback[head][i];
            if (std::abs(sample) > 400) {
                lastVoice = now;
                voiceSeen = true;
            }
            // Duplicate mono to both slots. Digital attenuation cannot guarantee a safe SPL.
            output[2 * i] = output[2 * i + 1] = sample * 16384;
        }
        head = (head + 1) % 4;
        --count;
    } else if (toneDuration) {
        for (size_t i = 0; i < SAMPLES; ++i) {
            int32_t sample = static_cast<int32_t>(std::sin(phase++ * 6.283185307 * toneHz / 16000.0) * 4000);
            output[2 * i] = output[2 * i + 1] = sample * 65536;
        }
    }

    size_t written = 0, received = 0;
    const bool played = i2s_channel_write(tx, output, sizeof(output), &written, 5) == ESP_OK &&
                        written == sizeof(output);
    audioMute(!played || !(active || toneDuration));
    // Keep draining RX while idle so stale samples cannot accumulate indefinitely.
    const bool complete = i2s_channel_read(rx, input, sizeof(input), &received, 5) == ESP_OK &&
                          received == sizeof(input);
    if (!capture.allow(active, complete)) return;

    // Voice switching suppresses local speech during remote playback and its acoustic tail.
    if (now - lastVoice >= 160) voiceSeen = false;
    for (size_t i = 0; i < SAMPLES; ++i) {
        pcm[i] = (toneDuration || voiceSeen) ? 0 : static_cast<int16_t>(input[2 * i] >> 16);
    }
    sendAudio(reinterpret_cast<const uint8_t*>(pcm), sizeof(pcm));
}

// Copyright 2024 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at

//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>
#include <math.h>

#include "esp_random.h"

#include "light_driver.h"
#include "storage.h"

static const char *TAG = "light_driver";

#define LED_RING_GPIO               GPIO_NUM_40
#define LED_RING_NUM                12

#define LED_INDICATOR_GPIO          GPIO_NUM_39
#define LED_INDICATOR_NUM           1

#define LED_BAR_1_GPIO              GPIO_NUM_12
#define LED_BAR_2_GPIO              GPIO_NUM_13
#define LED_BAR_3_GPIO              GPIO_NUM_38
#define LED_BAR_4_GPIO              GPIO_NUM_45
#define LED_BAR_5_GPIO              GPIO_NUM_46
#define LED_BAR_6_GPIO              GPIO_NUM_8

#define LED_BAR_NUM                 6

#define LED_FADE_MS                 500

typedef struct {
    light_mode_t mode;

    bool bar_on;
    int bar_brightness;
    int bar_temperature;

    bool ring_on;
    int ring_hue;
    int ring_saturation;
    int ring_value;
} light_info_t;

static light_info_t g_light_info = {
    .mode = LIGHT_MODE_RING_BAR,

    .bar_on = true,
    .bar_brightness = 10,
    .bar_temperature = 50,

    .ring_on = false,
    .ring_hue = 0,
    .ring_saturation = 0,
    .ring_value = 100,
};


esp_err_t light_ring_set_hsv(uint16_t hue, uint8_t saturation, uint8_t value)
{
    ESP_LOGI(TAG, "light_ring_set_hsv : %d, %d, %d", hue, saturation, value);

    if (g_light_info.mode >= LIGHT_MODE_EFFECT) {
        g_light_info.mode = LIGHT_MODE_RING_BAR;
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    if (hue > 360) {
        hue = 360;
    }

    if (saturation > 100) {
        saturation = 100;
    }

    if (value > 100) {
        value = 100;
    }

    led_ws2812_set_hsv(LED_RING_GPIO, LED_RING_NUM, hue, saturation, value, 0);

    if (g_light_info.ring_on || value > 0) {
        g_light_info.ring_on = true;
        g_light_info.ring_hue = hue;
        g_light_info.ring_saturation = saturation;
        g_light_info.ring_value = value;
    }

    storage_set("light_info", &g_light_info, sizeof(light_info_t));

    return ESP_OK;
}

/**
 * @brief set the hue of the lowlevel light
 */
esp_err_t light_ring_set_hue(uint16_t hue)
{
    return light_ring_set_hsv(hue, g_light_info.ring_saturation, g_light_info.ring_value);
}

/**
 * @brief set the saturation of the lowlevel light
 */
esp_err_t light_ring_set_saturation(uint8_t saturation)
{    
    return light_ring_set_hsv(g_light_info.ring_hue, saturation, g_light_info.ring_value);
}

esp_err_t light_ring_set_value(uint8_t value)
{
    light_ring_set_hsv(g_light_info.ring_hue, g_light_info.ring_saturation, value);

    return ESP_OK;
}

esp_err_t light_ring_get_hue(uint16_t *hue)
{
    *hue = g_light_info.ring_hue;

    return ESP_OK;
}

esp_err_t light_ring_get_saturation(uint8_t *saturation)
{
    *saturation = g_light_info.ring_saturation;

    return ESP_OK;
}

esp_err_t light_ring_get_value(uint8_t *value)
{
    *value = g_light_info.ring_value;

    return ESP_OK;
}

esp_err_t light_ring_get_hsv(uint16_t *hue, uint8_t *saturation, uint8_t *value)
{
    *hue = g_light_info.ring_hue;
    *saturation = g_light_info.ring_saturation;
    *value = g_light_info.ring_value;

    return ESP_OK;
}

esp_err_t light_ring_blink_start(uint16_t hue, uint8_t saturation, uint8_t value, uint32_t period_ms)
{
    // light_ring_set_hsv(hue, saturation, value);
    uint8_t r, g, b;
    led_hsv2rgb(hue, saturation, value, &r, &g, &b);

    led_ws2812_blink_start(LED_RING_GPIO, LED_RING_NUM, r, g, b, period_ms);

    return ESP_OK;
}

esp_err_t light_ring_blink_stop()
{
    led_ws2812_blink_stop(LED_RING_GPIO);

    return ESP_OK;
}


esp_err_t light_bar_set_cwt(int8_t brightness, int8_t temperature, uint32_t fade_ms)
{
    uint8_t cold = temperature * brightness / 100;
    uint8_t warm = brightness - cold;

    ESP_LOGD(TAG, "brightness: %d, temperature: %d, warm: %d, cold: %d",
                 brightness, temperature, warm, cold);

    gpio_num_t light_gpio_warm[] = {
        LED_BAR_1_GPIO,
        LED_BAR_3_GPIO,
        LED_BAR_5_GPIO,
    };

    for (int i = 0; i < sizeof(light_gpio_warm) / sizeof(light_gpio_warm[0]); i++) {
        led_pwm_set(light_gpio_warm[i], warm, fade_ms);
    }

    gpio_num_t light_gpio_cold[] = {
        LED_BAR_2_GPIO,
        LED_BAR_4_GPIO,
        LED_BAR_6_GPIO,
    };

    for (int i = 0; i < sizeof(light_gpio_cold) / sizeof(light_gpio_cold[0]); i++) {
        led_pwm_set(light_gpio_cold[i], cold, fade_ms);
    }

    if (g_light_info.bar_on) {
        g_light_info.bar_brightness = brightness;
        g_light_info.bar_temperature = temperature;
    }

    if (brightness > 0) {
        g_light_info.bar_on = true;
    } else if (brightness == 0) {
        g_light_info.bar_on = false;
    }

    if (g_light_info.bar_on) {
        storage_set("light_info", &g_light_info, sizeof(light_info_t));
    }

    return ESP_OK;
}

esp_err_t light_bar_set_brightness(int8_t brightness)
{
    if (brightness > 100 || brightness < 0) {
        if (brightness > 100) {
            brightness = 100;
        } else if (brightness < 0) {
            brightness = 0;
        }

        light_indicator_set_rgb(255, 255, 0);
        vTaskDelay(pdMS_TO_TICKS(100));
        light_indicator_set_rgb(0, 0, 0);
    }

    light_bar_set_cwt(brightness, g_light_info.bar_temperature, LED_FADE_MS);

    return ESP_OK;
}

esp_err_t light_bar_set_temperature(int8_t temperature)
{
    if (temperature > 100) {
        temperature = 100;
    } else if (temperature < 0) {
        temperature = 0;
    }

    light_bar_set_cwt(g_light_info.bar_brightness, temperature, LED_FADE_MS);

    return ESP_OK;
}

esp_err_t light_bar_set_on(bool on)
{
    g_light_info.bar_on = on;

    if (on) {
        light_bar_set_brightness(g_light_info.bar_brightness);
    } else {
        light_bar_set_brightness(0);
    }

    return ESP_OK;
}
esp_err_t light_bar_get_on(bool *on)
{
    *on = g_light_info.bar_on;

    return ESP_OK;
}

esp_err_t light_ring_set_on(bool on)
{
    g_light_info.ring_on = on;
    if (on) {
        light_ring_set_value(g_light_info.ring_value);
    } else {
        light_ring_set_value(0);
    }

    return ESP_OK;
}

esp_err_t light_ring_get_on(bool *on)
{
    *on = g_light_info.ring_on;

    return ESP_OK;
}

esp_err_t light_bar_get_brightness(uint8_t *brightness)
{
    *brightness = g_light_info.bar_brightness;

    return ESP_OK;
}

esp_err_t light_bar_get_temperature(uint8_t *temperature)
{
    *temperature = g_light_info.bar_temperature;

    return ESP_OK;
}

esp_err_t light_bar_blink_start(int8_t brightness, int8_t temperature, uint32_t period_ms)
{
    uint8_t warm = temperature * brightness / 100;
    uint8_t cold = brightness - warm;

    gpio_num_t light_gpio_warm[] = {
        LED_BAR_1_GPIO,
        LED_BAR_3_GPIO,
        LED_BAR_5_GPIO,
    };

    for (int i = 0; i < sizeof(light_gpio_warm) / sizeof(light_gpio_warm[0]); i++) {
        led_pwm_blink_start(light_gpio_warm[i], warm, period_ms);
    }

    gpio_num_t light_gpio_cold[] = {
        LED_BAR_2_GPIO,
        LED_BAR_4_GPIO,
        LED_BAR_6_GPIO,
    };

    for (int i = 0; i < sizeof(light_gpio_cold) / sizeof(light_gpio_cold[0]); i++) {
        led_pwm_blink_start(light_gpio_cold[i], cold, period_ms);
    }

    return ESP_OK;
}


esp_err_t light_bar_blink_stop()
{
    gpio_num_t light_gpio_warm[] = {
        LED_BAR_1_GPIO,
        LED_BAR_3_GPIO,
        LED_BAR_5_GPIO,
    };

    for (int i = 0; i < sizeof(light_gpio_warm) / sizeof(light_gpio_warm[0]); i++) {
        led_pwm_blink_stop(light_gpio_warm[i]);
    }

    gpio_num_t light_gpio_cold[] = {
        LED_BAR_2_GPIO,
        LED_BAR_4_GPIO,
        LED_BAR_6_GPIO,
    };

    for (int i = 0; i < sizeof(light_gpio_cold) / sizeof(light_gpio_cold[0]); i++) {
        led_pwm_blink_stop(light_gpio_cold[i]);
    }

    return ESP_OK;
}


/**
 * Rainbow spin effect: LEDs rotate through a rainbow of colors.
 */
void light_mode_rainbow_spin()
{
    uint16_t rainbow_hue = 0;
    while (g_light_info.mode == LIGHT_MODE_RAINBOW_SPIN) {
        for (int i = 0; i < LED_RING_NUM; i++) {
            uint16_t current_hue = (rainbow_hue + (i * 360 / LED_RING_NUM)) % 360;
            led_ws2812_set_hsv(LED_RING_GPIO, i, current_hue, 100, 50, 0);
        }
        rainbow_hue = (rainbow_hue + 2) % 360;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/**
 * Bidirectional chase effect: LEDs light up from both ends and meet in the middle.
 */
void light_mode_bidirectional_chase()
{
    int bidir_position = 0;
    bool bidir_direction = true;
    while (g_light_info.mode == LIGHT_MODE_BIDIRECTIONAL_CHASE) {
        led_ws2812_set_rgb(LED_RING_GPIO, LED_RING_NUM, 0, 0, 0, 0);
        int left = bidir_position;
        int right = LED_RING_NUM - 1 - bidir_position;
        led_ws2812_set_rgb(LED_RING_GPIO, left, 255, 0, 0, 0);
        led_ws2812_set_rgb(LED_RING_GPIO, right, 0, 0, 255, 0);
        vTaskDelay(pdMS_TO_TICKS(100));

        if (bidir_direction) {
            bidir_position++;
            if (bidir_position >= LED_RING_NUM / 2) {
                bidir_position = LED_RING_NUM / 2 - 1;
                bidir_direction = false;
            }
        } else {
            bidir_position--;
            if (bidir_position < 0) {
                bidir_position = 0;
                bidir_direction = true;
            }
        }
    }
}

/**
 * Breathing effect: LEDs gradually fade in and out to simulate breathing.
 */
void light_mode_breathing()
{
    uint8_t breathing_brightness = 0;
    bool breathing_direction = true;
    while (g_light_info.mode == LIGHT_MODE_BREATHING) {
        for (int i = 0; i < LED_RING_NUM; i++) {
            led_ws2812_set_rgb(LED_RING_GPIO, i, breathing_brightness, breathing_brightness, breathing_brightness, 0);
        }

        if (breathing_direction) {
            breathing_brightness += 5;
            if (breathing_brightness >= 250) {
                breathing_brightness = 250;
                breathing_direction = false;
            }
        } else {
            breathing_brightness -= 5;
            if (breathing_brightness <= 5) {
                breathing_brightness = 5;
                breathing_direction = true;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

#define NOISE_BASELINE_MAX_COUNT        125                
#define DISPLAY_TOP_LEVEL               (LED_RING_NUM + 2)


int compare_uint32(const void *a, const void *b)
{
    return (*(uint32_t *)a - *(uint32_t *)b);
}

static uint32_t s_noise_baseline_count = 0;
void light_music_rhythm(int *audio_data, size_t audio_len)
{
    static uint32_t s_noise_baseline_buffer[NOISE_BASELINE_MAX_COUNT] = {0};

    uint32_t rawValue = 0;

    for (int i = 0; i < audio_len; i++) {
        rawValue += (abs(audio_data[i]) / audio_len);
    }

    s_noise_baseline_buffer[s_noise_baseline_count % NOISE_BASELINE_MAX_COUNT] = rawValue;
    s_noise_baseline_count++;

    if (s_noise_baseline_count == 1) {
        led_ws2812_blink_start(LED_RING_GPIO, LED_RING_NUM, 0, 255, 0, 1000);
        return;
    } else if (s_noise_baseline_count < NOISE_BASELINE_MAX_COUNT ) {
        return;
    } else if (s_noise_baseline_count == NOISE_BASELINE_MAX_COUNT) {
        ESP_LOGW(TAG, "Noise baseline collected");
        led_ws2812_blink_stop(LED_RING_GPIO);
    }

    uint32_t avg = 0;
    uint32_t min = -1;
    uint32_t max = 0;

    uint32_t *data = malloc(sizeof(uint32_t) * NOISE_BASELINE_MAX_COUNT);
    memcpy(data, s_noise_baseline_buffer, sizeof(uint32_t) * NOISE_BASELINE_MAX_COUNT);
    qsort(data, NOISE_BASELINE_MAX_COUNT, sizeof(uint32_t), compare_uint32);

    for (int i = 0; i < NOISE_BASELINE_MAX_COUNT * 19 / 20; i++) {
        avg += (data[i] / (NOISE_BASELINE_MAX_COUNT * 19 / 20));
        min = (data[i] < min) ? data[i] : min;
        max = (data[i] > max) ? data[i] : max;
    }

    free(data);
    for (int i = 0; i < 2; i++) {
        uint32_t index = (s_noise_baseline_count - i - 2) % NOISE_BASELINE_MAX_COUNT;
        rawValue += s_noise_baseline_buffer[index];
    }

    rawValue /= 3;

    float normalized = (float)(rawValue - min) / (max - min);
    int displayHeight = 0;

    float std = 0;

    for (int i = 0; i < NOISE_BASELINE_MAX_COUNT; i++) {
        std += (powf((s_noise_baseline_buffer[i] - avg)* normalized, 2) / NOISE_BASELINE_MAX_COUNT);
    }

    static uint32_t s_noise_threshold = 0;

    if (s_noise_baseline_count == NOISE_BASELINE_MAX_COUNT) {
        s_noise_threshold = avg * 1.1;
    }

    if (avg < s_noise_threshold) {
        displayHeight = 0;
    } else {
        displayHeight = DISPLAY_TOP_LEVEL * normalized > LED_RING_NUM ? LED_RING_NUM : DISPLAY_TOP_LEVEL * normalized;
    }

    // ESP_LOGW(TAG, "rawValue: %d, normalized: %f, avg: %d std: %f, s_noise_threshold: %d", rawValue, normalized, avg, std, s_noise_threshold);

   static uint16_t current_hue = 0;
   static uint8_t current_saturation = 0;
   current_saturation = (current_saturation + 1) % 100;

    for (int i = 0; i < LED_RING_NUM; i++) {
        if (i < displayHeight) {
            current_hue = (s_noise_baseline_count +  i * 360 / LED_RING_NUM / 3) % 360;
            led_ws2812_set_hsv(LED_RING_GPIO, i, current_hue, 100, 100, 0);
        } else {
            led_ws2812_set_rgb(LED_RING_GPIO, i, 0, 0, 0, 0);
        }
    }
}

#if 0
/**
 * Clock simulation effect: LEDs represent hour and minute hands on a clock.
 */
void light_mode_clock_simulation()
{
    while (g_light_info.mode == LIGHT_MODE_CLOCK_SIMULATION) {
        time_t now;
        struct tm timeinfo;
        time(&now);
        localtime_r(&now, &timeinfo);

        int hour = timeinfo.tm_hour % 12;
        int minute = timeinfo.tm_min;
        int second = timeinfo.tm_sec;

        gpio_num_t light_gpio[] = {
            LED_BAR_1_GPIO,
            LED_BAR_2_GPIO,
            LED_BAR_3_GPIO,
            LED_BAR_4_GPIO,
            LED_BAR_5_GPIO,
            LED_BAR_6_GPIO,
        };

        for (int i = 0; i < LED_BAR_NUM; i++) {
            if (hour % 2) {
                if (i == hour / 2 || i == hour / 2 + 1) {
                    led_pwm_set(light_gpio[i], 50, 500);
                } else {
                    led_pwm_set(light_gpio[i], 0, 500);
                }
            } else {
                if (i == hour / 2) {
                    led_pwm_set(light_gpio[i], 100, 500);
                } else {
                    led_pwm_set(light_gpio[i], 0, 500);
                }
            }
        }

        // ESP_LOGI(TAG, "hour: %d, minute: %d, second: %d", hour, minute, second);

        for (int i = 0; i < LED_RING_NUM; i++) {
            if (i == minute / 5) {
                uint8_t brightness = (minute % 5 * 60 + second) * 255 / 300;
                led_ws2812_set_rgb(LED_RING_GPIO, LED_RING_NUM - 1 - i, brightness, brightness, brightness, 0);
            } else {
                led_ws2812_set_rgb(LED_RING_GPIO, LED_RING_NUM - 1 - i, 0, 0, 0, 0);
            }
        }

        // uint8_t second_position = second / 5;
        // uint8_t second_hue = second * 6;
        uint8_t second_hue = 240;
        // led_ws2812_set_hsv(LED_RING_GPIO, LED_RING_NUM - 1 - second_position, second_hue, 100, 5, 0);
        led_ws2812_set_hsv(LED_INDICATOR_GPIO, LED_INDICATOR_NUM, second_hue, 100, 100, 500);

        vTaskDelay(500 / portTICK_PERIOD_MS);

        if (g_light_info.mode != LIGHT_MODE_CLOCK_SIMULATION) {
            continue;
        }

        // gpio_set_level(BEEP_GPIO, 0);
        led_ws2812_set_hsv(LED_INDICATOR_GPIO, LED_INDICATOR_NUM, second_hue, 100, 0, 500);

        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
}
#endif

/**
 * Rotating arrow effect: A rotating arrow of LEDs in different colors.
 */
void light_mode_rotating_arrow()
{
    uint8_t arrow_position = 0;
    while (g_light_info.mode == LIGHT_MODE_ROTATING_ARROW) {
        int arrow_head = arrow_position % LED_RING_NUM;
        int arrow_left = (arrow_position - 1 + LED_RING_NUM) % LED_RING_NUM;
        int arrow_right = (arrow_position + 1) % LED_RING_NUM;

        led_ws2812_set_rgb(LED_RING_GPIO, LED_RING_NUM, 0, 0, 0, 0);
        led_ws2812_set_rgb(LED_RING_GPIO, arrow_head, 255, 255, 0, 0);
        led_ws2812_set_rgb(LED_RING_GPIO, arrow_left, 255, 0, 0, 0);
        led_ws2812_set_rgb(LED_RING_GPIO, arrow_right, 255, 0, 0, 0);

        arrow_position = (arrow_position + 1) % LED_RING_NUM;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

/**
 * Ring wave effect: A wave of brightness moves around the LED ring.
 */
void light_mode_ring_wave()
{
    uint16_t ring_wave_position = 0;
    while (g_light_info.mode == LIGHT_MODE_RING_WAVE) {
        for (int i = 0; i < LED_RING_NUM; i++) {
            float angle = (i * 30 + ring_wave_position) * M_PI / 180;
            uint8_t brightness = (uint8_t)(127 + 127 * sinf(angle));
            led_ws2812_set_rgb(LED_RING_GPIO, i, brightness, 0, 255 - brightness, 0);
        }
        ring_wave_position = (ring_wave_position + 10) % 360;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/**
 * Breathing ring effect: The brightness of the entire LED ring "breathes" in and out.
 */
void light_mode_breathing_ring()
{
    uint8_t breathing_ring_shift = 0;
    while (g_light_info.mode == LIGHT_MODE_BREATHING_RING) {
        for (int i = 0; i < LED_RING_NUM; i++) {
            int index = (i + breathing_ring_shift) % LED_RING_NUM;
            uint8_t brightness = (uint8_t)(127 + 127 * sinf((i * 30) * M_PI / 180));
            led_ws2812_set_rgb(LED_RING_GPIO, index, brightness, brightness, brightness, 0);
        }
        breathing_ring_shift++;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

/**
 * Radar scan effect: A simulated radar scan with trailing lights.
 */
void light_mode_radar_scan()
{
    const int tail_length = 5;
    int meteor_head = 0;
    while (g_light_info.mode == LIGHT_MODE_RADAR_SCAN) {
        led_ws2812_set_rgb(LED_RING_GPIO, LED_RING_NUM, 0, 0, 0, 0);
        for (int i = 0; i < tail_length; i++) {
            int pos = (meteor_head - i + LED_RING_NUM) % LED_RING_NUM;
            uint8_t brightness = 255 - (255 / tail_length) * i;
            led_ws2812_set_rgb(LED_RING_GPIO, pos, brightness, brightness, brightness, 0);
        }
        meteor_head = (meteor_head + 1) % LED_RING_NUM;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

/**
 * Three light chase effect: Three lights chase each other around the LED ring.
 */
void light_mode_three_light_chase()
{
    const int total_lights = 3;
    const int interval = LED_RING_NUM / total_lights;
    int chase_position = 0;

    while (g_light_info.mode == LIGHT_MODE_THREE_LIGHT_CHASE) {
        led_ws2812_set_rgb(LED_RING_GPIO, LED_RING_NUM, 0, 0, 0, 0);
        for (int i = 0; i < total_lights; i++) {
            int pos = (chase_position + i * interval) % LED_RING_NUM;
            led_ws2812_set_rgb(LED_RING_GPIO, pos, 255, 255, 255, 0);
        }
        chase_position = (chase_position + 1) % LED_RING_NUM;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}


static void boot_animation()
{
#define FADE_SPEED 50
#define BOOT_ANIMATION_BRIGHTNESS 100
    gpio_num_t light_gpio[] = {
        LED_BAR_1_GPIO,
        LED_BAR_2_GPIO,
        LED_BAR_3_GPIO,
        LED_BAR_4_GPIO,
        LED_BAR_5_GPIO,
        LED_BAR_6_GPIO,
    };

    led_ws2812_blink_start(LED_INDICATOR_GPIO, LED_INDICATOR_NUM, BOOT_ANIMATION_BRIGHTNESS, BOOT_ANIMATION_BRIGHTNESS, BOOT_ANIMATION_BRIGHTNESS, 500);

    for (int i = LED_RING_NUM - 1; i >= 0; i--) {
        led_ws2812_set_hsv(LED_RING_GPIO, i, 360 / (LED_RING_NUM + 1) * i, 100, 100, 0);
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    for (int i = 0; i < sizeof(light_gpio) / sizeof(light_gpio[0]); i++) {
        led_pwm_set(light_gpio[i], 20, FADE_SPEED);
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    led_ws2812_blink_stop(LED_INDICATOR_GPIO);

    light_bar_set_on(g_light_info.bar_on);
    light_ring_set_on(false);
}


/**
 * @brief set the light mode
 */
esp_err_t light_set_mode(light_mode_t mode)
{
    g_light_info.mode = mode;

    // light_indicator_set_rgb(0, 0, 0);

    switch (mode) {
        case LIGHT_MODE_RING:
            light_bar_set_on(false);
            light_ring_set_on(true);
            break;
        case LIGHT_MODE_BAR:
            light_ring_set_on(false);
            light_bar_set_on(true);
            break;
        case LIGHT_MODE_RING_BAR:
            light_ring_set_on(true);
            light_bar_set_on(true);
            break;

        case LIGHT_MODE_NONE:
            break;

        case LIGHT_MODE_AUDIO_RESPONSIVE:
            s_noise_baseline_count = 0;
            ESP_LOGW(TAG, "Light mode: Audio Responsive");
            break;
        
        default: {
            if (mode < LIGHT_MODE_EFFECT || mode > LIGHT_MODE_THREE_LIGHT_CHASE) {
                ESP_LOGE(TAG, "Invalid light mode: %d", mode);
                return ESP_ERR_INVALID_ARG;
            }

            const char *mode_str[] = {
                "Rainbow Spin",
                "Bidirectional Chase",
                "Breathing",
                "Audio Responsive",
                "Rotating Arrow",
                "Ring Wave",
                "Breathing Ring",
                "Radar Scan",
                "Three Light Chase",
            };

            g_light_info.ring_on = true;

            ESP_LOGI(TAG, "Light mode: %s", mode_str[mode - LIGHT_MODE_EFFECT - 1]);
            break;
        }
    }

    g_light_info.mode = mode;
    storage_set("light_info", &g_light_info, sizeof(light_info_t));

    return ESP_OK;
}

esp_err_t light_get_mode(light_mode_t *mode)
{
    *mode = g_light_info.mode;

    return ESP_OK;
}

esp_err_t light_indicator_set_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    led_ws2812_set_rgb(LED_INDICATOR_GPIO, LED_INDICATOR_NUM, r, g, b, 0);
    return ESP_OK;
}

void light_indicator_set_rgb_cb(TimerHandle_t xTimer)
{
    led_ws2812_set_rgb(LED_INDICATOR_GPIO, LED_INDICATOR_NUM, 0, 0, 0, 0);
}

esp_err_t light_indicator_blink_rgb(uint8_t r, uint8_t g, uint8_t b, uint32_t duration_ms)
{
    led_ws2812_set_rgb(LED_INDICATOR_GPIO, LED_INDICATOR_NUM, r, g, b, 0);
    xTimerStart(xTimerCreate("light_indicator_blink", pdMS_TO_TICKS(duration_ms), pdFALSE, NULL, light_indicator_set_rgb_cb), 0);

    return ESP_OK;
}

void light_mode_task(void *arg)
{
    boot_animation();

    // light_bar_set_cwt(100, 50, 60 * 1000);
    // // light_ring_set_hsv(100, 0, );
    // light_set_mode(LIGHT_MODE_BREATHING_RING);
    // vTaskDelay(pdMS_TO_TICKS(100));
    // light_set_mode(LIGHT_MODE_AUDIO_RESPONSIVE);
    // ESP_LOGW(TAG, "Light mode: %d", g_light_info.mode);

    while (1) {
        if (g_light_info.mode <= LIGHT_MODE_EFFECT) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        switch (g_light_info.mode) {
            case LIGHT_MODE_RAINBOW_SPIN:
                light_mode_rainbow_spin();
                break;
            case LIGHT_MODE_BIDIRECTIONAL_CHASE:
                light_mode_bidirectional_chase();
                break;
            case LIGHT_MODE_BREATHING:
                light_mode_breathing();
                break;
            case LIGHT_MODE_AUDIO_RESPONSIVE:
                // light_mode_audio_responsive();
                vTaskDelay(pdMS_TO_TICKS(100));
                break;
            // case LIGHT_MODE_CLOCK_SIMULATION:
            //     light_mode_clock_simulation();
            //     break;
            case LIGHT_MODE_ROTATING_ARROW:
                light_mode_rotating_arrow();
                break;
            case LIGHT_MODE_RING_WAVE:
                light_mode_ring_wave();
                break;
            case LIGHT_MODE_BREATHING_RING:
                light_mode_breathing_ring();
                break;
            case LIGHT_MODE_RADAR_SCAN:
                light_mode_radar_scan();
                break;
            case LIGHT_MODE_THREE_LIGHT_CHASE:
                light_mode_three_light_chase();
                break;
            default:
                ESP_LOGE(TAG, "Invalid light mode: %d", g_light_info.mode);
                break;
        }
    }
    
    vTaskDelete(NULL);
}

/**
 * @brief initialize the light lowlevel module
 */
esp_err_t light_init(void)
{
    ESP_LOGI(TAG, "Dummy Light Driver Init.");

    storage_get("light_info", &g_light_info, sizeof(light_info_t));

    led_ws2812_config_t ws2812_config = LED_WS2812_CONFIG_DEFAULT();
    led_ws2812_init(&ws2812_config);
    led_ws2812_create(LED_INDICATOR_GPIO, LED_INDICATOR_NUM);
    led_ws2812_create(LED_RING_GPIO, LED_RING_NUM);

    led_ws2812_set_rgb(LED_INDICATOR_GPIO, LED_INDICATOR_NUM, 0, 0, 0, 0);
    led_ws2812_set_rgb(LED_RING_GPIO, LED_RING_NUM, 0, 0, 0, 0);

    gpio_num_t light_gpio[] = {
        LED_BAR_1_GPIO,
        LED_BAR_2_GPIO,
        LED_BAR_3_GPIO,
        LED_BAR_4_GPIO,
        LED_BAR_5_GPIO,
        LED_BAR_6_GPIO,
    };
    led_pwm_config_t pwm_config = LED_PWM_CONFIG_DEFAULT();
    pwm_config.max_channel = sizeof(light_gpio) / sizeof(light_gpio[0]);

    led_pwm_init(&pwm_config);
    for (int i = 0; i < sizeof(light_gpio) / sizeof(light_gpio[0]); i++) {
        led_pwm_create(light_gpio[i]);
        led_pwm_set(light_gpio[i], 0, 0);
    }

    xTaskCreate(light_mode_task, "light_mode", 4096, NULL, 10, NULL);

    return ESP_OK;
}

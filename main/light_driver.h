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

#pragma once

#include "esp_log.h"

#include "led_common.h"
#include "led_pwm.h"
#include "led_ws2812.h"

#ifdef __cplusplus
extern "C" {
#endif /**< _cplusplus */

typedef enum {
    LIGHT_MODE_NONE     = 0,             // No effect

    LIGHT_MODE_RING     = 1,             // Ring effect
    LIGHT_MODE_BAR      = 2,             // Bar effect
    LIGHT_MODE_RING_BAR = 3,             // Ring and bar effect

    LIGHT_MODE_EFFECT,                   // Effect mode starts here
    LIGHT_MODE_RAINBOW_SPIN,             // Rainbow spin effect
    LIGHT_MODE_BIDIRECTIONAL_CHASE,      // Bidirectional chase effect
    LIGHT_MODE_BREATHING,                // Breathing effect
    LIGHT_MODE_AUDIO_RESPONSIVE,         // Audio-responsive effect
    // LIGHT_MODE_CLOCK_SIMULATION,         // Clock simulation effect
    LIGHT_MODE_ROTATING_ARROW,           // Rotating arrow effect
    LIGHT_MODE_RING_WAVE,                // Ring wave effect
    LIGHT_MODE_BREATHING_RING,           // Breathing ring effect
    LIGHT_MODE_RADAR_SCAN,               // Radar scan effect
    LIGHT_MODE_THREE_LIGHT_CHASE,        // Three light chase effect
    LIGHT_MODE_MAX
} light_mode_t;

esp_err_t light_init(void);

esp_err_t light_ring_set_hue(uint16_t hue);
esp_err_t light_ring_set_saturation(uint8_t saturation);
esp_err_t light_ring_set_value(uint8_t value);
esp_err_t light_ring_set_hsv(uint16_t hue, uint8_t saturation, uint8_t value);
esp_err_t light_ring_set_on(bool on);
esp_err_t light_ring_get_on(bool *on);

esp_err_t light_ring_get_hue(uint16_t *hue);
esp_err_t light_ring_get_saturation(uint8_t *saturation);
esp_err_t light_ring_get_value(uint8_t *value);
esp_err_t light_ring_get_hsv(uint16_t *hue, uint8_t *saturation, uint8_t *value);
esp_err_t light_ring_blink_start(uint16_t hue, uint8_t saturation, uint8_t value, uint32_t period_ms);
esp_err_t light_ring_blink_stop(void);

esp_err_t light_bar_set_brightness(int8_t brightness);
esp_err_t light_bar_set_temperature(int8_t temperature);
esp_err_t light_bar_set_on(bool on);
esp_err_t light_bar_get_on(bool *on);

esp_err_t light_bar_get_brightness(uint8_t *brightness);
esp_err_t light_bar_get_temperature(uint8_t *temperature);
esp_err_t light_bar_set_cwt(int8_t brightness, int8_t temperature, uint32_t fade_ms);
esp_err_t light_bar_blink_start(int8_t brightness, int8_t temperature, uint32_t period_ms);
esp_err_t light_bar_blink_stop(void);

esp_err_t light_indicator_set_rgb(uint8_t red, uint8_t green, uint8_t blue);
esp_err_t light_indicator_blink_rgb(uint8_t red, uint8_t green, uint8_t blue, uint32_t duration_ms);

// esp_err_t light_bar_set_on(bool value);
esp_err_t light_set_mode(light_mode_t mode);
esp_err_t light_get_mode(light_mode_t *mode);

void light_music_rhythm(int *audio_data, size_t audio_len);


#ifdef __cplusplus
}
#endif /**< _cplusplus */

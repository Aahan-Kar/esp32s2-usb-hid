/*
 * SPDX-FileCopyrightText: 2022-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */

#include <stdlib.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "class/hid/hid_device.h"
#include "class/hid/hid.h"
#include "driver/gpio.h"

#define APP_BUTTON (GPIO_NUM_0) // Use BOOT signal by default
static const char *TAG = "example";

/************* TinyUSB descriptors ****************/

#define TUSB_DESC_TOTAL_LEN      (TUD_CONFIG_DESC_LEN + CFG_TUD_HID * TUD_HID_DESC_LEN)

/**
 * @brief HID report descriptor
 *
 * I am implementing a Keyboard Device to create a file on the User's desktop,
 */
const uint8_t hid_report_descriptor[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(HID_ITF_PROTOCOL_KEYBOARD))
};

/**
 * @brief String descriptor
 */
const char* hid_string_descriptor[5] = {
    // array of pointer to string descriptors
    (char[]){0x09, 0x04},  // 0: is supported language is English (0x0409)
    "Aahan Kar",             // 1: Manufacturer
    "Avtomat Kalashnikova",  // 2: Product
    "ESP32-001",             // 3: Serials, should use chip ID
    "Keyboard interface", // 4: HID
};

/**
 * @brief Configuration descriptor
 *
 * This is a simple configuration descriptor that defines 1 configuration and 1 HID interface
 */
static const uint8_t hid_configuration_descriptor[] = {
    // Configuration number, interface count, string index, total length, attribute, power in mA
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUSB_DESC_TOTAL_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),

    // Interface number, string index, boot protocol, report descriptor len, EP In address, size & polling interval
    TUD_HID_DESCRIPTOR(0, 4, false, sizeof(hid_report_descriptor), 0x81, 16, 10),
};

/********* TinyUSB HID callbacks ***************/

// Invoked when received GET HID REPORT DESCRIPTOR request
// Application return pointer to descriptor, whose contents must exist long enough for transfer to complete
uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance)
{
    // We use only one interface and one HID report descriptor, so we can ignore parameter 'instance'
    return hid_report_descriptor;
}

// Invoked when received GET_REPORT control request
// Application must fill buffer report's content and return its length.
// Return zero will cause the stack to STALL request
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t* buffer, uint16_t reqlen)
{
    (void) instance;
    (void) report_id;
    (void) report_type;
    (void) buffer;
    (void) reqlen;

    return 0;
}

// Invoked when received SET_REPORT control request or
// received data on OUT endpoint ( Report ID = 0, Type = 0 )
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const* buffer, uint16_t bufsize)
{
}

/********* Application ***************/

static void app_send_hid(void)
{

    typedef struct {
        uint8_t key;       
        uint8_t modifier;  
        uint32_t delay_ms;
    } hid_key_t;

    ESP_LOGI(TAG, "Sending Keyboard report");

    hid_key_t command_list[] = {
        // Win+R
        {HID_KEY_R, KEYBOARD_MODIFIER_LEFTGUI, 100},

        //cmd + ENTER
        {HID_KEY_C, 0, 10}, {HID_KEY_M, 0, 10}, {HID_KEY_D, 0, 10}, {HID_KEY_ENTER, 0, 500},

        //cd desktop + ENTER
        {HID_KEY_C, 0, 10}, {HID_KEY_D, 0, 10}, {HID_KEY_SPACE, 0, 10},
        {HID_KEY_D, 0, 10}, {HID_KEY_E, 0, 10}, {HID_KEY_S, 0, 10}, {HID_KEY_K, 0, 10}, 
        {HID_KEY_T, 0, 10}, {HID_KEY_O, 0, 10}, {HID_KEY_P, 0, 10}, {HID_KEY_ENTER, 0, 10},

        //echo lol
        {HID_KEY_E, 0, 10}, {HID_KEY_C, 0, 10}, {HID_KEY_H, 0, 10}, {HID_KEY_O, 0, 10},
        {HID_KEY_SPACE, 0, 10}, {HID_KEY_L, 0, 10}, {HID_KEY_O, 0, 10}, {HID_KEY_L, 0, 10}, {HID_KEY_SPACE, 0, 10},

        // > AK47.txt
        {HID_KEY_PERIOD, KEYBOARD_MODIFIER_LEFTSHIFT, 10}, 
        {HID_KEY_SPACE, 0, 10}, {HID_KEY_A, KEYBOARD_MODIFIER_LEFTSHIFT, 10}, {HID_KEY_K, KEYBOARD_MODIFIER_LEFTSHIFT, 10},
        {HID_KEY_4, 0, 10}, {HID_KEY_7, 0, 10}, {HID_KEY_PERIOD, 0, 10},
        {HID_KEY_T, 0, 10}, {HID_KEY_X, 0, 10}, {HID_KEY_T, 0, 10}, {HID_KEY_ENTER, 0, 10},

        // ALT-F4 out of terminal
        {HID_KEY_F4, KEYBOARD_MODIFIER_LEFTALT, 10}
    };

    for (size_t i = 0; i < sizeof(command_list)/sizeof(command_list[0]); i++) {
        uint8_t keycode[6] = {command_list[i].key}; 
        tud_hid_keyboard_report(HID_ITF_PROTOCOL_KEYBOARD, command_list[i].modifier, keycode);
        vTaskDelay(pdMS_TO_TICKS(command_list[i].delay_ms));  
        tud_hid_keyboard_report(HID_ITF_PROTOCOL_KEYBOARD, 0, NULL);
        vTaskDelay(pdMS_TO_TICKS(command_list[i].delay_ms));  
    }
}

void app_main(void)
{
    // Initialize button that will trigger HID reports
    const gpio_config_t boot_button_config = {
        .pin_bit_mask = BIT64(APP_BUTTON),
        .mode = GPIO_MODE_INPUT,
        .intr_type = GPIO_INTR_DISABLE,
        .pull_up_en = true,
        .pull_down_en = false,
    };
    ESP_ERROR_CHECK(gpio_config(&boot_button_config));


    ESP_LOGI(TAG, "USB initialization");
    tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();

    tusb_cfg.descriptor.device = NULL;
    tusb_cfg.descriptor.full_speed_config = hid_configuration_descriptor;
    tusb_cfg.descriptor.string = hid_string_descriptor;
    tusb_cfg.descriptor.string_count = sizeof(hid_string_descriptor) / sizeof(hid_string_descriptor[0]);
#if (TUD_OPT_HIGH_SPEED)
    tusb_cfg.descriptor.high_speed_config = hid_configuration_descriptor;
#endif // TUD_OPT_HIGH_SPEED

    ESP_ERROR_CHECK(tinyusb_driver_install(&tusb_cfg));
    ESP_LOGI(TAG, "USB initialization DONE");

    while (1) {
        if (tud_mounted()) {
            static bool send_hid_data = true;
            if (send_hid_data) {
                app_send_hid();
            }
            send_hid_data = !gpio_get_level(APP_BUTTON);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

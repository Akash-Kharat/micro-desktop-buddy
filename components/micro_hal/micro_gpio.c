#include "micro_gpio.h"

esp_err_t micro_gpio_config_output(gpio_num_t pin, int initial_level)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) {
        return err;
    }
    return gpio_set_level(pin, initial_level);
}

esp_err_t micro_gpio_config_input(gpio_num_t pin, bool pull_up, bool pull_down)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = pull_up ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = pull_down ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    return gpio_config(&cfg);
}

esp_err_t micro_gpio_set(gpio_num_t pin, int level)
{
    return gpio_set_level(pin, level);
}

int micro_gpio_get(gpio_num_t pin)
{
    return gpio_get_level(pin);
}

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr gpio_num_t LED_PIN = GPIO_NUM_8;
}

extern "C" void app_main() {
  gpio_reset_pin(LED_PIN);
  gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

  while (true) {
    gpio_set_level(LED_PIN, 0); // LED ON
    vTaskDelay(pdMS_TO_TICKS(500));

    gpio_set_level(LED_PIN, 1); // LED OFF
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

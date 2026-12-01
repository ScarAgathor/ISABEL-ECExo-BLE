#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "esp_err.h"
#include "freertos/task.h"
#include "uartlink.h"
#include <stdio.h>
#include "blelink.h"

static void rxTask(void*);
static void txTask(void*);

uart_config_t uart_config = {
    .baud_rate = 115200,
    .data_bits = UART_DATA_8_BITS,
    .parity = UART_PARITY_DISABLE,
    .stop_bits = UART_STOP_BITS_1,
    .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    .source_clk = UART_SCLK_DEFAULT,
};

void uartLinkInit(void) {
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_2, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_2, 17, 16, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install (UART_NUM_2, 1024, 0, 0, NULL, 0));

    xTaskCreate(rxTask, "rx", 4096, NULL, 5, NULL);
    xTaskCreate(txTask, "tx", 4096, NULL, 5, NULL);

    return;
}
 
static void rxTask(void *arg) {
    uint8_t buf[64];
    uint8_t expected = 0;
    int len = 0;
    while(1) {
        len = uart_read_bytes(UART_NUM_2, buf, 1, portMAX_DELAY);

        for (int i = 0; i < len; i++) {
            printf("rx: %u\n", buf[i]);
            if(buf[i] != expected) {
                printf("Missed expected: %u | received: %u \n", expected, buf[i]);
            }
            bleLinkNotify(&buf[i], 1);
            expected = buf[i] + 1;
        }
    }
}

static void txTask(void *arg) {
    uint8_t tx_count = 0;
    while(1) {
        uart_write_bytes(UART_NUM_2, &tx_count, 1);
        printf("Sent to STM: %u\n", tx_count);
        tx_count++;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
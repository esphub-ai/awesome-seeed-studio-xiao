// SPDX-License-Identifier: MIT
#include "fp_zw111.h"
#include "board_config.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "fp_zw111";

#define PID_ACK            0x07
#define CMD_GET_IMAGE      0x01
#define CMD_GEN_CHAR       0x02
#define CMD_SEARCH         0x04
#define CMD_REG_MODEL      0x05
#define CMD_STORE          0x06
#define CMD_DELETE         0x0C
#define CMD_EMPTY          0x0D
#define CMD_READ_SYS_PARA  0x0F
#define CMD_TEMPLATE_NUM   0x1D
#define CMD_READ_INDEX     0x1F
#define CMD_LED            0x3C

static bool s_uart_ready = false;
static bool s_online = false;
static uint16_t s_capacity = 100;

const char *fp_code_str(uint8_t code)
{
    switch (code) {
    case FP_OK:              return "ok";
    case FP_ERR_PACKET:      return "packet_error";
    case FP_NO_FINGER:       return "no_finger";
    case FP_ERR_IMAGE:       return "image_failed";
    case FP_ERR_TOO_DRY_WET: return "finger_dry_or_wet";
    case FP_ERR_TOO_MESSY:   return "image_messy";
    case FP_ERR_FEATURE:     return "too_few_features";
    case FP_NOT_MATCH:       return "not_match";
    case FP_NOT_FOUND:       return "not_found";
    case FP_ERR_MERGE:       return "merge_failed";
    case FP_ERR_ID_RANGE:    return "id_out_of_range";
    case FP_ERR_STORE:       return "store_failed";
    case FP_ERR_TIMEOUT:     return "timeout";
    case FP_ERR_BAD_REPLY:   return "bad_reply";
    case FP_ERR_CANCELLED:   return "cancelled";
    default:                 return "unknown";
    }
}

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

void fp_power_on_and_init(void)
{
    /* Release any RTC holds left from previous Deep Sleep. */
    rtc_gpio_hold_dis((gpio_num_t)PIN_FP_VCC_EN_N);
    rtc_gpio_deinit((gpio_num_t)PIN_FP_VCC_EN_N);
    rtc_gpio_deinit((gpio_num_t)PIN_FP_TOUCH);
    rtc_gpio_deinit((gpio_num_t)PIN_FP_TX);

    /* Configure TOUCH_OUT input with pull-down so floating pin never false-triggers. */
    gpio_config_t touch_cfg = {
        .pin_bit_mask = (1ULL << PIN_FP_TOUCH),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&touch_cfg);

    /* Optional bare-board V_Touch power on D3 (HIGH while awake). */
    gpio_config_t vtouch_cfg = {
        .pin_bit_mask = (1ULL << PIN_FP_TOUCH_PWR),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&vtouch_cfg);
    gpio_set_level((gpio_num_t)PIN_FP_TOUCH_PWR, 1);

    /* Enable AO3401A P-MOS (active LOW on D2 / GPIO3) to supply 3.3V to ZW111 VCC. */
    gpio_config_t pwr_cfg = {
        .pin_bit_mask = (1ULL << PIN_FP_VCC_EN_N),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&pwr_cfg);
    gpio_set_level((gpio_num_t)PIN_FP_VCC_EN_N, 0);

    /* Wait for ZW111 power-on boot (module emits 0x55 ready byte ~180-240ms after VCC rises). */
    vTaskDelay(pdMS_TO_TICKS(FP_BOOT_DELAY_MS));

    if (!s_uart_ready) {
        const uart_config_t uart_cfg = {
            .baud_rate = FP_UART_BAUD,
            .data_bits = UART_DATA_8_BITS,
            .parity = UART_PARITY_DISABLE,
            .stop_bits = UART_STOP_BITS_1,
            .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
            .source_clk = UART_SCLK_DEFAULT,
        };
        ESP_ERROR_CHECK(uart_driver_install(FP_UART_NUM, 512, 0, 0, NULL, 0));
        ESP_ERROR_CHECK(uart_param_config(FP_UART_NUM, &uart_cfg));
        ESP_ERROR_CHECK(uart_set_pin(FP_UART_NUM, PIN_FP_TX, PIN_FP_RX,
                                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
        s_uart_ready = true;
    }

    uart_flush_input(FP_UART_NUM);
    ESP_LOGI(TAG, "ZW111 powered ON and UART1 initialized (TX=GPIO%d, RX=GPIO%d, P-MOS=GPIO%d)",
             PIN_FP_TX, PIN_FP_RX, PIN_FP_VCC_EN_N);
}

void fp_power_off_for_sleep(void)
{
    if (s_uart_ready) {
        fp_led(FP_LED_OFF, FP_COLOR_NONE, 0);
        uart_driver_delete(FP_UART_NUM);
        s_uart_ready = false;
    }
    s_online = false;

    /* Prevent back-powering ZW111 through UART TX idle HIGH once VCC is cut! */
    gpio_config_t iso_cfg = {
        .pin_bit_mask = (1ULL << PIN_FP_TX) | (1ULL << PIN_FP_RX),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&iso_cfg);

    /* Turn OFF AO3401A P-MOS (drive Gate HIGH and latch with RTC hold during Deep Sleep). */
    rtc_gpio_init((gpio_num_t)PIN_FP_VCC_EN_N);
    rtc_gpio_set_direction((gpio_num_t)PIN_FP_VCC_EN_N, RTC_GPIO_MODE_OUTPUT_ONLY);
    rtc_gpio_set_level((gpio_num_t)PIN_FP_VCC_EN_N, 1);
    rtc_gpio_hold_en((gpio_num_t)PIN_FP_VCC_EN_N);
}

bool fp_touch_pin_high(void)
{
    return gpio_get_level((gpio_num_t)PIN_FP_TOUCH) != 0;
}

static bool read_byte_timeout(uint8_t *out, uint32_t deadline_ms)
{
    while (true) {
        uint32_t now = now_ms();
        if ((int32_t)(deadline_ms - now) <= 0) {
            return false;
        }
        uint32_t remain = deadline_ms - now;
        int n = uart_read_bytes(FP_UART_NUM, out, 1, pdMS_TO_TICKS(remain > 20 ? 20 : remain));
        if (n == 1) {
            return true;
        }
    }
}

static void drain_quiet(void)
{
    if (!s_uart_ready) {
        return;
    }
    uint32_t start = now_ms();
    uint32_t last_rx = start;
    uint8_t junk[32];
    while ((now_ms() - start) < 200) {
        int n = uart_read_bytes(FP_UART_NUM, junk, sizeof(junk), pdMS_TO_TICKS(5));
        if (n > 0) {
            last_rx = now_ms();
        } else if ((now_ms() - last_rx) >= 15) {
            return;
        }
    }
}

static bool read_packet(uint8_t *buf, uint16_t cap, uint16_t *out_len, uint32_t timeout_ms)
{
    uint32_t deadline = now_ms() + timeout_ms;
    uint8_t b = 0, prev = 0;
    while (true) {
        if (!read_byte_timeout(&b, deadline)) {
            return false;
        }
        if (prev == 0xEF && b == 0x01) {
            break;
        }
        prev = b;
    }

    uint8_t hdr[7];
    for (int i = 0; i < 7; i++) {
        if (!read_byte_timeout(&hdr[i], deadline)) {
            return false;
        }
    }

    uint8_t pid = hdr[4];
    uint16_t total = (uint16_t)((hdr[5] << 8) | hdr[6]);
    if (pid != PID_ACK || total < 3 || (uint16_t)(total - 2) > cap) {
        return false;
    }

    uint16_t sum = (uint16_t)(pid + hdr[5] + hdr[6]);
    uint16_t len = (uint16_t)(total - 2);
    for (uint16_t i = 0; i < len; i++) {
        if (!read_byte_timeout(&buf[i], deadline)) {
            return false;
        }
        sum = (uint16_t)(sum + buf[i]);
    }

    uint8_t c1 = 0, c2 = 0;
    if (!read_byte_timeout(&c1, deadline) || !read_byte_timeout(&c2, deadline)) {
        return false;
    }
    if ((uint16_t)((c1 << 8) | c2) != sum) {
        return false;
    }
    *out_len = len;
    return true;
}

static uint8_t fp_command(const uint8_t *payload, uint16_t len,
                          uint8_t *reply, uint16_t reply_cap, uint16_t *reply_len,
                          uint32_t timeout_ms, int expect_len)
{
    if (!s_uart_ready) {
        return FP_ERR_TIMEOUT;
    }
    drain_quiet();

    uint8_t frame[64];
    size_t frame_len = fp_ef01_build_cmd(payload, len, frame, sizeof(frame));
    if (frame_len == 0) {
        return FP_ERR_PACKET;
    }
    uart_write_bytes(FP_UART_NUM, (const char *)frame, frame_len);

    uint8_t buf[64];
    uint16_t got = 0;
    uint32_t start = now_ms();
    while (true) {
        uint32_t elapsed = now_ms() - start;
        if (elapsed >= timeout_ms || !read_packet(buf, sizeof(buf), &got, timeout_ms - elapsed)) {
            drain_quiet();
            return FP_ERR_TIMEOUT;
        }
        if (got < 1) {
            continue;
        }
        bool len_ok = (expect_len < 0) || (buf[0] != FP_OK) || ((uint16_t)(got - 1) == (uint16_t)expect_len);
        if (len_ok) {
            break;
        }
    }

    if (reply && reply_len) {
        uint16_t copy_n = (uint16_t)(got - 1);
        if (copy_n > reply_cap) {
            copy_n = reply_cap;
        }
        memcpy(reply, buf + 1, copy_n);
        *reply_len = copy_n;
    }
    return buf[0];
}

bool fp_probe(void)
{
    const uint8_t p[] = { CMD_READ_SYS_PARA };
    uint8_t r[16] = {0};
    uint16_t n = 0;
    s_online = (fp_command(p, sizeof(p), r, sizeof(r), &n, 1000, 16) == FP_OK);
    if (s_online && n >= 6) {
        uint16_t cap = (uint16_t)((r[4] << 8) | r[5]);
        if (cap > 0 && cap <= 1000) {
            s_capacity = cap;
        }
    }
    return s_online;
}

bool fp_is_online(void) { return s_online; }
uint16_t fp_capacity(void) { return s_capacity; }

uint8_t fp_get_image(void)
{
    const uint8_t p[] = { CMD_GET_IMAGE };
    return fp_command(p, sizeof(p), NULL, 0, NULL, 1000, 0);
}

uint8_t fp_gen_char(uint8_t buffer_id)
{
    const uint8_t p[] = { CMD_GEN_CHAR, buffer_id };
    return fp_command(p, sizeof(p), NULL, 0, NULL, 2000, 0);
}

uint8_t fp_search(uint8_t buffer_id, uint16_t *out_id, uint16_t *out_score)
{
    const uint8_t p[] = {
        CMD_SEARCH, buffer_id, 0x00, 0x00,
        (uint8_t)(s_capacity >> 8), (uint8_t)(s_capacity & 0xFF)
    };
    uint8_t r[4] = {0};
    uint16_t n = 0;
    uint8_t code = fp_command(p, sizeof(p), r, sizeof(r), &n, 3000, 4);
    if (code == FP_OK) {
        if (n < 4) {
            return FP_ERR_BAD_REPLY;
        }
        if (out_id) {
            *out_id = (uint16_t)((r[0] << 8) | r[1]);
        }
        if (out_score) {
            *out_score = (uint16_t)((r[2] << 8) | r[3]);
        }
    }
    return code;
}

uint8_t fp_reg_model(void)
{
    const uint8_t p[] = { CMD_REG_MODEL };
    return fp_command(p, sizeof(p), NULL, 0, NULL, 3000, 0);
}

uint8_t fp_store(uint8_t buffer_id, uint16_t id)
{
    const uint8_t p[] = { CMD_STORE, buffer_id, (uint8_t)(id >> 8), (uint8_t)(id & 0xFF) };
    return fp_command(p, sizeof(p), NULL, 0, NULL, 2000, 0);
}

uint8_t fp_delete(uint16_t id)
{
    const uint8_t p[] = { CMD_DELETE, (uint8_t)(id >> 8), (uint8_t)(id & 0xFF), 0x00, 0x01 };
    return fp_command(p, sizeof(p), NULL, 0, NULL, 1000, 0);
}

uint8_t fp_clear_all(void)
{
    const uint8_t p[] = { CMD_EMPTY };
    return fp_command(p, sizeof(p), NULL, 0, NULL, 3000, 0);
}

bool fp_read_index(uint8_t page, uint8_t bitmap[32])
{
    const uint8_t p[] = { CMD_READ_INDEX, page };
    for (int attempt = 0; attempt < 2; attempt++) {
        uint16_t n = 0;
        if (fp_command(p, sizeof(p), bitmap, 32, &n, 1000, 32) == FP_OK && n == 32) {
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return false;
}

int fp_first_free_id(void)
{
    uint8_t bm[32];
    uint16_t cap = s_capacity > FTYPE_MAX_FINGERS ? FTYPE_MAX_FINGERS : s_capacity;
    for (uint16_t page = 0; page * 256 < cap; page++) {
        if (!fp_read_index((uint8_t)page, bm)) {
            return -1;
        }
        for (uint16_t bit = 0; bit < 256; bit++) {
            uint16_t id = (uint16_t)(page * 256 + bit);
            if (id >= cap) {
                return -1;
            }
            if ((bm[bit / 8] & (1U << (bit % 8))) == 0) {
                return (int)id;
            }
        }
    }
    return -1;
}

int fp_template_count(void)
{
    const uint8_t p[] = { CMD_TEMPLATE_NUM };
    uint8_t r[2] = {0};
    for (int attempt = 0; attempt < 2; attempt++) {
        uint16_t n = 0;
        if (fp_command(p, sizeof(p), r, sizeof(r), &n, 1000, 2) == FP_OK && n == 2) {
            return (int)((r[0] << 8) | r[1]);
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return -1;
}

void fp_led(fp_led_mode_t mode, fp_led_color_t color, uint8_t cycles)
{
    if (!s_online) {
        return;
    }
    const uint8_t p[] = { CMD_LED, (uint8_t)mode, (uint8_t)color, (uint8_t)color, cycles };
    (void)fp_command(p, sizeof(p), NULL, 0, NULL, 1500, 0);
}

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "esp_http_server.h"
#include "config_nvs.h"
#include "http_server.h"
#include "wifi.h"

static httpd_uri_t routes[8];
static size_t route_count;
static unsigned saves;
static lgw_nvs_cfg_t settings = {
    .lns_address = "eu1.cloud.thethings.network",
    .lns_port = 1700,
    .chan_freq_hz = 868100000,
    .chan_datarate_1 = 7,
    .chan_bandwidth_khz = 125,
    .sntp_address = "pool.ntp.org",
};

void httpd_uri_match_wildcard(void) {}
void vTaskDelay(int ticks) { (void) ticks; }
void esp_restart(void) { abort(); }

esp_err_t httpd_start(httpd_handle_t *server, const httpd_config_t *config)
{
    assert(config->server_port == 8000);
    *server = routes;
    return ESP_OK;
}

esp_err_t httpd_register_uri_handler(httpd_handle_t server, const httpd_uri_t *route)
{
    assert(server == routes && route_count < sizeof(routes) / sizeof(routes[0]));
    routes[route_count++] = *route;
    return ESP_OK;
}

int httpd_req_recv(httpd_req_t *req, char *buf, size_t length)
{
    assert(length == (size_t) req->content_len);
    memcpy(buf, req->body, length);
    return (int) length;
}

esp_err_t httpd_resp_send(httpd_req_t *req, const char *body, size_t length)
{
    return length == 0 || fwrite(body, 1, length, req->output) == length ? ESP_OK : ESP_FAIL;
}

esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *body)
{
    return httpd_resp_send(req, body, body ? strlen(body) : 0);
}

esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type)
{
    (void) req;
    (void) type;
    return ESP_OK;
}

esp_err_t httpd_resp_set_status(httpd_req_t *req, const char *status)
{
    req->status = atoi(status);
    return ESP_OK;
}

esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *name, const char *value)
{
    (void) req;
    assert(strcmp(name, "Location") == 0 && strcmp(value, "/") == 0);
    return ESP_OK;
}

esp_err_t httpd_resp_send_err(httpd_req_t *req, int code, const char *message)
{
    req->status = code;
    fprintf(stderr, "%s\n", message);
    return ESP_OK;
}

int wifi_get_mac_address(uint8_t mac[6])
{
    const uint8_t simulated_mac[] = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
    memcpy(mac, simulated_mac, sizeof(simulated_mac));
    return 0;
}

esp_err_t lgw_nvs_get_config(const lgw_nvs_cfg_t **config)
{
    *config = &settings;
    return ESP_OK;
}

esp_err_t lgw_nvs_set_config(const lgw_nvs_cfg_t *config)
{
    settings = *config;
    return ESP_OK;
}

esp_err_t lgw_nvs_save_config(void)
{
    saves++;
    return ESP_OK;
}

static void request(int method, const char *path, const char *body, FILE *output, int expected_status)
{
    for (size_t i = 0; i < route_count; i++) {
        const httpd_uri_t *route = &routes[i];
        if (route->method == method && strcmp(route->uri, path) == 0) {
            httpd_req_t req = {
                .uri = path,
                .body = body,
                .content_len = body ? (int) strlen(body) : 0,
                .user_ctx = route->user_ctx,
                .output = output,
                .status = 200,
            };
            assert(route->handler(&req) == ESP_OK && req.status == expected_status);
            fprintf(stderr, "%s -> %d\n", path, req.status);
            return;
        }
    }
    abort();
}

int main(void)
{
    http_server_init();
    assert(route_count == 7);
    request(HTTP_GET, "/", NULL, stdout, 200);
    FILE *responses = tmpfile();
    assert(responses != NULL);
    request(HTTP_GET, "/api/v1/get_info", NULL, responses, 200);
    request(HTTP_POST, "/api/v1/set_config", "{\"lns_addr\":\"lns.example.test\"}", responses, 200);
    assert(saves == 1 && strcmp(settings.lns_address, "lns.example.test") == 0);
    request(HTTP_POST, "/submit", "chan_freq=868.300000&lns_addr=lns.example.test&submit=configure", responses, 302);
    assert(saves == 2 && settings.chan_freq_hz == 868300000);
    request(HTTP_GET, "/api/v1/get_config", NULL, responses, 200);
    rewind(responses);
    char response[1024] = {0};
    assert(fread(response, 1, sizeof(response) - 1, responses) > 0);
    assert(strstr(response, "\"radio_type\":\"SX1262\"") != NULL);
    assert(strstr(response, "lns.example.test") != NULL);
    fclose(responses);
    fprintf(stderr, "PASS: upstream configuration UI and read/write handlers\n");
    return 0;
}

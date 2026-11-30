#pragma once
#include <stddef.h>
#include <stdio.h>

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
#define HTTPD_400_BAD_REQUEST 400
#define HTTPD_500_INTERNAL_SERVER_ERROR 500
#define portTICK_PERIOD_MS 1
void vTaskDelay(int ticks);
void esp_restart(void);

typedef void *httpd_handle_t;
typedef struct {
    const char *uri;
    int content_len;
    void *user_ctx;
    const char *body;
    FILE *output;
    int status;
} httpd_req_t;
typedef struct {
    const char *uri;
    int method;
    esp_err_t (*handler)(httpd_req_t *);
    void *user_ctx;
} httpd_uri_t;
typedef struct {
    int server_port;
    void (*uri_match_fn)(void);
} httpd_config_t;

#define HTTP_GET 0
#define HTTP_POST 1
#define HTTPD_DEFAULT_CONFIG() ((httpd_config_t){0})

void httpd_uri_match_wildcard(void);
esp_err_t httpd_start(httpd_handle_t *server, const httpd_config_t *config);
esp_err_t httpd_register_uri_handler(httpd_handle_t server, const httpd_uri_t *route);
int httpd_req_recv(httpd_req_t *req, char *buf, size_t length);
esp_err_t httpd_resp_send(httpd_req_t *req, const char *body, size_t length);
esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *body);
#define httpd_resp_sendstr_chunk httpd_resp_sendstr
esp_err_t httpd_resp_send_err(httpd_req_t *req, int code, const char *message);
esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type);
esp_err_t httpd_resp_set_status(httpd_req_t *req, const char *status);
esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *name, const char *value);

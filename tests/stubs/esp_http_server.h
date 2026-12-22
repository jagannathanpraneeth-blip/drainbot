#pragma once
#include <stddef.h>
#include <sys/types.h>
typedef int esp_err_t;
#define ESP_OK 0
#define HTTPD_RESP_USE_STRLEN -1
typedef void* httpd_handle_t;
typedef enum { HTTP_GET = 1 } httpd_method_t;
typedef struct httpd_req { void* aux; } httpd_req_t;
typedef struct { const char* uri; httpd_method_t method; esp_err_t (*handler)(httpd_req_t*); void* user_ctx; } httpd_uri_t;
typedef struct { size_t stack_size; bool lru_purge_enable; } httpd_config_t;
#define HTTPD_DEFAULT_CONFIG() { 4096, false }
esp_err_t httpd_start(httpd_handle_t*, const httpd_config_t*);
esp_err_t httpd_register_uri_handler(httpd_handle_t, const httpd_uri_t*);
esp_err_t httpd_req_get_url_query_str(httpd_req_t*, char*, size_t);
esp_err_t httpd_resp_set_type(httpd_req_t*, const char*);
esp_err_t httpd_resp_set_hdr(httpd_req_t*, const char*, const char*);
esp_err_t httpd_resp_send(httpd_req_t*, const char*, ssize_t);

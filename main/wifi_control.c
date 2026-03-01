#include "wifi_control.h"

#include <stdio.h>
#include <string.h>
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

static const char *TAG = "wifi_control";

static wifi_control_write_inputs_cb_t s_write_inputs_cb = NULL;
static wifi_control_read_outputs_cb_t s_read_outputs_cb = NULL;

static const char *INDEX_HTML =
    "<!doctype html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>LED Control</title>"
    "<style>"
    "*{box-sizing:border-box}"
    "body{margin:0;min-height:100vh;display:grid;place-items:center;font-family:Inter,Segoe UI,Arial,sans-serif;background:#111827;color:#f3f4f6}"
    ".card{width:min(92vw,420px);padding:24px;border-radius:16px;background:#1f2937;box-shadow:0 10px 30px rgba(0,0,0,.35)}"
    "h1{margin:0 0 6px;font-size:1.25rem}"
    "p{margin:0 0 18px;color:#9ca3af}"
    "#ledBtn{width:100%;padding:18px 16px;border:none;border-radius:12px;font-weight:700;font-size:1rem;cursor:pointer;transition:.2s;background:#6b7280;color:#fff}"
    "#ledBtn.on{background:#dc2626}"
    "#state{margin-top:14px;text-align:center;font-size:.95rem;color:#d1d5db}"
    "</style></head><body>"
    "<div class='card'><h1>Pilotage LED</h1><p>État en temps réel (500 ms)</p>"
    "<button id='ledBtn' onclick='toggleLed()'>LED OFF</button>"
    "<div id='state'>Synchronisation...</div></div>"
    "<script>"
    "const btn=document.getElementById('ledBtn');"
    "const state=document.getElementById('state');"
    "function paint(on){btn.classList.toggle('on',on);btn.textContent=on?'LED ON':'LED OFF';state.textContent=on?'LED active':'LED inactive';}"
    "async function toggleLed(){"
    "  try{await fetch('/api/led',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({cmd:'toggle'})});}"
    "  catch(e){state.textContent='Erreur envoi commande';}"
    "}"
    "async function refresh(){"
    "  try{const r=await fetch('/api/status');const j=await r.json();"
    "      paint(!!j.led);}"
    "  catch(e){state.textContent='Carte hors ligne';}"
    "}"
    "setInterval(refresh,500);refresh();"
    "</script></body></html>";

static esp_err_t root_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t status_get_handler(httpd_req_t *req)
{
    char payload[48];
    bool led_on = false;
    if (s_read_outputs_cb != NULL) {
        control_outputs_t outputs = {0};
        if (s_read_outputs_cb(&outputs) == ESP_OK) {
            led_on = outputs.led_on;
        }
    }

    snprintf(payload, sizeof(payload), "{\"led\":%s}", led_on ? "true" : "false");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, payload, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t led_post_handler(httpd_req_t *req)
{
    char content[96] = {0};
    int total = req->content_len;
    int received = 0;

    if (total <= 0 || total >= (int)sizeof(content)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid payload");
    }

    while (received < total) {
        int ret = httpd_req_recv(req, content + received, total - received);
        if (ret <= 0) {
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Read error");
        }
        received += ret;
    }
    content[received] = '\0';

    if (s_write_inputs_cb == NULL) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Callback missing");
    }

    esp_err_t err;
    if (strstr(content, "\"toggle\"") != NULL) {
        control_inputs_t patch = {.web_toggle_request = true};
        err = s_write_inputs_cb(&patch, CONTROL_INPUT_FIELD_WEB_TOGGLE_REQUEST);
    } else {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Only toggle is allowed");
    }

    if (err != ESP_OK) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Command failed");
    }

    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, "{\"ok\":true}", HTTPD_RESP_USE_STRLEN);
}

static esp_err_t start_http_server(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.uri_match_fn = httpd_uri_match_wildcard;

    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(err));
        return err;
    }

    const httpd_uri_t root_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = root_get_handler,
        .user_ctx = NULL,
    };

    const httpd_uri_t status_uri = {
        .uri = "/api/status",
        .method = HTTP_GET,
        .handler = status_get_handler,
        .user_ctx = NULL,
    };

    const httpd_uri_t led_uri = {
        .uri = "/api/led",
        .method = HTTP_POST,
        .handler = led_post_handler,
        .user_ctx = NULL,
    };

    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &root_uri));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &status_uri));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &led_uri));

    return ESP_OK;
}

esp_err_t wifi_control_start(const wifi_control_config_t *config)
{
    if (config == NULL || config->ssid == NULL || config->write_inputs == NULL || config->read_outputs == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    s_write_inputs_cb = config->write_inputs;
    s_read_outputs_cb = config->read_outputs;

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t wifi_init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_cfg));

    wifi_config_t wifi_config = {0};
    snprintf((char *)wifi_config.ap.ssid, sizeof(wifi_config.ap.ssid), "%s", config->ssid);
    wifi_config.ap.ssid_len = strlen(config->ssid);
    wifi_config.ap.channel = config->channel;
    wifi_config.ap.max_connection = config->max_connection;

    if (config->password != NULL && strlen(config->password) >= 8) {
        snprintf((char *)wifi_config.ap.password, sizeof(wifi_config.ap.password), "%s", config->password);
        wifi_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    } else {
        wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "WiFi AP started: SSID=%s channel=%u", config->ssid, config->channel);

    return start_http_server();
}
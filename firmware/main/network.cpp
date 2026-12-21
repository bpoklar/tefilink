#include "network.h"
#include "config_select.h"
#include "controls.h"
#include "frames.h"
#include "form.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_websocket_client.h"
#include "esp_crt_bundle.h"
#include "esp_sntp.h"
#include "esp_log.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include <atomic>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <string>

// Call state belongs to the main task. The callbacks only publish flags or enqueue data.
static std::atomic<bool> ip(false), lost(false);
static bool setup = false, testing = false, hasSaved = false;
static uint32_t setupAt = 0, testAt = 0, retryAt = 0;
static wifi_config_t saved = {}, candidate = {};
static esp_websocket_client_handle_t ws = nullptr;
static httpd_handle_t http = nullptr;
static nvs_handle_t nvs;
static QueueHandle_t inbox, submission;
static FrameAssembler assembly;
static char headers[256];
static constexpr char TAG[] = "network";
static const char PAGE[] = R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Tefi Phone setup</title>
<style>body{font:18px system-ui;max-width:24rem;margin:2rem auto;padding:0 1rem}
input,button{box-sizing:border-box;width:100%;font:inherit;padding:.6rem;margin:.4rem 0 1rem}</style>
<h1>Tefi Phone setup</h1><p>Enter your 2.4 GHz Wi-Fi details. Stay on this setup network while the phone connects.</p>
<form method="post" action="/save">
<label>Wi-Fi name<input name="ssid" required maxlength="32" autocapitalize="off" spellcheck="false"></label>
<label>Wi-Fi password<input name="password" type="password" maxlength="63"></label>
<button>Connect</button></form></html>)HTML";

// HTTPD may report IPv4 clients as IPv4-mapped IPv6 on a dual-stack socket.
// Check the local endpoint for both the form and credential submission.
static bool fromSetupAP(httpd_req_t* request) {
    sockaddr_storage local = {};
    socklen_t len = sizeof(local);
    if (getsockname(httpd_req_to_sockfd(request), reinterpret_cast<sockaddr*>(&local), &len)) {
        return false;
    }
    const auto ap = inet_addr("192.168.4.1");
    if (local.ss_family == AF_INET) {
        return reinterpret_cast<sockaddr_in*>(&local)->sin_addr.s_addr == ap;
    }
#if CONFIG_LWIP_IPV6
    if (local.ss_family == AF_INET6) {
        const auto& addr = reinterpret_cast<sockaddr_in6*>(&local)->sin6_addr;
        static constexpr uint8_t prefix[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
        return memcmp(&addr, prefix, sizeof(prefix)) == 0 && memcmp(&addr.s6_addr[12], &ap, 4) == 0;
    }
#endif
    return false;
}

static esp_err_t root(httpd_req_t* r) {
    if (!fromSetupAP(r)) return httpd_resp_send_err(r, HTTPD_403_FORBIDDEN, "Use setup Wi-Fi");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_send(r, PAGE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t save(httpd_req_t* r) {
    if (!fromSetupAP(r)) return httpd_resp_send_err(r, HTTPD_403_FORBIDDEN, "Use setup Wi-Fi");
    if (!r->content_len || r->content_len > 512) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Invalid form length");
    }
    std::string body(r->content_len, '\0');
    for (size_t off = 0; off < body.size();) {
        const int got = httpd_req_recv(r, body.data() + off, body.size() - off);
        if (got <= 0) return ESP_FAIL;
        off += got;
    }
    std::string ssid, password;
    if (!field(body, "ssid", ssid) || !field(body, "password", password) ||
        ssid.empty() || ssid.size() > 32 || password.size() > 63 ||
        (!password.empty() && password.size() < 8)) {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Check Wi-Fi name and password length");
    }
    wifi_config_t cfg = {};
    memcpy(cfg.sta.ssid, ssid.data(), ssid.size());
    memcpy(cfg.sta.password, password.data(), password.size());
    cfg.sta.threshold.authmode = password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    if (xQueueOverwrite(submission, &cfg) != pdPASS) return ESP_FAIL;
    return httpd_resp_sendstr(r, "Testing Wi-Fi. Setup closes on success. If still connected after 20 seconds, go back and retry.");
}

static void wifiEvent(void*, esp_event_base_t base, int32_t id, void*) {
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) ip = true;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) ip = false;
}

static void wsEvent(void*, esp_event_base_t, int32_t id, void* arg) {
    if (id == WEBSOCKET_EVENT_DISCONNECTED || id == WEBSOCKET_EVENT_ERROR ||
        id == WEBSOCKET_EVENT_CLOSED || id == WEBSOCKET_EVENT_FINISH) {
        lost = true;
        return;
    }
    if (id != WEBSOCKET_EVENT_DATA || lost) return;
    const auto* e = static_cast<esp_websocket_event_data_t*>(arg);
    if (e->op_code == 8) lost = true;
    if (e->op_code >= 8) return; // Library handles ping/pong, including between fragments.
    const auto result = assembly.append(e->op_code, e->fin, e->payload_len,
                                        e->payload_offset, e->data_len, e->data_ptr);
    if (result == FrameAssembler::Result::Invalid) {
        lost = true;
    } else if (result == FrameAssembler::Result::Complete) {
        // Dropping audio is tolerable. Losing a control event requires a new session.
        if (xQueueSend(inbox, &assembly.message, 0) != pdPASS && assembly.message.opcode == 1) {
            lost = true;
        }
    }
}

// Stop the client only from the main task. Mute before potentially blocking cleanup.
void networkReconnect() {
    onSocketLost();
    if (ws) {
        esp_websocket_client_stop(ws);
        esp_websocket_client_destroy(ws);
        ws = nullptr;
    }
    assembly.reset();
    xQueueReset(inbox);
    lost = false;
    retryAt = nowMs();
}

static bool connectStation(wifi_config_t& config) {
    return esp_wifi_set_config(WIFI_IF_STA, &config) == ESP_OK && esp_wifi_connect() == ESP_OK;
}

static void connectSaved() {
    ip = false;
    esp_wifi_disconnect();
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    if (hasSaved && !connectStation(saved)) ESP_LOGW(TAG, "Wi-Fi connection failed, retrying");
    retryAt = nowMs();
}

void networkBegin(bool erase) {
    inbox = xQueueCreate(12, sizeof(Frame));
    submission = xQueueCreate(1, sizeof(wifi_config_t));
    if (!inbox || !submission) ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(nvs_open("tefi", NVS_READWRITE, &nvs));
    if (erase) {
        esp_err_t err = nvs_erase_key(nvs, "wifi");
        if (err != ESP_ERR_NVS_NOT_FOUND) ESP_ERROR_CHECK(err);
        ESP_ERROR_CHECK(nvs_commit(nvs));
    }
    size_t len = sizeof(saved);
    hasSaved = nvs_get_blob(nvs, "wifi", &saved, &len) == ESP_OK && len == sizeof(saved);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t c = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&c));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifiEvent, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifiEvent, nullptr));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    if (hasSaved) connectSaved();
    else startSetup();
}

void startSetup() {
    if (setup) return;
    networkReconnect();
    esp_wifi_disconnect();
    ip = false;
    testing = false;
    wifi_config_t ap = {};
    snprintf(reinterpret_cast<char*>(ap.ap.ssid), sizeof(ap.ap.ssid), "Tefi-Setup-%s", DEVICE_ID);
    memcpy(ap.ap.password, SETUP_PASSWORD, strlen(SETUP_PASSWORD));
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.max_connection = 1;
    ap.ap.channel = 1;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    httpd_config_t h = HTTPD_DEFAULT_CONFIG();
    ESP_ERROR_CHECK(httpd_start(&http, &h));
    httpd_uri_t u = {};
    u.uri = "/";
    u.method = HTTP_GET;
    u.handler = root;
    ESP_ERROR_CHECK(httpd_register_uri_handler(http, &u));
    u.uri = "/save";
    u.method = HTTP_POST;
    u.handler = save;
    ESP_ERROR_CHECK(httpd_register_uri_handler(http, &u));
    setup = true;
    setupAt = nowMs();
}

void stopSetup() {
    if (http) {
        httpd_stop(http);
        http = nullptr;
    }
    xQueueReset(submission);
    setup = testing = false;
    connectSaved();
}

static void setupTick(uint32_t now) {
    if (xQueueReceive(submission, &candidate, 0) == pdPASS) {
        esp_wifi_disconnect();
        ip = false;
        testing = connectStation(candidate);
        testAt = now;
    }
    // A replacement is saved only after association, DHCP and matching SSID.
    if (testing && ip) {
        wifi_ap_record_t a = {};
        if (esp_wifi_sta_get_ap_info(&a) == ESP_OK &&
            strncmp(reinterpret_cast<char*>(a.ssid), reinterpret_cast<char*>(candidate.sta.ssid), 32) == 0) {
            if (nvs_set_blob(nvs, "wifi", &candidate, sizeof(candidate)) == ESP_OK &&
                nvs_commit(nvs) == ESP_OK) {
                saved = candidate;
                hasSaved = true;
                stopSetup();
                return;
            }
            ESP_LOGE(TAG, "Could not store Wi-Fi settings");
            testing = false;
        }
    }
    if (testing && now - testAt > 20000) {
        testing = false;
        esp_wifi_disconnect();
        ip = false;
    }
    if (now - setupAt > 300000) stopSetup();
}

bool inSetup() { return setup; }
bool wifiOnline() { return ip; }
bool socketOnline() { return !lost && ip && ws && esp_websocket_client_is_connected(ws); }

void networkStop() {
    networkReconnect();
    if (http) {
        httpd_stop(http);
        http = nullptr;
    }
    esp_wifi_stop();
}

bool sendText(const char* text) {
    const int len = static_cast<int>(strlen(text));
    return socketOnline() && esp_websocket_client_send_text(ws, text, len, pdMS_TO_TICKS(100)) == len;
}

bool sendBinary(const uint8_t* data, size_t len) {
    if (!socketOnline()) return false;
    const int size = static_cast<int>(len);
    return esp_websocket_client_send_bin(ws, reinterpret_cast<const char*>(data), size, pdMS_TO_TICKS(5)) == size;
}

static void startSocket(uint32_t now) {
    const bool secure = strncmp(SERVER_URI, "wss://", 6) == 0;
    if (!secure && (!ALLOW_INSECURE_WS || strncmp(SERVER_URI, "ws://", 5) != 0)) return;
    if (secure && time(nullptr) < 1700000000) {
        if (!esp_sntp_enabled()) {
            esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
            esp_sntp_setservername(0, "pool.ntp.org");
            esp_sntp_init();
        }
        return;
    }
    snprintf(headers, sizeof(headers), "Authorization: Bearer %s\r\nX-Device-ID: %s\r\n", DEVICE_TOKEN, DEVICE_ID);
    esp_websocket_client_config_t c = {};
    c.uri = SERVER_URI;
    c.headers = headers;
    if (secure) c.crt_bundle_attach = esp_crt_bundle_attach;
    c.buffer_size = 2048;
    c.disable_auto_reconnect = true;
    c.network_timeout_ms = 3000;
    retryAt = now;
    ws = esp_websocket_client_init(&c);
    if (!ws) return;
    if (esp_websocket_register_events(ws, WEBSOCKET_EVENT_ANY, wsEvent, nullptr) != ESP_OK ||
        esp_websocket_client_start(ws) != ESP_OK) {
        networkReconnect();
    }
}

void networkTick() {
    const auto now = nowMs();
    if (setup) return setupTick(now);
    if (!ip) {
        if (ws) networkReconnect();
        else if (hasSaved && now - retryAt > 15000) connectSaved();
        return;
    }
    if (lost) return networkReconnect();
    if (!ws && now - retryAt >= 3000) startSocket(now);

    // Keep an entire frame off the main task stack and bound work per iteration.
    static Frame frame;
    for (int i = 0; i < 8 && !lost && xQueueReceive(inbox, &frame, 0) == pdPASS; ++i) {
        onSocketMessage(frame.opcode, frame.data, frame.len);
    }
    if (lost) networkReconnect();
}

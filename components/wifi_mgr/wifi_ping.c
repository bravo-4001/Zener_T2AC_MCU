#include "wifi_ping.h"
#include <stdbool.h>
#include <string.h>
#include <sys/socket.h>
#include <netdb.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_err.h"

// ESP-IDF ping API
#include "ping/ping_sock.h"   // IDF v5.x compatible

static const char *TAG = "wifi_ping";

typedef struct {
    int success_count;
    SemaphoreHandle_t done_sem;
} ping_ctx_t;

static void on_ping_success(esp_ping_handle_t hdl, void *args)
{
    (void)hdl;
    ping_ctx_t *ctx = (ping_ctx_t*)args;
    ctx->success_count++;
}

static void on_ping_timeout(esp_ping_handle_t hdl, void *args)
{
    (void)hdl; (void)args;
}

static void on_ping_end(esp_ping_handle_t hdl, void *args)
{
    (void)hdl;
    ping_ctx_t *ctx = (ping_ctx_t*)args;
    if (ctx->done_sem) xSemaphoreGive(ctx->done_sem);
}

bool wifi_ping_google_com(int tries, int per_try_timeout_ms)
{
    // 1) Resolve "google.com" (also proves DNS is OK)
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_family = AF_INET;   // IPv4
    int rc = getaddrinfo("google.com", NULL, &hints, &res);
    if (rc != 0 || !res) {
        ESP_LOGW(TAG, "DNS resolve failed: %d", rc);
        if (res) freeaddrinfo(res);
        return false;
    }
    ip_addr_t target_addr = IPADDR4_INIT(((struct sockaddr_in*)res->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(res);

    // 2) Prepare ping session
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.count       = tries;
    cfg.interval_ms = per_try_timeout_ms;  // gap between attempts
    cfg.timeout_ms  = per_try_timeout_ms;  // per-attempt timeout
    cfg.data_size   = 32;
    cfg.target_addr = target_addr;

    ping_ctx_t ctx = { .success_count = 0, .done_sem = xSemaphoreCreateBinary() };

    esp_ping_callbacks_t cbs = {
        .cb_args        = &ctx,
        .on_ping_success= on_ping_success,
        .on_ping_timeout= on_ping_timeout,
        .on_ping_end    = on_ping_end,
    };

    esp_ping_handle_t ping = NULL;
    if (esp_ping_new_session(&cfg, &cbs, &ping) != ESP_OK || ping == NULL) {
        if (ctx.done_sem) vSemaphoreDelete(ctx.done_sem);
        ESP_LOGW(TAG, "esp_ping_new_session failed");
        return false;
    }

    esp_ping_start(ping);

    // Wait until "end" callback signals completion (bounded wait)
    TickType_t max_wait = pdMS_TO_TICKS((per_try_timeout_ms * tries) + 500);
    (void)xSemaphoreTake(ctx.done_sem, max_wait);

    esp_ping_stop(ping);
    esp_ping_delete_session(ping);
    vSemaphoreDelete(ctx.done_sem);

    // Success if at least one reply succeeded
    bool ok = (ctx.success_count > 0);
    ESP_LOGD(TAG, "ping result: %s (successes=%d)", ok ? "OK" : "FAIL", ctx.success_count);
    return ok;
}

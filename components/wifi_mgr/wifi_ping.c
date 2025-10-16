#include "wifi_ping.h"
#include <stdbool.h>
#include <string.h>
#include <sys/socket.h>
#include <netdb.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_err.h"
#include "ping/ping_sock.h"   // IDF v5.x compatible
#include "esp_heap_caps.h"

static const char *TAG = "wifi_ping";
int successess = 0;

typedef struct {
    int success_count;
    TaskHandle_t task_to_notify;
    bool ping_end_called;
    bool stopped;
} ping_ctx_t;

static void on_ping_success(esp_ping_handle_t hdl, void *args)
{
    ESP_LOGI(TAG, "ping Success");
    (void)hdl;
    ping_ctx_t *ctx = (ping_ctx_t*)args;
    if (ctx) {
        ESP_LOGI(TAG, "Inside Increased Count");
        ctx->success_count++;
    }
    if (ctx->stopped){
        ESP_LOGI(TAG, "Inside Stopped Condition of Wifi");
        return;
    } 
}

static void on_ping_timeout(esp_ping_handle_t hdl, void *args)
{
    ESP_LOGI(TAG, "ping timeout");
    (void)hdl; (void)args;
}

static void on_ping_end(esp_ping_handle_t hdl, void *args)
{
    (void)hdl;
    ping_ctx_t *ctx = (ping_ctx_t*)args;
    if (!ctx) return;

    // Only run once
    if (ctx->ping_end_called) return;
    ctx->ping_end_called = true;

    successess = ctx->success_count;
    ESP_LOGI(TAG, "ping end: %d success(es)", successess);

    if (ctx->task_to_notify) {
        ESP_LOGI(TAG, "on_ping_end: notifying task");
        xTaskNotifyGive(ctx->task_to_notify);  // wake the waiting task
    } else {
        ESP_LOGE(TAG, "on_ping_end: invalid task handle");
    }

    // Free heap memory
    heap_caps_free(ctx);
}

bool wifi_ping_google_com(int tries, int per_try_timeout_ms)
{
    ESP_LOGI(TAG, "Entered Wifi Ping");

    // Resolve google.com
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

    // Prepare ping session
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.count       = tries;
    cfg.interval_ms = per_try_timeout_ms;
    cfg.timeout_ms  = per_try_timeout_ms;
    cfg.data_size   = 32;
    cfg.target_addr = target_addr;

    // Heap-allocate context
    ping_ctx_t *ctx = heap_caps_malloc(sizeof(ping_ctx_t), MALLOC_CAP_DEFAULT);
    if (!ctx) {
        ESP_LOGE(TAG, "Failed to allocate memory for ping context");
        return false;
    }
    ctx->success_count = 0;
    ctx->task_to_notify = xTaskGetCurrentTaskHandle();
    ctx->ping_end_called = false;
    ctx->stopped = false;

    esp_ping_callbacks_t cbs = {
        .cb_args        = ctx,
        .on_ping_success= on_ping_success,
        .on_ping_timeout= on_ping_timeout,
        .on_ping_end    = on_ping_end,
    };

    esp_ping_handle_t ping = NULL;
    if (esp_ping_new_session(&cfg, &cbs, &ping) != ESP_OK || ping == NULL) {
        ESP_LOGW(TAG, "esp_ping_new_session failed");
        heap_caps_free(ctx);
        return false;
    }

    esp_ping_start(ping);

    // Wait for ping to complete
    TickType_t max_wait = pdMS_TO_TICKS((per_try_timeout_ms * tries) + 500);
    ESP_LOGI(TAG, "max_wait in ticks: %" PRIu32, (uint32_t)max_wait);

    if (ulTaskNotifyTake(pdTRUE, max_wait) == 0) {
        ESP_LOGW(TAG, "Ping wait timed out");
    } else {
        ESP_LOGI(TAG, "Ping completed");
    }

    // Stop and delete ping session
    ctx->stopped = true;
    esp_ping_stop(ping);
    ESP_LOGI(TAG, "Ping Stopping");
    esp_ping_delete_session(ping);
    ESP_LOGI(TAG, "Ping Deleted");

    // Success if at least one reply succeeded
    ESP_LOGW(TAG, "Ping Success Count: @ end %d", successess);
    bool ok = (successess > 0);  // ctx is already freed, use local variable if needed
    ESP_LOGI(TAG, "ping result: %s (successes=%d)", ok ? "OK" : "FAIL", successess);

    return ok;
}

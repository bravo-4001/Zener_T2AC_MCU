#include "timestampUtils.h"

/**
 * @brief Synchronize system time using SNTP (Simple Network Time Protocol).
 *
 * This function initializes SNTP (if not already started), requests the
 * current time from an NTP server ("time.google.com"), and sets the internal
 * RTC to IST (UTC+05:30). It then waits for synchronization and logs the
 * synchronized local time.
 *
 * Behavior:
 *  - Initializes SNTP only once (first call).
 *  - Sets timezone to IST (UTC+05:30).
 *  - Waits for SNTP synchronization (timeout: ~5s).
 *  - Logs the synchronized IST time if successful.
 *  - Returns status (success/failure).
 *
 * @note
 *   - This function should be called after Wi-Fi has connected successfully.
 *   - System time will remain available after sync (RTC keeps ticking).
 *
 * @return uint8_t
 *   - `1` → Time successfully synchronized.  
 *   - `0` → Time sync failed or still in progress.  
 *
 * Example:
 * @code
 * if (sync_time()) {
 *     ESP_LOGI("APP", "System time synchronized successfully!");
 * } else {
 *     ESP_LOGW("APP", "System time sync failed or pending.");
 * }
 * @endcode
 */
uint8_t sync_time(void) {
    time_t now = 0;                 // Holds epoch time (seconds since Jan 1, 1970)
    struct tm timeinfo = { 0 };     // Holds broken-down time (year, month, day, etc.)
    static bool sntp_started = false;  // Flag to ensure SNTP starts only once

    ESP_LOGI(TIME_TAG, "Starting SNTP...");

    // Step 1: Initialize SNTP only if not already started
    if (!sntp_started) {
        // Create default SNTP configuration with Google's public NTP server
        esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("time.google.com");
        config.wait_for_sync = true;  // Enable blocking wait for time sync
        config.start = true;          // Automatically start SNTP client

        // Initialize SNTP with above configuration
        esp_netif_sntp_init(&config);

        sntp_started = true;          // Mark SNTP as initialized
    }

    // Step 2: Configure timezone to IST (UTC+05:30)
    // "IST-5:30" → means UTC+5h30m (POSIX sign convention is inverted)
    setenv("TZ", "IST-5:30", 1);
    tzset();

    // Step 3: Wait for time synchronization (max 5 seconds)
    esp_err_t err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(5000));

    // Step 4: Handle synchronization result
    if (err == ESP_OK) {
        // Time successfully synchronized
        time(&now);                      // Get current epoch time
        localtime_r(&now, &timeinfo);    // Convert epoch → IST broken-down time

        // Log the synchronized time in human-readable format
        ESP_LOGI(TIME_TAG, "Time synchronized (IST): %04d-%02d-%02d %02d:%02d:%02d",
                 timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                 timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);

        return 1;   // Success
    } 
    else if (err == ESP_ERR_NOT_FINISHED) {
        // SNTP smooth sync still in progress (try again later)
        ESP_LOGW(TIME_TAG, "SNTP smooth sync still in progress, retrying...");
        return 0;   // Not ready yet
    } 
    else {
        // SNTP sync failed due to some error (network/NTP server issue)
        ESP_LOGE(TIME_TAG, "SNTP sync failed (err=0x%x)", err);
        return 0;   // Failure
    }
}

/**
 * @brief Get the current timestamp in UTC (ISO 8601 format).
 *
 * This function reads the current system time (which is assumed
 * to be set in IST in the internal RTC), converts it to UTC by
 * subtracting 5 hours 30 minutes (19800 seconds), and then 
 * formats it into a UTC timestamp string in ISO 8601 format:
 *
 *     "YYYY-MM-DDTHH:MM:SSZ"
 *
 * The returned string is dynamically allocated. The caller is
 * responsible for freeing the memory after use.
 *
 * Example:
 * @code
 * char *ts = get_current_timestamp_utc();
 * if (ts) {
 *     ESP_LOGI("TIME_TAG", "UTC Timestamp: %s", ts);
 *     free(ts);
 * }
 * @endcode
 *
 * @return char* 
 *   Pointer to a null-terminated timestamp string in UTC.
 *   Returns NULL if memory allocation fails.
 */
char* get_current_timestamp_utc(void) {
    time_t now;             // Stores current time as seconds since epoch
    struct tm timeinfo;     // Broken-down calendar time structure

    // Allocate buffer for ISO 8601 timestamp string
    // Example: "2025-05-30T10:53:00.000Z"
    char *buffer = malloc(64);  
    if (buffer == NULL) {
        // Memory allocation failed
        //ESP_LOGE("TIME_TAG", "Failed to allocate memory for timestamp");
        return NULL;
    }

    // Step 1: Get current system time (in IST as per RTC setting)
    time(&now);

    // Step 2: Convert IST → UTC
    // IST = UTC + 5h30m → so to convert back to UTC we subtract 19800 seconds
    //now -= 19800;

    // Step 3: Convert epoch time to broken-down UTC time
    gmtime_r(&now, &timeinfo);

    // Step 4: Format time into ISO 8601 UTC string
    // Example output: "2025-05-30T05:23:00Z"
    strftime(buffer, 64, "%Y-%m-%dT%H:%M:%S.000Z", &timeinfo);

    // Step 5: Return the formatted string
    return buffer;
}

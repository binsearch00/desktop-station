#include "host_status.h"
#include "indicator_time.h"

#include "esp_timer.h"
#include "lwip/sockets.h"
#include "mbedtls/md.h"
#include <errno.h>

static const char *TAG = "station_host";
static uint8_t host_key[32];

static int hex_digit(char digit)
{
    if (digit >= '0' && digit <= '9') {
        return digit - '0';
    }
    if (digit >= 'a' && digit <= 'f') {
        return digit - 'a' + 10;
    }
    if (digit >= 'A' && digit <= 'F') {
        return digit - 'A' + 10;
    }
    return -1;
}

static bool load_key(const char *hex)
{
    if (strlen(hex) != sizeof(host_key) * 2) {
        return false;
    }
    for (size_t i = 0; i < sizeof(host_key); ++i) {
        int high = hex_digit(hex[i * 2]);
        int low = hex_digit(hex[i * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        host_key[i] = (uint8_t)(high * 16 + low);
    }
    return true;
}

static bool valid_mac(const uint8_t *packet, size_t payload_size)
{
    uint8_t expected[HOST_STATUS_MAC_SIZE];
    const mbedtls_md_info_t *hash = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (hash == NULL || mbedtls_md_hmac(hash, host_key, sizeof(host_key),
                                        packet, payload_size, expected) != 0) {
        return false;
    }
    uint8_t difference = 0;
    for (size_t i = 0; i < sizeof(expected); ++i) {
        difference |= expected[i] ^ packet[payload_size + i];
    }
    return difference == 0;
}

static int open_host_socket(void)
{
    const struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons(HOST_STATUS_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    const struct timeval timeout = {.tv_sec = 1};
    int descriptor = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (descriptor >= 0 &&
        (setsockopt(descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 ||
         bind(descriptor, (const struct sockaddr *)&address, sizeof(address)) != 0)) {
        close(descriptor);
        return -1;
    }
    return descriptor;
}

static bool publish_status(const struct host_status *status)
{
    return esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_HOST_STATUS,
                             status, sizeof(*status), pdMS_TO_TICKS(200)) == ESP_OK;
}

static void host_link_task(void *arg)
{
    struct host_status status = {.configured = true};
    uint64_t last_timestamp = 0;
    int64_t last_received = 0;
    const int standard_size = HOST_STATUS_PAYLOAD_SIZE + HOST_STATUS_MAC_SIZE;
    const int quota_size = HOST_STATUS_QUOTA_PAYLOAD_SIZE + HOST_STATUS_MAC_SIZE;
    uint8_t packet[HOST_STATUS_QUOTA_PAYLOAD_SIZE + HOST_STATUS_MAC_SIZE + 1];
    bool dirty = !publish_status(&status);
    int descriptor = -1;

    while (true) {
        if (descriptor < 0) {
            descriptor = open_host_socket();
            if (descriptor < 0) {
                if (dirty) {
                    dirty = !publish_status(&status);
                }
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
        }
        int length = recv(descriptor, packet, sizeof(packet), 0);
        if (length < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            close(descriptor);
            descriptor = -1;
        }
        int64_t received = esp_timer_get_time();
        bool was_online = status.online;
        bool had_quota = was_online && status.five_hour.available && status.weekly.available;
        struct timeval now;
        if ((length == standard_size || length == quota_size) &&
            indicator_time_network_ready() && valid_mac(packet, length - HOST_STATUS_MAC_SIZE) &&
            gettimeofday(&now, NULL) == 0 &&
            host_status_decode(packet, length - HOST_STATUS_MAC_SIZE,
                               (uint64_t)now.tv_sec * 1000 + now.tv_usec / 1000,
                               &last_timestamp, &status)) {
            last_received = received;
            if (!was_online) {
                ESP_LOGI(TAG, "Authenticated Mac status received");
            }
            if (!had_quota && status.five_hour.available && status.weekly.available) {
                ESP_LOGI(TAG, "Authenticated Codex quota received (5h and weekly)");
            }
            dirty = true;
        } else if (status.online && received - last_received >= 15LL * 1000000) {
            status.online = false;
            dirty = true;
            ESP_LOGI(TAG, "Mac status timed out");
        }
        if (dirty) {
            dirty = !publish_status(&status);
        }
    }
}

void indicator_host_link_init(void)
{
    if (!load_key(CONFIG_STATION_HOST_LINK_KEY)) {
        return;
    }
    if (xTaskCreate(host_link_task, "station_host", 6144, NULL, 4, NULL) != pdPASS) {
        ESP_LOGW(TAG, "Unable to start the Mac status task");
    }
}

#include "host_status.h"
#include "host_discovery.h"
#include "indicator_time.h"
#include "mac_address.h"

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_timer.h"
#include "lwip/etharp.h"
#include "lwip/sockets.h"
#include "mbedtls/md.h"
#include <errno.h>
#include <string.h>

// 接收 host/bridge.py 的 UDP 心跳。认证、时间校验和可选的网卡核对通过后才更新首页。
static const char *TAG = "station_host";
static uint8_t host_key[32];
static struct eth_addr sender_macs[2];
static size_t sender_mac_count;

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

static bool add_sender_mac(const char *text, const char *setting)
{
    if (!*text) {
        return true;
    }
    struct eth_addr address;
    const struct eth_addr placeholder = {.addr = {0x02}};
    if (!parse_mac_address(text, address.addr) || (address.addr[0] & 1) ||
        memcmp(&address, &placeholder, sizeof(address)) == 0) {
        ESP_LOGW(TAG, "%s requires a real unicast MAC; Mac link disabled", setting);
        return false;
    }
    if (sender_mac_count && memcmp(&address, &sender_macs[0], sizeof(address)) == 0) {
        return true;
    }
    sender_macs[sender_mac_count++] = address;
    return true;
}

static bool sign_payload(const uint8_t *payload, size_t size, uint8_t *signature)
{
    const mbedtls_md_info_t *hash = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return hash && mbedtls_md_hmac(hash, host_key, sizeof(host_key),
                                   payload, size, signature) == 0;
}

// 发现请求和原状态包共用本机密钥。比较时遍历全部字节，避免提前退出。
static bool valid_signature(const uint8_t *packet, size_t payload_size)
{
    uint8_t expected[HOST_STATUS_MAC_SIZE];
    if (!sign_payload(packet, payload_size, expected)) {
        return false;
    }
    uint8_t difference = 0;
    for (size_t i = 0; i < sizeof(expected); ++i) {
        difference |= expected[i] ^ packet[payload_size + i];
    }
    return difference == 0;
}

struct sender_lookup {
    esp_netif_t *station;
    ip4_addr_t ip;
};

// 发送端 IP 可变化。这里在 lwIP 网络线程中查同网段 IP 对应的 ARP 缓存，并核对登记的网卡。
static esp_err_t check_sender_mac(void *context)
{
    const struct sender_lookup *sender = context;
    struct netif *netif = esp_netif_get_netif_impl(sender->station);
    if (!netif || !netif_is_up(netif) || ip4_addr_isany(netif_ip4_addr(netif)) ||
        !ip4_addr_netcmp(&sender->ip, netif_ip4_addr(netif), netif_ip4_netmask(netif)) ||
        ip4_addr_cmp(&sender->ip, netif_ip4_addr(netif)) ||
        ip4_addr_isany(&sender->ip) || ip4_addr_ismulticast(&sender->ip) ||
        ip4_addr_isbroadcast(&sender->ip, netif)) {
        return ESP_ERR_INVALID_ARG;
    }

    struct eth_addr *mac;
    const ip4_addr_t *cached_ip;
    if (etharp_find_addr(netif, &sender->ip, &mac, &cached_ip) >= 0) {
        for (size_t i = 0; i < sender_mac_count; ++i) {
            if (memcmp(mac->addr, sender_macs[i].addr, ETH_HWADDR_LEN) == 0) {
                return ESP_OK;
            }
        }
    }

    // Populate or refresh ARP; only a later heartbeat can use the result.
    etharp_request(netif, &sender->ip);
    return ESP_ERR_NOT_FOUND;
}

static bool trusted_sender(const struct sockaddr_in *peer)
{
    if (!sender_mac_count) {
        return true;
    }
    struct sender_lookup sender = {
        .station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"),
        .ip = {.addr = peer->sin_addr.s_addr},
    };
    return sender.station && esp_netif_tcpip_exec(check_sender_mac, &sender) == ESP_OK;
}

// 直接复用接收心跳的套接字，只给请求者回包。发现成功不代表 Mac 状态已更新。
static void reply_to_discovery(int descriptor, const struct sockaddr_in *peer,
                               const uint8_t *packet)
{
    if (!peer->sin_port || memcmp(packet, "DSQ1", 4) ||
        !valid_signature(packet, HOST_QUERY_SIZE)) {
        return;
    }
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info;
    uint8_t reply[HOST_ANSWER_SIZE + HOST_STATUS_MAC_SIZE];
    if (!sta || !esp_netif_is_netif_up(sta) ||
        esp_netif_get_ip_info(sta, &info) != ESP_OK ||
        !host_discovery_answer(packet, peer->sin_addr.s_addr, info.ip.addr,
                               info.netmask.addr, reply) ||
        !trusted_sender(peer) ||
        !sign_payload(reply, HOST_ANSWER_SIZE, reply + HOST_ANSWER_SIZE)) {
        return;
    }
    // 每轮心跳前都有握手，只记录本次开机首次成功发出回复。
    static bool logged;
    int sent = sendto(descriptor, reply, sizeof(reply), 0,
                      (const struct sockaddr *)peer, sizeof(*peer));
    if (sent == (int)sizeof(reply) && !logged) {
        ESP_LOGI(TAG, "Replied to authenticated Mac discovery");
        logged = true;
    }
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
    esp_ip4_addr_t last_peer = {0};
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
        struct sockaddr_in peer;
        socklen_t peer_length = sizeof(peer);
        int length = recvfrom(descriptor, packet, sizeof(packet), 0,
                              (struct sockaddr *)&peer, &peer_length);
        if (length < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            close(descriptor);
            descriptor = -1;
        }
        // 用本机开机后的时间算离线间隔，避免校时改变超时判断。
        int64_t received = esp_timer_get_time();
        if (length == HOST_QUERY_SIZE + HOST_STATUS_MAC_SIZE &&
            peer_length >= sizeof(peer) && peer.sin_family == AF_INET) {
            reply_to_discovery(descriptor, &peer, packet);
            // 继续经过下方的离线超时判断。探测包不能延长首页 Online 状态。
        }
        bool was_online = status.online;
        bool had_quota = was_online && status.five_hour.available && status.weekly.available;
        struct timeval now;
        struct host_status next;
        // 先在临时变量中解析。若后续的网卡校验失败，不让这个包推进已接收的时间戳。
        uint64_t timestamp = last_timestamp;
        if ((length == standard_size || length == quota_size) &&
            peer_length >= sizeof(peer) && peer.sin_family == AF_INET &&
            indicator_time_network_ready() && valid_signature(packet, length - HOST_STATUS_MAC_SIZE) &&
            gettimeofday(&now, NULL) == 0 &&
            host_status_decode(packet, length - HOST_STATUS_MAC_SIZE,
                               (uint64_t)now.tv_sec * 1000 + now.tv_usec / 1000,
                               &timestamp, &next) &&
            trusted_sender(&peer)) {
            status = next;
            last_timestamp = timestamp;
            last_received = received;
            if (!was_online || last_peer.addr != peer.sin_addr.s_addr) {
                last_peer.addr = peer.sin_addr.s_addr;
                ESP_LOGI(TAG, "Authenticated Mac status received from " IPSTR, IP2STR(&last_peer));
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
    if (!add_sender_mac(CONFIG_STATION_HOST_LINK_MAC, "CONFIG_STATION_HOST_LINK_MAC") ||
        !add_sender_mac(CONFIG_STATION_HOST_LINK_ALT_MAC, "CONFIG_STATION_HOST_LINK_ALT_MAC")) {
        return;
    }
    if (sender_mac_count) {
        ESP_LOGI(TAG, "Checking same-subnet sender against %u configured MAC addresses",
                 (unsigned)sender_mac_count);
    }
    if (xTaskCreate(host_link_task, "station_host", 6144, NULL, 4, NULL) != pdPASS) {
        ESP_LOGW(TAG, "Unable to start the Mac status task");
    }
}

#include "host_discovery.h"
#include <string.h>

bool host_discovery_answer(const uint8_t *query, uint32_t peer, uint32_t station,
                           uint32_t netmask, uint8_t *answer)
{
    // 即使没有配置网卡白名单，也只向同一子网内的请求方单播回复。
    if (memcmp(query, "DSQ1", 4) || memcmp(query + 4, &peer, 4) ||
        !netmask || !station || !peer || station == peer ||
        (peer & netmask) != (station & netmask) ||
        (peer & ~netmask) == 0 || (peer & ~netmask) == ~netmask ||
        query[4] == 0 || query[4] == 127 || query[4] >= 224) {
        return false;
    }
    memcpy(answer, "DSA1", 4);
    memcpy(answer + 4, query + 4, HOST_QUERY_SIZE - 4);
    memcpy(answer + HOST_QUERY_SIZE, &station, 4);
    return true;
}

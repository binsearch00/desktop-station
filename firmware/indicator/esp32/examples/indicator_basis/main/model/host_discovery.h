#pragma once

#include <stdbool.h>
#include <stdint.h>

// 不含末尾的 32 字节签名。请求为 DSQ1、Mac IPv4、16 字节随机数。
// 响应改用 DSA1，保留请求中的地址与随机数，再附上当前 STA IPv4。
#define HOST_QUERY_SIZE 24
#define HOST_ANSWER_SIZE 28

// 调用前已核对请求长度与签名。三个 IPv4 参数都保持网络字节序。
bool host_discovery_answer(const uint8_t *query, uint32_t peer, uint32_t station,
                           uint32_t netmask, uint8_t *answer);

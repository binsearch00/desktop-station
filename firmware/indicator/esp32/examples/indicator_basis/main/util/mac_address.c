#include "mac_address.h"

#include <stddef.h>
#include <string.h>

int hex_digit(char digit)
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

// 把配置中的 AA:BB:CC:DD:EE:FF 文本转换成六个字节，供 BLE 和 Mac 联动共用。
bool parse_mac_address(const char *text, uint8_t address[MAC_ADDRESS_BYTES])
{
    if (strlen(text) != 3 * MAC_ADDRESS_BYTES - 1) {
        return false;
    }
    unsigned nonzero = 0;
    for (size_t i = 0; i < MAC_ADDRESS_BYTES; ++i) {
        const int high = hex_digit(text[3 * i]);
        const int low = hex_digit(text[3 * i + 1]);
        if (high < 0 || low < 0 || (i + 1 < MAC_ADDRESS_BYTES && text[3 * i + 2] != ':')) {
            return false;
        }
        address[i] = (uint8_t)(high * 16 + low);
        nonzero |= address[i];
    }
    return nonzero != 0;
}

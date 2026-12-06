#ifndef STATION_MAC_ADDRESS_H
#define STATION_MAC_ADDRESS_H

#include <stdbool.h>
#include <stdint.h>

enum { MAC_ADDRESS_BYTES = 6 };

int hex_digit(char digit);
// Parse AA:BB:CC:DD:EE:FF into human-readable octet order. Reject all-zero.
bool parse_mac_address(const char *text, uint8_t address[MAC_ADDRESS_BYTES]);

#endif

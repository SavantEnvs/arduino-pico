// Host shim for lwIP's byte-order helpers.
#pragma once
#include <arpa/inet.h>
#define lwip_htons(x) htons(x)
#define lwip_ntohs(x) ntohs(x)
#define lwip_htonl(x) htonl(x)
#define lwip_ntohl(x) ntohl(x)

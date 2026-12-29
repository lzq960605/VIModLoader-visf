#pragma once
#include <netinet/in.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>

#ifndef IPV6_PKTINFO
#define IPV6_PKTINFO 46
#endif
#define CHANNEL_WORDS 5
#define CHANNEL_SIZE_AT 12
#define CHANNEL_SIZE 0x4000

typedef int (*ChannelSet)(int socket, int level, int option, const void* value, socklen_t size);

static int channel_rest(const int* sockets, uint64_t pipe, ChannelSet set) {
    const uint32_t nothing[CHANNEL_WORDS] = {CHANNEL_SIZE};
    const uint64_t at = pipe + CHANNEL_SIZE_AT;
    uint32_t where[CHANNEL_WORDS] = {0};
    if (!sockets || sockets[0] < 0 || sockets[1] < 0 || pipe >> 48 != 0xffff) return -1;
    memcpy(where, &at, sizeof at);
    if (set(sockets[0], IPPROTO_IPV6, IPV6_PKTINFO, where, sizeof where)) return -1;
    return set(sockets[1], IPPROTO_IPV6, IPV6_PKTINFO, nothing, sizeof nothing) ? -1 : 0;
}

#ifdef __PROSPERO__
#include <ps5/payload.h>
static void kernel_rest(void) {
    const payload_args_t* const args = payload_get_args();
    if (args) channel_rest(args->rwpair, (uint64_t)args->kpipe_addr, (ChannelSet)setsockopt);
}
#else
static inline void kernel_rest(void) {}
#endif

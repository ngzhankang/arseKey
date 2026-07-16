#ifndef DRAW_GUESS_ADAPTERS_TCP_GATEWAY_H
#define DRAW_GUESS_ADAPTERS_TCP_GATEWAY_H

#include <draw_protocol/protocol.h>

#include "client/gateway.h"

#define DG_TCP_INPUT_CAPACITY (DG_PROTOCOL_HEADER_SIZE + DG_PROTOCOL_PAYLOAD_MAX)
#define DG_TCP_OUTPUT_CAPACITY ((DG_PROTOCOL_HEADER_SIZE + DG_PROTOCOL_PAYLOAD_MAX) * 2u)

typedef enum DgTcpGatewayPhase {
    DG_TCP_DISCONNECTED = 0,
    DG_TCP_CONNECTING,
    DG_TCP_WAIT_HELLO,
    DG_TCP_READY
} DgTcpGatewayPhase;

typedef struct DgTcpGateway {
    int socket_fd;
    char host[64];
    uint16_t port;
    DgTcpGatewayPhase phase;
    uint64_t generation;
    uint64_t connect_request_id;
    uint64_t room_id;
    uint8_t *input;
    size_t input_length;
    uint8_t *output;
    size_t output_length;
} DgTcpGateway;

TgResult dg_tcp_gateway_init(DgTcpGateway *gateway, const char *host, uint16_t port);
void dg_tcp_gateway_destroy(DgTcpGateway *gateway);
DgOnlineGateway dg_tcp_gateway_port(DgTcpGateway *gateway);

#endif

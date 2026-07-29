#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "adapters/loopback_gateway.h"
#include "adapters/tcp_gateway.h"
#include "adapters/terminal.h"
#include "adapters/tui_backend.h"
#include "client/client_app.h"
#include "testing/self_test.h"

static void dg_sleep_frame(void)
{
    struct timespec delay = {0, 16666666};
    nanosleep(&delay, NULL);
}

static void dg_print_usage(const char *program)
{
    printf("Usage: %s [--tcp IPv4 PORT | --tcp-self-test IPv4 PORT | --self-test | --help]\n", program);
    printf("Without --tcp the client uses the in-process loopback gateway.\n");
}

static bool dg_parse_port(const char *text, uint16_t *port)
{
    if (text == NULL || port == NULL) {
        return false;
    }
    errno = 0;
    char *end = NULL;
    unsigned long value = strtoul(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value == 0u || value > UINT16_MAX) {
        return false;
    }
    *port = (uint16_t)value;
    return true;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--self-test") == 0) {
        return dg_self_test_run();
    }
    if (argc > 1 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        dg_print_usage(argv[0]);
        return 0;
    }

    if (argc == 4 && strcmp(argv[1], "--tcp-self-test") == 0) {
        uint16_t integration_port = 0u;
        if (!dg_parse_port(argv[3], &integration_port)) {
            dg_print_usage(argv[0]);
            return 2;
        }
        return dg_tcp_integration_test_run(argv[2], integration_port);
    }
    const char *tcp_host = NULL;
    uint16_t tcp_port = 0u;
    if (argc == 4 && strcmp(argv[1], "--tcp") == 0 && dg_parse_port(argv[3], &tcp_port)) {
        tcp_host = argv[2];
    } else if (argc > 1) {
        dg_print_usage(argv[0]);
        return 2;
    }

    int terminal_width = 100;
    int terminal_height = 32;
    if (dg_tuib_init(terminal_width, terminal_height) != 0) {
        fprintf(stderr, "tui_init failed (run this mode in a terminal)\n");
        return 1;
    }

    DgLoopbackGateway loopback;
    DgTcpGateway tcp;
    DgOnlineGateway gateway;
    bool using_tcp = tcp_host != NULL;
    TgResult result;
    if (using_tcp) {
        result = dg_tcp_gateway_init(&tcp, tcp_host, tcp_port);
        if (result != TG_OK) {
            dg_tuib_shutdown();
            fprintf(stderr, "TCP gateway initialization failed: %d\n", result);
            return 1;
        }
        gateway = dg_tcp_gateway_port(&tcp);
    } else {
        dg_loopback_gateway_init(&loopback);
        gateway = dg_loopback_gateway_port(&loopback);
    }

    DgClientApp app;
    result = dg_client_app_init(
        &app,
        (uint16_t)terminal_width,
        (uint16_t)terminal_height,
        gateway
    );
    if (result != TG_OK) {
        if (using_tcp) {
            dg_tcp_gateway_destroy(&tcp);
        } else {
            dg_loopback_gateway_destroy(&loopback);
        }
        dg_tuib_shutdown();
        fprintf(stderr, "client initialization failed: %d\n", result);
        return 1;
    }

    while (app.running) {
        DgInputFrame input;
        dg_terminal_read_input(&input);
        (void)dg_client_app_frame(&app, &input);
        if (!app.running || dg_terminal_present(dg_client_app_surface(&app)) != TG_OK) {
            break;
        }
        dg_sleep_frame();
    }

    dg_client_app_destroy(&app);
    if (using_tcp) {
        dg_tcp_gateway_destroy(&tcp);
    } else {
        dg_loopback_gateway_destroy(&loopback);
    }
    dg_tuib_shutdown();
    return 0;
}

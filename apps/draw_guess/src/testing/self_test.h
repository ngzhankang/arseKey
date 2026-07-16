#ifndef DRAW_GUESS_TESTING_SELF_TEST_H
#define DRAW_GUESS_TESTING_SELF_TEST_H

#include <stdint.h>

int dg_self_test_run(void);
int dg_tcp_integration_test_run(const char *host, uint16_t port);

#endif

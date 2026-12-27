#include "tls_errors.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void check(const char* name, uint32_t handshake_result, uint32_t certificate_result, int has_clock_hint) {
    char error[256];
    const time_t january_2025 = 1736871000;
    tls_handshake_error(error, sizeof(error), handshake_result, certificate_result, january_2025);
    char visible[121];
    snprintf(visible, sizeof(visible), "%.120s", error);
    const int found = strstr(visible, "console date/time") != NULL &&
                      strstr(visible, "2025-01-14") != NULL;
    if (found != has_clock_hint) {
        fprintf(stderr, "FAIL %s: expected clock hint=%d, got %d: %s\n",
                name, has_clock_hint, found, error);
        failures++;
    } else {
        printf("PASS %s\n", name);
    }
}

int main(void) {
    /* The observed handshake result is SSL module 123, description 207:
     * certificate verification failed. Show the clock as a possible cause,
     * without guessing the secondary NSS result's meaning. */
    check("certificate verification failure shows clock guidance", 0x19e7b, 0x19e89, 1);
    check("another secondary result still shows clock guidance", 0x19e7b, 0x19e86, 1);
    check("unknown issuer candidate still shows clock guidance", 0x19e7b, 0x19e87, 1);
    check("unrelated TLS failure does not blame the clock", 0x19e78, 0, 0);
    return failures ? 1 : 0;
}

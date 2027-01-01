// SPDX-License-Identifier: MIT
#define _POSIX_C_SOURCE 200809L
#include "tls_errors.h"

#include <stdio.h>

/* Horizon SSL module 123, description 207. The handshake fails here for every
 * certificate-verification problem, including trust, hostname and validity
 * dates. Do not assume the secondary result means a date error. */
#define HORIZON_SSL_CERTIFICATE_VERIFICATION_FAILED 0x19e7bu

void tls_handshake_error(char* err, size_t err_size, uint32_t handshake_result,
                         uint32_t certificate_result, time_t system_time) {
    if (!err || !err_size)
        return;
    if (handshake_result == HORIZON_SSL_CERTIFICATE_VERIFICATION_FAILED) {
        struct tm parts;
        char date[32] = "unknown date";
        if (gmtime_r(&system_time, &parts))
            strftime(date, sizeof(date), "%Y-%m-%d %H:%M UTC", &parts);
        /* Keep the date and action in the first 120 characters: that is the
         * shop's visible status-line budget. Verification stays enabled. */
        snprintf(err, err_size,
                 "Check console date/time if incorrect (%s). Certificate verification failed; TLS 0x%x; cert 0x%x",
                 date, handshake_result, certificate_result);
    } else {
        snprintf(err, err_size, "TLS handshake failed 0x%x; cert 0x%x",
                 handshake_result, certificate_result);
    }
}

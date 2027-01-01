// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

/// Describes a TLS handshake failure without weakening certificate validation.
/// Certificate-verification failures include the console's current date so a
/// wrong clock is visible; unrelated failures keep the generic TLS message.
void tls_handshake_error(char* err, size_t err_size, uint32_t handshake_result,
                         uint32_t certificate_result, time_t system_time);

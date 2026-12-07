/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* UTC offset at a UTC Unix second, for IANA names and aliases, 2000-2099.
 * Add the returned seconds to UTC to obtain local wall time. Unknown names,
 * unsupported dates or null arguments return false and leave output unchanged.
 * Future rules reflect the bundled tzdata release; governments can change them.
 */
bool water_timezone_offset(const char *iana, int64_t unix_seconds, int32_t *offset_seconds);

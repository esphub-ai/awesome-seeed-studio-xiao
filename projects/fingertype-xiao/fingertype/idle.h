// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>

static inline int32_t idle_remaining(uint32_t timeout_sec, int64_t elapsed_us)
{
    if (timeout_sec == 0) return -1;
    int64_t remaining = (int64_t)timeout_sec - elapsed_us / 1000000LL;
    return remaining > 0 ? (int32_t)remaining : 0;
}

static inline bool idle_can_sleep(int32_t remaining, bool finger_down, bool locked_out)
{
    return remaining == 0 && !finger_down && !locked_out;
}

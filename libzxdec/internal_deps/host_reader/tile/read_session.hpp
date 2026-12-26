// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "zxil_v2.h"

// Internal Photoshop adapter. Ordinary crops, including COM reads, stay synchronous
// and release their call-local workers before returning.
extern "C" {
int zxil_begin_read_session(zxil_reader* reader);
int zxil_read_rows(zxil_reader* reader, unsigned workers, size_t count,
                   void (*item)(void*, unsigned, size_t), void* context);
uint64_t zxil_aux_thread_count(int reset);
}

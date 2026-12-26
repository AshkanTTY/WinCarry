#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint32_t wc_signing_flags(void);
int wc_development_signed(void);
/* -1 unknown, 0 absent, 1 present, 2 simulator/non-iOS. */
int wc_txm_state(void);
int wc_debugger_attached(void);
int wc_jit_pool_ready(void);
/* Called only after this process's configured universal script has attached. */
int wc_prepare_jit_pool(void);
void *wc_jit_allocate_executable(uint64_t size);
int64_t wc_jit_write_offset(void);
void wc_jit_reset_smoke_cursor(void);
int wc_jit_pool_contains(const void *address, uint64_t size);
/* 42 success. Negative results indicate readiness or probe failure. */
int wc_jit_probe(void);
const char *wc_jit_probe_description(int result);
#ifdef __cplusplus
}
#endif

#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Restricted process/session and event protocol test, not a Windows scheduler.
int wc_wineserver_probe(const char *nls_directory, const char *storage_directory,
                        char *message, size_t capacity);
const char *wc_wine_version(void);
typedef struct WCWineSession WCWineSession;
WCWineSession *wc_wineserver_open(const char *nls_directory, const char *storage_directory);
// 0=create, 1=set, 2=reset, 3=query, 4=close. NTSTATUS is returned unchanged.
uint32_t wc_wineserver_event(WCWineSession *session, int operation, uint32_t access,
                            uint32_t *handle, int manual, int *state);
// Restricted memory-only namespace. kind 0=registry key, 1=object directory.
uint32_t wc_wineserver_open_name(WCWineSession *session,int kind,uint32_t parent,uint32_t access,
    uint32_t attributes,const uint16_t *name,size_t name_bytes,uint32_t *handle);
uint32_t wc_wineserver_create_key(WCWineSession *,uint32_t parent,uint32_t access,uint32_t attributes,
    uint32_t options,const uint16_t *name,size_t name_bytes,uint32_t *handle);
uint32_t wc_wineserver_open_token(WCWineSession *,uint32_t handle,uint32_t access,uint32_t attributes,uint32_t flags,uint32_t *token);
uint32_t wc_wineserver_token_user(WCWineSession *,uint32_t token,void *sid,size_t capacity,size_t *length);
uint32_t wc_wineserver_next_thread(WCWineSession *,uint32_t process,uint32_t last,uint32_t access,uint32_t attributes,uint32_t flags,uint32_t *handle);
void wc_wineserver_close(WCWineSession *session);
void wc_wineserver_identity(const WCWineSession *session,uint32_t *process,uint32_t *thread);
#ifdef __cplusplus
}
#endif

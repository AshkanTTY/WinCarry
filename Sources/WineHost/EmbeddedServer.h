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
uint32_t wc_wineserver_query_event(WCWineSession *,uint32_t handle,int *manual,int *state);
// Atomic zero-timeout Wine wait. No server wait remains queued on return.
// count 1..64; wait_all 0=WaitAny, 1=WaitAll. Requires SYNCHRONIZE.
uint32_t wc_wineserver_poll(WCWineSession *,const uint32_t *handles,size_t count,int wait_all);
enum WCWineSyncOperation {WC_MUTEX_CREATE,WC_MUTEX_RELEASE,WC_MUTEX_QUERY,WC_SEMAPHORE_CREATE,WC_SEMAPHORE_RELEASE,WC_SEMAPHORE_QUERY};
typedef struct WCWineSyncState {int32_t count,maximum;int owned,abandoned;} WCWineSyncState;
uint32_t wc_wineserver_sync(WCWineSession *,enum WCWineSyncOperation,uint32_t access,uint32_t *handle,
                          int32_t initial,int32_t maximum,WCWineSyncState *result);
uint32_t wc_wineserver_duplicate(WCWineSession *,uint32_t source,uint32_t access,uint32_t attributes,uint32_t options,uint32_t *handle);
uint32_t wc_wineserver_handle_access(WCWineSession *,uint32_t handle,uint32_t *access);
// Restricted memory-only namespace. kind 0=registry key, 1=object directory.
uint32_t wc_wineserver_open_name(WCWineSession *session,int kind,uint32_t parent,uint32_t access,
    uint32_t attributes,const uint16_t *name,size_t name_bytes,uint32_t *handle);
uint32_t wc_wineserver_create_key(WCWineSession *,uint32_t parent,uint32_t access,uint32_t attributes,
    uint32_t options,const uint16_t *name,size_t name_bytes,uint32_t *handle);
uint32_t wc_wineserver_open_token(WCWineSession *,uint32_t handle,uint32_t access,uint32_t attributes,uint32_t flags,uint32_t *token);
uint32_t wc_wineserver_token_user(WCWineSession *,uint32_t token,void *sid,size_t capacity,size_t *length);
uint32_t wc_wineserver_next_thread(WCWineSession *,uint32_t process,uint32_t last,uint32_t access,uint32_t attributes,uint32_t flags,uint32_t *handle);
// operation 0=get (length in=capacity/out=total), 1=set (length in=data length).
uint32_t wc_wineserver_value(WCWineSession *,int operation,uint32_t key,const uint16_t *name,size_t name_bytes,uint32_t *type,void *data,size_t *length);
uint32_t wc_wineserver_terminate_self(WCWineSession *,int final,uint32_t code);
void wc_wineserver_close(WCWineSession *session);
void wc_wineserver_identity(const WCWineSession *session,uint32_t *process,uint32_t *thread);
#ifdef __cplusplus
}
#endif

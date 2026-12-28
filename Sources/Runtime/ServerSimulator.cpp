#include <TargetConditionals.h>
#if TARGET_OS_SIMULATOR
#include "EmbeddedServer.h"
extern "C" const char *wc_wine_version(void){return "unavailable";}
extern "C" WCWineSession *wc_wineserver_open(const char *,const char *){return nullptr;}
extern "C" uint32_t wc_wineserver_event(WCWineSession *,int,uint32_t,uint32_t *,int,int *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_query_event(WCWineSession *,uint32_t,int *,int *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_poll(WCWineSession *,const uint32_t *,size_t,int){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_sync(WCWineSession *,enum WCWineSyncOperation,uint32_t,uint32_t *,int32_t,int32_t,WCWineSyncState *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_duplicate(WCWineSession *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_handle_access(WCWineSession *,uint32_t,uint32_t *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_open_name(WCWineSession *,int,uint32_t,uint32_t,uint32_t,const uint16_t *,size_t,uint32_t *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_create_key(WCWineSession *,uint32_t,uint32_t,uint32_t,uint32_t,const uint16_t *,size_t,uint32_t *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_open_token(WCWineSession *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_token_user(WCWineSession *,uint32_t,void *,size_t,size_t *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_next_thread(WCWineSession *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_value(WCWineSession *,int,uint32_t,const uint16_t *,size_t,uint32_t *,void *,size_t *){return 0xc00000bb;}
extern "C" uint32_t wc_wineserver_terminate_self(WCWineSession *,int,uint32_t){return 0xc00000bb;}
extern "C" void wc_wineserver_close(WCWineSession *){}
extern "C" void wc_wineserver_identity(const WCWineSession *,uint32_t *pid,uint32_t *tid){if(pid)*pid=0;if(tid)*tid=0;}
#endif

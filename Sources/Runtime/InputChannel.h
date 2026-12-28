#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct WCInputChannel WCInputChannel;
// 1=pointer move, 2=left down, 3=left up, 4=UTF-16 text,
// 5=virtual key down, 6=virtual key up. Coordinates are root-client pixels.
typedef struct WCInputEvent {uint32_t kind,value;int32_t x,y;} WCInputEvent;
WCInputChannel *wc_input_create(void);
void wc_input_retain(WCInputChannel *);
void wc_input_release(WCInputChannel *);
void wc_input_cancel(WCInputChannel *);
int wc_input_send(WCInputChannel *,WCInputEvent event);
// 1=event, 0=timeout, -1=cancelled/invalid. Caller holds a channel reference.
int wc_input_wait(WCInputChannel *,WCInputEvent *event,uint32_t milliseconds);
#ifdef __cplusplus
}
#endif

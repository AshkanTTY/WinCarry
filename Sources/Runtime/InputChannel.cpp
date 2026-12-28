#include "InputChannel.h"
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <deque>
struct WCInputChannel {
    std::atomic<unsigned> references{1};
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<WCInputEvent> events;
    bool cancelled=false;
};
WCInputChannel *wc_input_create(void){try{return new WCInputChannel;}catch(...){return nullptr;}}
void wc_input_retain(WCInputChannel *channel){if(channel)channel->references.fetch_add(1,std::memory_order_relaxed);}
void wc_input_release(WCInputChannel *channel){if(channel&&channel->references.fetch_sub(1,std::memory_order_acq_rel)==1)delete channel;}
void wc_input_cancel(WCInputChannel *channel){if(!channel)return;{std::lock_guard lock(channel->mutex);channel->cancelled=true;channel->events.clear();}channel->ready.notify_all();}
int wc_input_send(WCInputChannel *channel,WCInputEvent event) {
    if(!channel||event.kind<1||event.kind>6||((event.kind==4)&&event.value>0xffff)||((event.kind>=5)&&event.value>255)||
       (event.kind<=3&&(event.x<-32768||event.x>32767||event.y<-32768||event.y>32767)))return 0;
    try {
        std::lock_guard lock(channel->mutex);if(channel->cancelled)return 0;
        if(event.kind==1&&!channel->events.empty()&&channel->events.back().kind==1)channel->events.back()=event;
        else {if(channel->events.size()>=256)return 0;channel->events.push_back(event);}
        channel->ready.notify_one();return 1;
    }catch(...){return 0;}
}
int wc_input_wait(WCInputChannel *channel,WCInputEvent *event,uint32_t milliseconds) {
    if(!channel||!event||milliseconds>30000)return -1;
    std::unique_lock lock(channel->mutex);
    if(!channel->ready.wait_for(lock,std::chrono::milliseconds(milliseconds),[&]{return channel->cancelled||!channel->events.empty();}))return 0;
    if(channel->cancelled)return -1;
    *event=channel->events.front();channel->events.pop_front();return 1;
}

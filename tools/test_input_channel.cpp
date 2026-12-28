#include "InputChannel.h"
#include <cassert>
#include <thread>
#include <future>
#include <chrono>
#include <cstdio>
int main() {
    auto *channel=wc_input_create();assert(channel);WCInputEvent out{};
    assert(wc_input_wait(channel,&out,0)==0);
    assert(!wc_input_send(channel,{0,0,0,0})&&!wc_input_send(channel,{4,0x10000,0,0})&&!wc_input_send(channel,{5,256,0,0}));
    assert(!wc_input_send(channel,{2,0,INT32_MAX,0}));
    for(int i=0;i<1000;++i)assert(wc_input_send(channel,{1,0,i,i}));
    assert(wc_input_wait(channel,&out,0)==1&&out.kind==1&&out.x==999);
    for(unsigned i=0;i<256;++i)assert(wc_input_send(channel,{4,i,0,0}));
    assert(!wc_input_send(channel,{4,257,0,0}));
    for(unsigned i=0;i<256;++i)assert(wc_input_wait(channel,&out,0)==1&&out.value==i);
    std::promise<void> entered;auto ready=entered.get_future();wc_input_retain(channel);
    std::thread worker([&]{entered.set_value();assert(wc_input_wait(channel,&out,30000)==-1);wc_input_release(channel);});
    ready.wait();auto start=std::chrono::steady_clock::now();wc_input_cancel(channel);worker.join();
    assert(std::chrono::steady_clock::now()-start<std::chrono::seconds(1));assert(!wc_input_send(channel,{4,1,0,0}));wc_input_release(channel);
    std::puts("Input channel: validation, capacity, move coalescing, ordered text, cross-thread cancellation and retained lifetime passed");
}

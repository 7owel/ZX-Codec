// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../common/workers.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <limits>
#include <mutex>
#include <thread>

namespace zx_tile {
// The owning reader or writer participates as worker zero.
class WorkPool {
    struct Batch {
        std::atomic<size_t> next{0};
        size_t count;
        virtual void item(unsigned worker,size_t index)=0;
        std::array<size_t,zx::worker_limit> failed;
        std::array<std::exception_ptr,zx::worker_limit> errors;
        explicit Batch(size_t n):count(n){failed.fill(SIZE_MAX);}
        void consume(unsigned worker){
            for(;;){
                size_t i=next.fetch_add(1,std::memory_order_relaxed);
                if(i>=count)return;
                try{item(worker,i);}
                catch(...){failed[worker]=i;errors[worker]=std::current_exception();return;}
            }
        }
    };
    std::array<std::thread,zx::worker_limit-1> workers;
    std::mutex mutex;
    std::condition_variable start,done;
    uint64_t generation=0;
    unsigned used=0,remaining=0;
    bool stop=false;
    Batch* job=nullptr;
    void loop(unsigned id,uint64_t seen){
        std::unique_lock lock(mutex);
        for(;;){
            start.wait(lock,[&]{return stop || seen!=generation;});
            if(stop)return;
            seen=generation;
            if(id>=used)continue;
            auto* batch=job;
            lock.unlock();batch->consume(id);lock.lock();
            if(--remaining==0)done.notify_one();
        }
    }
public:
    ~WorkPool(){
        {std::lock_guard lock(mutex);stop=true;}
        start.notify_all();
        for(auto& t:workers)if(t.joinable())t.join();
    }
    template<class F> void run(unsigned threads,size_t n,F&& fn){
        struct Work final:Batch {
            F& f;
            Work(size_t n,F& fn):Batch(n),f(fn){}
            void item(unsigned id,size_t i)override{f(id,i);}
        } batch(n,fn);
        {
            std::lock_guard lock(mutex);
            for(unsigned i=1;i<threads;++i)if(!workers[i-1].joinable())
                workers[i-1]=std::thread(&WorkPool::loop,this,i,generation);
            used=threads;remaining=used-1;job=&batch;++generation;
        }
        start.notify_all();
        batch.consume(0);
        {
            std::unique_lock lock(mutex);
            done.wait(lock,[&]{return remaining==0;});
            job=nullptr;
        }
        auto first=std::min_element(batch.failed.begin(),batch.failed.begin()+threads);
        if(*first!=SIZE_MAX)std::rethrow_exception(batch.errors[first-batch.failed.begin()]);
    }
};
}

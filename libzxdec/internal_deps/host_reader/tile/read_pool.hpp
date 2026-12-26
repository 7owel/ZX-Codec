// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <limits>
#include <mutex>
#include <thread>
#include <vector>

// A reader has a single caller. That caller participates as worker zero.
class ReadPool {
    static constexpr size_t worker_limit=64;
    struct Batch {
        std::atomic<size_t> next{0};
        size_t count;
        virtual void item(unsigned worker,size_t index)=0;
        std::array<size_t,worker_limit> failed;
        std::array<std::exception_ptr,worker_limit> errors;
        Batch(size_t n,unsigned threads):next(threads),count(n){failed.fill(SIZE_MAX);}
        void consume(unsigned worker){
            size_t i=worker;
            try{
                for(;i<count;i=next.fetch_add(1,std::memory_order_relaxed))item(worker,i);
            }catch(...){failed[worker]=i;errors[worker]=std::current_exception();}
        }
    };
    std::array<std::thread,3> workers;
    std::vector<std::thread> extra_workers;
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
    ~ReadPool(){
        {std::lock_guard lock(mutex);stop=true;}
        start.notify_all();
        for(auto& t:workers)if(t.joinable())t.join();
        for(auto& t:extra_workers)if(t.joinable())t.join();
    }
    template<class F> void run(unsigned threads,size_t n,F&& fn,uint64_t* created=nullptr){
        struct Work final:Batch {
            F& f;
            Work(size_t n,unsigned threads,F& fn):Batch(n,threads),f(fn){}
            void item(unsigned id,size_t i)override{f(id,i);}
        } batch(n,threads,fn);
        {
            std::lock_guard lock(mutex);
            if(workers.size()+extra_workers.size()<threads-1)extra_workers.resize(threads-1-workers.size());
            for(unsigned i=1;i<threads;++i){
                auto& worker=i<=workers.size()?workers[i-1]:extra_workers[i-1-workers.size()];
                if(!worker.joinable()){
                    worker=std::thread(&ReadPool::loop,this,i,generation);
                    if(created)++*created;
                }
            }
            used=threads;remaining=used-1;job=&batch;++generation;
        }
        start.notify_all();
        batch.consume(0);
        {
            std::unique_lock lock(mutex);
            done.wait(lock,[&]{return remaining==0;});
            job=nullptr;
        }
        const auto first=std::min_element(batch.failed.begin(),batch.failed.begin()+threads);
        if(*first!=SIZE_MAX)std::rethrow_exception(batch.errors[first-batch.failed.begin()]);
    }
};

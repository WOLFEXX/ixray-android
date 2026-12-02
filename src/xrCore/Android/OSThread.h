#pragma once
#include <pthread.h>
#include <chrono>
#include <thread>
#include <sched.h>
#include <semaphore.h>

using ThreadID = pthread_t;
using ProcessID = pid_t;

inline void Sleep(size_t Time) { std::this_thread::sleep_for(std::chrono::milliseconds(Time)); }

namespace Platform
{
    inline unsigned int GetCoresCount() { return std::thread::hardware_concurrency(); }
    inline ThreadID GetCurrentThread() { return pthread_self(); }
    inline size_t GetThreadId(ThreadID ID) { return (size_t)ID; }
    inline void SetThreadName(const char* name) { pthread_setname_np(pthread_self(), name); }
    inline long AtomicCompareExchange(long* ptr, long expected, long desired) { return __sync_val_compare_and_swap(ptr, expected, desired); }

    inline void SetCurrentThreadHighPriority()
    {
        pthread_t thread = pthread_self();
        sched_param sch_params;
        sch_params.sched_priority = sched_get_priority_max(SCHED_FIFO);
        if (pthread_setschedparam(thread, SCHED_FIFO, &sch_params) != 0) nice(-10);
    }

    inline void SetCurrentThreadNormalPriority()
    {
        pthread_t this_thread = pthread_self();
        sched_param params; int policy;
        if (pthread_getschedparam(this_thread, &policy, &params) == 0) {
            params.sched_priority = params.sched_priority - 1;
            pthread_setschedparam(this_thread, policy, &params);
        }
    }

    inline ProcessID GetCurrentProcessId() { return getpid(); }
    inline void WaitForSingleObject(ThreadID ID) { pthread_join(ID, nullptr); }
}

class xrCriticalSection
{
    pthread_mutex_t mutex;
public:
    xrCriticalSection() {
        pthread_mutexattr_t attr; pthread_mutexattr_init(&attr);
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        pthread_mutex_init(&mutex, &attr); pthread_mutexattr_destroy(&attr);
    }
    ~xrCriticalSection() { pthread_mutex_destroy(&mutex); }
    void Enter() { pthread_mutex_lock(&mutex); }
    void Leave() { pthread_mutex_unlock(&mutex); }
    pthread_mutex_t* native_handle() { return &mutex; }
};

class xrConditionVariable
{
    pthread_cond_t cond;
public:
    xrConditionVariable() { pthread_cond_init(&cond, nullptr); }
    ~xrConditionVariable() { pthread_cond_destroy(&cond); }
    void Wait(xrCriticalSection& cs) { pthread_cond_wait(&cond, cs.native_handle()); }
    template<typename Predicate> void Wait(xrCriticalSection& cs, Predicate pred) { while (!pred()) pthread_cond_wait(&cond, cs.native_handle()); }
    bool WaitFor(xrCriticalSection& cs, std::chrono::milliseconds timeout) {
        struct timespec ts; auto now = std::chrono::system_clock::now(); auto timeout_time = now + timeout;
        ts.tv_sec = std::chrono::duration_cast<std::chrono::seconds>(timeout_time.time_since_epoch()).count();
        ts.tv_nsec = std::chrono::duration_cast<std::chrono::nanoseconds>(timeout_time.time_since_epoch()).count() % 1000000000;
        return pthread_cond_timedwait(&cond, cs.native_handle(), &ts) == 0;
    }
    void NotifyOne() { pthread_cond_signal(&cond); }
    void NotifyAll() { pthread_cond_broadcast(&cond); }
};

class xrSemaphore
{
    sem_t sem;
public:
    xrSemaphore(int initial = 0) { sem_init(&sem, 0, initial); }
    ~xrSemaphore() { sem_destroy(&sem); }
    void Acquire() { sem_wait(&sem); }
    bool TryAcquire() { return sem_trywait(&sem) == 0; }
    template<typename Rep, typename Period> bool WaitFor(std::chrono::duration<Rep, Period> timeout) {
        struct timespec ts; auto now = std::chrono::system_clock::now(); auto timeout_time = now + timeout;
        ts.tv_sec = std::chrono::duration_cast<std::chrono::seconds>(timeout_time.time_since_epoch()).count();
        ts.tv_nsec = std::chrono::duration_cast<std::chrono::nanoseconds>(timeout_time.time_since_epoch()).count() % 1000000000;
        return sem_timedwait(&sem, &ts) == 0;
    }
    void Release() { sem_post(&sem); }
};

class xrThread
{
    pthread_t thread_id; bool joined = false;
public:
    template<typename Func, typename... Args> explicit xrThread(Func&& f, Args&&... args) {
        auto task = std::make_shared<std::packaged_task<void()>>(std::bind(std::forward<Func>(f), std::forward<Args>(args)...));
        pthread_create(&thread_id, nullptr, [](void* arg) -> void* { auto t = static_cast<std::shared_ptr<std::packaged_task<void()>>*>(arg); (*(*t))(); delete t; return nullptr; }, new std::shared_ptr<std::packaged_task<void()>>(task));
    }
    ~xrThread() { if (!joined && thread_id) pthread_detach(thread_id); }
    void Join() { if (!joined) { pthread_join(thread_id, nullptr); joined = true; } }
    void Detach() { if (!joined) { pthread_detach(thread_id); joined = true; } }
    pthread_t native_handle() const { return thread_id; }
};

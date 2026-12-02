#pragma once
#include <pthread.h>
#include <chrono>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <semaphore>
#include <atomic>
#include <functional>
#include <memory>

namespace AndroidThreading {
    using ThreadID = pthread_t;
    inline ThreadID GetCurrentThreadID() { return pthread_self(); }
    inline void Sleep(std::chrono::milliseconds d) { std::this_thread::sleep_for(d); }
    inline void SleepMs(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
    inline void Yield() { std::this_thread::yield(); }
    enum class ThreadPriority { Low, Normal, High, Critical };
    inline bool SetThreadPriority(ThreadPriority p) {
        int policy = SCHED_OTHER; sched_param param = {0};
        switch (p) {
            case ThreadPriority::Low: param.sched_priority = 0; break;
            case ThreadPriority::Normal: param.sched_priority = 0; break;
            case ThreadPriority::High: policy = SCHED_FIFO; param.sched_priority = sched_get_priority_min(SCHED_FIFO) + 1; break;
            case ThreadPriority::Critical: policy = SCHED_FIFO; param.sched_priority = sched_get_priority_max(SCHED_FIFO); break;
        }
        return pthread_setschedparam(pthread_self(), policy, &param) == 0;
    }
    inline ThreadPriority GetThreadPriority() {
        int policy = 0; sched_param param = {0}; pthread_t t = pthread_self();
        if (pthread_getschedparam(t, &policy, &param) != 0) return ThreadPriority::Normal;
        if (policy == SCHED_FIFO || policy == SCHED_RR) {
            int max_p = sched_get_priority_max(policy), min_p = sched_get_priority_min(policy), range = max_p - min_p;
            if (param.sched_priority >= min_p + range * 3 / 4) return ThreadPriority::Critical;
            if (param.sched_priority >= min_p + range / 2) return ThreadPriority::High;
            return ThreadPriority::Normal;
        }
        return ThreadPriority::Normal;
    }
    class Mutex {
        pthread_mutex_t m_mutex;
    public:
        Mutex() { pthread_mutexattr_t attr; pthread_mutexattr_init(&attr); pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE); pthread_mutex_init(&m_mutex, &attr); pthread_mutexattr_destroy(&attr); }
        ~Mutex() { pthread_mutex_destroy(&m_mutex); }
        Mutex(const Mutex&) = delete; Mutex& operator=(const Mutex&) = delete;
        void Lock() { pthread_mutex_lock(&m_mutex); } void Unlock() { pthread_mutex_unlock(&m_mutex); }
        bool TryLock() { return pthread_mutex_trylock(&m_mutex) == 0; }
        pthread_mutex_t* NativeHandle() { return &m_mutex; }
    };
    class LockGuard { Mutex& m_mutex; public: explicit LockGuard(Mutex& m) : m_mutex(m) { m_mutex.Lock(); } ~LockGuard() { m_mutex.Unlock(); } LockGuard(const LockGuard&) = delete; LockGuard& operator=(const LockGuard&) = delete; };
    class ConditionVariable {
        pthread_cond_t m_cond;
    public:
        ConditionVariable() { pthread_cond_init(&m_cond, nullptr); }
        ~ConditionVariable() { pthread_cond_destroy(&m_cond); }
        ConditionVariable(const ConditionVariable&) = delete; ConditionVariable& operator=(const ConditionVariable&) = delete;
        void Wait(Mutex& m) { pthread_cond_wait(&m_cond, m.NativeHandle()); }
        template<typename Predicate> void Wait(Mutex& m, Predicate pred) { while (!pred()) pthread_cond_wait(&m_cond, m.NativeHandle()); }
        template<typename Rep, typename Period> bool WaitFor(Mutex& m, std::chrono::duration<Rep, Period> t) {
            auto now = std::chrono::system_clock::now(), deadline = now + t; struct timespec ts;
            ts.tv_sec = std::chrono::duration_cast<std::chrono::seconds>(deadline.time_since_epoch()).count();
            ts.tv_nsec = std::chrono::duration_cast<std::chrono::nanoseconds>(deadline.time_since_epoch()).count() % 1000000000;
            return pthread_cond_timedwait(&m_cond, m.NativeHandle(), &ts) == 0;
        }
        void NotifyOne() { pthread_cond_signal(&m_cond); } void NotifyAll() { pthread_cond_broadcast(&m_cond); }
    };
    class Semaphore { std::counting_semaphore<INT_MAX> m_sem; public: explicit Semaphore(int i = 0) : m_sem(i) {} void Acquire() { m_sem.acquire(); } bool TryAcquire() { return m_sem.try_acquire(); } template<typename Rep, typename Period> bool WaitFor(std::chrono::duration<Rep, Period> t) { return m_sem.try_acquire_until(std::chrono::system_clock::now() + t); } void Release() { m_sem.release(); } void Release(int c) { m_sem.release(c); } };
    template<typename T> class Atomic {
        std::atomic<T> m_value;
    public: Atomic() = default; explicit Atomic(T v) : m_value(v) {} T Load(std::memory_order o = std::memory_order_seq_cst) const { return m_value.load(o); } void Store(T v, std::memory_order o = std::memory_order_seq_cst) { m_value.store(v, o); } T Exchange(T v, std::memory_order o = std::memory_order_seq_cst) { return m_value.exchange(v, o); } bool CompareExchangeStrong(T& e, T d, std::memory_order s = std::memory_order_seq_cst, std::memory_order f = std::memory_order_seq_cst) { return m_value.compare_exchange_strong(e, d, s, f); } T FetchAdd(T v, std::memory_order o = std::memory_order_seq_cst) { return m_value.fetch_add(v, o); } T FetchSub(T v, std::memory_order o = std::memory_order_seq_cst) { return m_value.fetch_sub(v, o); } operator T() const { return Load(); } Atomic& operator=(T v) { Store(v); return *this; } };
    class Thread {
        pthread_t m_thread = 0; bool m_joined = false, m_detached = false;
    public: Thread() = default; template<typename Func, typename... Args> explicit Thread(Func&& f, Args&&... args) { auto task = std::make_shared<std::packaged_task<void()>>(std::bind(std::forward<Func>(f), std::forward<Args>(args)...)); pthread_create(&m_thread, nullptr, [](void* arg) -> void* { auto t = static_cast<std::shared_ptr<std::packaged_task<void()>>*>(arg); (*(*t))(); delete t; return nullptr; }, new std::shared_ptr<std::packaged_task<void()>>(task)); }
        Thread(Thread&& o) noexcept : m_thread(o.m_thread), m_joined(o.m_joined), m_detached(o.m_detached) { o.m_thread = 0; o.m_joined = o.m_detached = true; }
        Thread& operator=(Thread&& o) noexcept { if (this != &o) { if (m_thread && !m_joined && !m_detached) pthread_detach(m_thread); m_thread = o.m_thread; m_joined = o.m_joined; m_detached = o.m_detached; o.m_thread = 0; o.m_joined = o.m_detached = true; } return *this; }
        ~Thread() { if (m_thread && !m_joined && !m_detached) pthread_detach(m_thread); }
        void Join() { if (m_thread && !m_joined && !m_detached) { pthread_join(m_thread, nullptr); m_joined = true; } }
        void Detach() { if (m_thread && !m_joined && !m_detached) { pthread_detach(m_thread); m_detached = true; } }
        ThreadID NativeHandle() const { return m_thread; }
        bool Joinable() const { return m_thread && !m_joined && !m_detached; }
    };
    class ThreadPool {
        std::vector<Thread> m_workers; std::queue<std::function<void()>> m_tasks; Mutex m_queue_mutex; ConditionVariable m_condition; std::atomic<bool> m_stop{false};
    public: explicit ThreadPool(size_t n = 0) { if (n == 0) { n = std::thread::hardware_concurrency(); if (n == 0) n = 4; } m_workers.reserve(n); for (size_t i = 0; i < n; ++i) m_workers.emplace_back([this]{ WorkerLoop(); }); }
        ~ThreadPool() { { LockGuard lock(m_queue_mutex); m_stop = true; } m_condition.NotifyAll(); for (auto& w : m_workers) if (w.Joinable()) w.Join(); }
        template<typename Func, typename... Args> auto Enqueue(Func&& f, Args&&... args) -> std::future<decltype(f(args...))> { using R = decltype(f(args...)); auto task = std::make_shared<std::packaged_task<R()>>(std::bind(std::forward<Func>(f), std::forward<Args>(args)...)); std::future<R> res = task->get_future(); { LockGuard lock(m_queue_mutex); if (m_stop) throw std::runtime_error("ThreadPool stopped"); m_tasks.emplace([task](){ (*task)(); }); } m_condition.NotifyOne(); return res; }
    private: void WorkerLoop() { while (true) { std::function<void()> task; { LockGuard lock(m_queue_mutex); m_condition.Wait(m_queue_mutex, [this]{ return m_stop || !m_tasks.empty(); }); if (m_stop && m_tasks.empty()) return; task = std::move(m_tasks.front()); m_tasks.pop(); } task(); } }
    template<typename T> class ThreadLocal {
        pthread_key_t m_key; std::function<void(T*)> m_destructor;
    public: ThreadLocal(std::function<void(T*)> d = nullptr) : m_destructor(std::move(d)) { pthread_key_create(&m_key, [](void* p){ if (p) { auto self = (ThreadLocal*)p; if (self->m_destructor) self->m_destructor((T*)pthread_getspecific(self->m_key)); } }); } ~ThreadLocal() { pthread_key_delete(m_key); } T* Get() const { return (T*)pthread_getspecific(m_key); } void Set(T* v) { pthread_setspecific(m_key, v); } T& operator*() { return *Get(); } T* operator->() { return Get(); } };
    inline size_t HardwareConcurrency() { return std::thread::hardware_concurrency(); }
    inline void SetThreadName(const char* n) { if (n) pthread_setname_np(pthread_self(), n); }
    inline std::string GetThreadName() { char n[16] = {0}; pthread_getname_np(pthread_self(), n, sizeof(n)); return std::string(n); }
}
namespace Platform {
    using ThreadID = AndroidThreading::ThreadID;
    using Mutex = AndroidThreading::Mutex;
    using LockGuard = AndroidThreading::LockGuard;
    using ConditionVariable = AndroidThreading::ConditionVariable;
    using Semaphore = AndroidThreading::Semaphore;
    using Thread = AndroidThreading::Thread;
    using ThreadPool = AndroidThreading::ThreadPool;
    inline ThreadID GetCurrentThread() { return AndroidThreading::GetCurrentThreadID(); }
    inline void Sleep(size_t ms) { AndroidThreading::SleepMs(ms); }
    inline void Yield() { AndroidThreading::Yield(); }
    inline size_t HardwareConcurrency() { return AndroidThreading::HardwareConcurrency(); }
}

#pragma once

#include <Windows.h>

namespace Byte
{
    class WinMutex
    {
    public:

        constexpr WinMutex() = default;

        WinMutex(const WinMutex&) = delete;
        WinMutex& operator=(const WinMutex&) = delete;

        void lock()      { AcquireSRWLockExclusive(&srw_); }
        void unlock()    { ReleaseSRWLockExclusive(&srw_); }
        bool try_lock()  { return TryAcquireSRWLockExclusive(&srw_) != 0; }

    private:
        SRWLOCK srw_ = SRWLOCK_INIT;
    };

    class WinRecursiveMutex
    {
    public:
        constexpr WinRecursiveMutex() = default;

        WinRecursiveMutex(const WinRecursiveMutex&) = delete;
        WinRecursiveMutex& operator=(const WinRecursiveMutex&) = delete;

        void lock()
        {
            const DWORD tid = GetCurrentThreadId();

            if (InterlockedCompareExchange(&owner_, 0, 0) == (LONG)tid)
            {
                depth_++;
                return;
            }

            AcquireSRWLockExclusive(&srw_);
            InterlockedExchange(&owner_, (LONG)tid);
            depth_ = 1;
        }

        void unlock()
        {

            if (depth_ <= 0)
                return;
            if (--depth_ > 0)
                return;

            InterlockedExchange(&owner_, 0);
            ReleaseSRWLockExclusive(&srw_);
        }

        bool try_lock()
        {
            const DWORD tid = GetCurrentThreadId();

            if (InterlockedCompareExchange(&owner_, 0, 0) == (LONG)tid)
            {
                depth_++;
                return true;
            }

            if (!TryAcquireSRWLockExclusive(&srw_))
                return false;

            InterlockedExchange(&owner_, (LONG)tid);
            depth_ = 1;
            return true;
        }

    private:
        SRWLOCK       srw_   = SRWLOCK_INIT;
        volatile LONG owner_ = 0;
        int           depth_ = 0;
    };
}

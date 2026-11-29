#pragma once

#include <Windows.h>

template<typename T>
struct vmval1
{
private:
    T Storage;

public:
    operator const T() const
    {
        return (T)((uintptr_t)Storage - (uintptr_t)this);
    }

    void operator=(const T& Value)
    {
        Storage = (T)((uintptr_t)Value + (uintptr_t)this);
    }

    const T operator->() const
    {
        return operator const T();
    }

    T Get() const
    {
        return operator const T();
    }

    void Set(const T& Value)
    {
        operator=(Value);
    }
};

template<typename T>
struct vmval2
{
private:
    T Storage;

public:
    operator const T() const
    {
        return (T)((uintptr_t)this - (uintptr_t)Storage);
    }

    void operator=(const T& Value)
    {
        Storage = (T)((uintptr_t)this - (uintptr_t)Value);
    }

    const T operator->() const
    {
        return operator const T();
    }

    T Get() const
    {
        return operator const T();
    }

    void Set(const T& Value)
    {
        operator=(Value);
    }
};

template<typename T>
struct vmval3
{
private:
    T Storage;

public:
    operator const T() const
    {
        return (T)((uintptr_t)this ^ (uintptr_t)Storage);
    }

    void operator=(const T& Value)
    {
        Storage = (T)((uintptr_t)Value ^ (uintptr_t)this);
    }

    const T operator->() const
    {
        return operator const T();
    }

    T Get() const
    {
        return operator const T();
    }

    void Set(const T& Value)
    {
        operator=(Value);
    }
};

template<typename T>
struct vmval4
{
private:
    T Storage;

public:
    operator const T() const
    {
        return (T)((uintptr_t)this + (uintptr_t)Storage);
    }

    void operator=(const T& Value)
    {
        Storage = (T)((uintptr_t)Value - (uintptr_t)this);
    }

    const T operator->() const
    {
        return operator const T();
    }

    T Get() const
    {
        return operator const T();
    }

    void Set(const T& Value)
    {
        operator=(Value);
    }
};

// 2026-11-03  Roblox 0.746.0.7461264 (version-4dcf516fd7214b1c)
// 7 vmval encoding macros flipped from 745. See Reference/746_PORT_DELTA.md.
#define CLOSURE_CONT_ENC vmval4      // 746: was vmval3 in 745
#define LSTATE_STACKSIZE_ENC vmval1  // 746: was vmval2 in 745
#define PROTO_ABSLINEINFO_ENC vmval4 // unchanged
#define PROTO_DEBUGINSN_ENC vmval4   // 746: was vmval3 in 745
#define PROTO_DEBUGNAME_ENC vmval4   // 746: was vmval3 in 745
#define PROTO_LINEINFO_ENC vmval3    // unchanged
#define PROTO_LOCVARS_ENC vmval2     // 746: was vmval3 in 745
#define PROTO_SOURCE_ENC vmval1      // unchanged
#define PROTO_TYPEINFO_ENC vmval4    // 746: was vmval2 in 745
#define PROTO_UPVALUES_ENC vmval4    // unchanged
#define PROTO_USERDATA_ENC vmval3    // 746: was vmval1 in 745
#define TSTRING_HASH_ENC vmval2      // unchanged
#define UDATA_META_ENC vmval2        // unchanged

#include "ARMJIT_Global.h"
#include "ARMJIT_Memory.h"
#include "Platform.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

#include <stdio.h>
#include <stdint.h>

#include <mutex>

#if defined(_WIN32) && defined(MELONDS_UWP)
#include <vector>
#endif

namespace melonDS
{

namespace ARMJIT_Global
{

std::mutex globalMutex;

#if defined(_WIN32) && defined(MELONDS_UWP)
// UWP cannot make the static data section executable. Code slices come from
// CreateFileMappingFromApp, which only grants executable protection when the
// package declares the codeGeneration capability.
struct CodeMapping { void* Ptr; HANDLE Mapping; void* Write; };
static std::vector<CodeMapping> CodeMappings;
static bool CodeGenAvailable = false;

bool IsCodeGenAvailable()
{
    return CodeGenAvailable;
}
#endif

#if defined(__APPLE__) && defined(__aarch64__)
#define APPLE_AARCH64
#endif

#if !defined(APPLE_AARCH64) && !defined(__NetBSD__) && !defined(__OpenBSD__)
// UWP uses dynamic executable mappings only. A 128 MB static array in the DLL
// would be wasteful (and can prevent the DLL from loading on a phone).
#if defined(MELONDS_UWP)
static constexpr size_t NumCodeMemSlices = 0;
#else
static constexpr size_t NumCodeMemSlices = 4;
#endif
static constexpr size_t CodeMemoryAlignedSize = NumCodeMemSlices * CodeMemorySliceSize;

// I haven't heard of pages larger than 16 KB
u8 CodeMemory[CodeMemoryAlignedSize + 16*1024];

u32 AvailableCodeMemSlices = (1 << NumCodeMemSlices) - 1;

u8* GetAlignedCodeMemoryStart()
{
    return reinterpret_cast<u8*>((reinterpret_cast<intptr_t>(CodeMemory) + (16*1024-1)) & ~static_cast<intptr_t>(16*1024-1));
}
#endif

int RefCounter = 0;

void* AllocateCodeMem()
{
    std::lock_guard guard(globalMutex);

#if !defined(MELONDS_UWP) && !defined(APPLE_AARCH64) && !defined(__NetBSD__) && !defined(__OpenBSD__)
    if (AvailableCodeMemSlices)
    {
        int slice = __builtin_ctz(AvailableCodeMemSlices);
        AvailableCodeMemSlices &= ~(1 << slice);
        //printf("allocating slice %d\n", slice);
        return &GetAlignedCodeMemoryStart()[slice * CodeMemorySliceSize];
    }
#endif

    // allocate
#if defined(_WIN32) && defined(MELONDS_UWP)
    HANDLE mapping = CreateFileMappingFromApp(INVALID_HANDLE_VALUE, nullptr,
        PAGE_EXECUTE_READWRITE, CodeMemorySliceSize, nullptr);
    if (!mapping)
    {
        Platform::Log(Platform::Error, "UWP JIT: CreateFileMappingFromApp failed (%lu, slice %u KB), falling back to interpreter", GetLastError(), (unsigned)(CodeMemorySliceSize/1024));
        return nullptr;
    }
    // Try the documented view-access combinations in order and log every rejection,
    // so the device log shows which one (if any) this OS accepts.
    static const DWORD viewAccess[] = {
        FILE_MAP_WRITE | FILE_MAP_EXECUTE,
        FILE_MAP_READ | FILE_MAP_WRITE | FILE_MAP_EXECUTE,
        FILE_MAP_EXECUTE,
    };
    void* ptr = nullptr;
    for (DWORD access : viewAccess)
    {
        ptr = MapViewOfFileFromApp(mapping, access, 0, CodeMemorySliceSize);
        if (ptr)
            break;
        DWORD err = GetLastError();
        Platform::Log(Platform::Error, "UWP JIT: MapViewOfFileFromApp(access 0x%lx) failed (%lu)", (unsigned long)access, (unsigned long)err);
    }
    if (!ptr)
    {
        Platform::Log(Platform::Error, "UWP JIT: no view access mode accepted, falling back to interpreter");
        CloseHandle(mapping);
        return nullptr;
    }
    // The compiler writes instructions through a second, writable view of the same
    // memory, and the CPU runs them through the executable view.
    void* wptr = nullptr;
    static const DWORD writeAccess[] = { FILE_MAP_WRITE, FILE_MAP_READ | FILE_MAP_WRITE };
    for (DWORD access : writeAccess)
    {
        wptr = MapViewOfFileFromApp(mapping, access, 0, CodeMemorySliceSize);
        if (wptr)
            break;
        DWORD err = GetLastError();
        Platform::Log(Platform::Error, "UWP JIT: writable view (access 0x%lx) failed (%lu)", (unsigned long)access, (unsigned long)err);
    }
    if (!wptr)
    {
        Platform::Log(Platform::Error, "UWP JIT: no writable view of code memory; JIT disabled");
        UnmapViewOfFile(ptr);
        CloseHandle(mapping);
        return nullptr;
    }
    CodeMappings.push_back({ptr, mapping, wptr});
    CodeGenAvailable = true;
    return ptr;
#elif defined(_WIN32)
    return VirtualAlloc(nullptr, CodeMemorySliceSize, MEM_RESERVE|MEM_COMMIT, PAGE_EXECUTE_READWRITE);
#elif defined(APPLE_AARCH64)
    return mmap(NULL, CodeMemorySliceSize, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT,-1, 0);
#elif defined(__NetBSD__)
    return mmap(nullptr, CodeMemorySliceSize, PROT_MPROTECT(PROT_READ | PROT_WRITE | PROT_EXEC), MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#else
    //printf("mmaping...\n");
    return mmap(nullptr, CodeMemorySliceSize, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#endif
}

void* CodeWriteAlias(void* codeMem)
{
#if defined(_WIN32) && defined(MELONDS_UWP)
    std::lock_guard guard(globalMutex);
    for (const auto& m : CodeMappings)
    {
        if (m.Ptr == codeMem)
            return m.Write;
    }
    return nullptr;
#else
    return codeMem;
#endif
}

void FreeCodeMem(void* codeMem)
{
    std::lock_guard guard(globalMutex);

#if defined(_WIN32) && defined(MELONDS_UWP)
    for (auto it = CodeMappings.begin(); it != CodeMappings.end(); ++it)
    {
        if (it->Ptr == codeMem)
        {
            UnmapViewOfFile(it->Write);
            UnmapViewOfFile(codeMem);
            CloseHandle(it->Mapping);
            CodeMappings.erase(it);
            return;
        }
    }
#endif

#if !defined(MELONDS_UWP) && !defined(APPLE_AARCH64) && !defined(__NetBSD__) && !defined(__OpenBSD__)
    for (int i = 0; i < NumCodeMemSlices; i++)
    {
        if (codeMem == &GetAlignedCodeMemoryStart()[CodeMemorySliceSize * i])
        {
            //printf("freeing slice\n");
            AvailableCodeMemSlices |= 1 << i;
            return;
        }
    }
#endif

#if defined(_WIN32) && !defined(MELONDS_UWP)
    VirtualFree(codeMem, CodeMemorySliceSize, MEM_RELEASE|MEM_DECOMMIT);
#elif !defined(_WIN32)
    munmap(codeMem, CodeMemorySliceSize);
#endif
}

void Init()
{
    std::lock_guard guard(globalMutex);

    RefCounter++;
    if (RefCounter == 1)
    {
        #if defined(_WIN32) && defined(MELONDS_UWP)
            // UWP: code memory is executable per-slice; no static array to protect.
        #elif defined(_WIN32) && !defined(MELONDS_UWP)
            DWORD dummy;
            VirtualProtect(GetAlignedCodeMemoryStart(), CodeMemoryAlignedSize, PAGE_EXECUTE_READWRITE, &dummy);
        #elif defined(APPLE_AARCH64) || defined(__NetBSD__) || defined(__OpenBSD__)
            // Apple aarch64 always uses dynamic allocation
        #else
            mprotect(GetAlignedCodeMemoryStart(), CodeMemoryAlignedSize, PROT_EXEC | PROT_READ | PROT_WRITE);
        #endif

        ARMJIT_Memory::RegisterFaultHandler();
    }
}

void DeInit()
{
    std::lock_guard guard(globalMutex);

    RefCounter--;
    if (RefCounter == 0)
    {
        ARMJIT_Memory::UnregisterFaultHandler();
    }
}

}

}

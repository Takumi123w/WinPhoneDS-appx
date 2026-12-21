// Platform layer for melonDS on Windows 10 Mobile (UWP). Uses only UWP-allowed Win32 APIs.
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <functional>
#include "Platform.h"
#include "BridgeState.h"

namespace melonDS::Platform
{

struct FileHandle { HANDLE h; bool append; };
struct Thread { HANDLE h; std::function<void()> fn; };
struct Semaphore { HANDLE h; };
struct Mutex { CRITICAL_SECTION cs; };
struct DynamicLibrary { int unused; };
struct AACDecoder { int unused; };

static std::string g_dataDir;

static std::wstring ToWide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring w(n - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}

static FileHandle* OpenWide(const std::wstring& wpath, FileMode mode)
{
    DWORD access = 0;
    if (mode & Read) access |= GENERIC_READ;
    if (mode & Write) access |= GENERIC_WRITE;
    if (access == 0) return nullptr;

    DWORD disp;
    if (mode & Write)
    {
        if (mode & NoCreate) disp = OPEN_EXISTING;
        else if (mode & Preserve) disp = OPEN_ALWAYS;
        else disp = CREATE_ALWAYS;
    }
    else
    {
        disp = OPEN_EXISTING;
    }

    HANDLE h = CreateFile2(wpath.c_str(), access, FILE_SHARE_READ, disp, nullptr);
    if (h == INVALID_HANDLE_VALUE) return nullptr;

    auto* f = new FileHandle{h, (mode & Append) != 0};
    if (f->append)
    {
        LARGE_INTEGER zero{};
        SetFilePointerEx(h, zero, nullptr, FILE_END);
    }
    return f;
}

std::string GetLocalFilePath(const std::string& filename)
{
    return g_dataDir + "\\" + filename;
}

FileHandle* OpenFile(const std::string& path, FileMode mode)
{
    return OpenWide(ToWide(path), mode);
}

FileHandle* OpenLocalFile(const std::string& path, FileMode mode)
{
    return OpenFile(GetLocalFilePath(path), mode);
}

bool FileExists(const std::string& name)
{
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(ToWide(name).c_str(), GetFileExInfoStandard, &data)) return false;
    return !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool LocalFileExists(const std::string& name)
{
    return FileExists(GetLocalFilePath(name));
}

bool CheckFileWritable(const std::string& filepath)
{
    FileHandle* f = OpenFile(filepath, static_cast<FileMode>(Write | NoCreate | Preserve));
    if (!f) return false;
    CloseFile(f);
    return true;
}

bool CheckLocalFileWritable(const std::string& filepath)
{
    return CheckFileWritable(GetLocalFilePath(filepath));
}

bool CloseFile(FileHandle* file)
{
    if (!file) return false;
    bool ok = CloseHandle(file->h) != 0;
    delete file;
    return ok;
}

u64 FilePosition(FileHandle* file)
{
    LARGE_INTEGER zero{}, pos{};
    SetFilePointerEx(file->h, zero, &pos, FILE_CURRENT);
    return static_cast<u64>(pos.QuadPart);
}

bool FileSeek(FileHandle* file, s64 offset, FileSeekOrigin origin)
{
    DWORD method = FILE_BEGIN;
    if (origin == FileSeekOrigin::Current) method = FILE_CURRENT;
    else if (origin == FileSeekOrigin::End) method = FILE_END;
    LARGE_INTEGER off{};
    off.QuadPart = offset;
    return SetFilePointerEx(file->h, off, nullptr, method) != 0;
}

void FileRewind(FileHandle* file)
{
    FileSeek(file, 0, FileSeekOrigin::Start);
}

u64 FileLength(FileHandle* file)
{
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file->h, &size)) return 0;
    return static_cast<u64>(size.QuadPart);
}

bool IsEndOfFile(FileHandle* file)
{
    return FilePosition(file) >= FileLength(file);
}

bool FileReadLine(char* str, int count, FileHandle* file)
{
    int i = 0;
    while (i < count - 1)
    {
        char c;
        DWORD got = 0;
        if (!ReadFile(file->h, &c, 1, &got, nullptr) || got == 0) break;
        str[i++] = c;
        if (c == '\n') break;
    }
    str[i] = '\0';
    return i > 0;
}

u64 FileRead(void* data, u64 size, u64 count, FileHandle* file)
{
    DWORD want = static_cast<DWORD>(size * count);
    DWORD got = 0;
    if (!ReadFile(file->h, data, want, &got, nullptr)) return 0;
    return size ? got / size : 0;
}

bool FileFlush(FileHandle* file)
{
    return FlushFileBuffers(file->h) != 0;
}

u64 FileWrite(const void* data, u64 size, u64 count, FileHandle* file)
{
    DWORD want = static_cast<DWORD>(size * count);
    DWORD wrote = 0;
    if (!WriteFile(file->h, data, want, &wrote, nullptr)) return 0;
    return size ? wrote / size : 0;
}

u64 FileWriteFormatted(FileHandle* file, const char* fmt, ...)
{
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (n <= 0) return 0;
    if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
    return FileWrite(buf, 1, n, file);
}

void Log(LogLevel level, const char* fmt, ...)
{
    if (level == Debug) return;

    char msg[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    static const char* const names[] = {"DBG", "INF", "WRN", "ERR"};
    const char* tag = ((int)level >= 0 && (int)level <= 3) ? names[(int)level] : "???";

    char line[1200];
    SYSTEMTIME st;
    GetLocalTime(&st);
    snprintf(line, sizeof(line), "%02u:%02u:%02u.%03u [core %s] %s\r\n",
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, tag, msg);

    OutputDebugStringA(line);

    // Persist to app storage so the app can copy it out (see "Copy emulator log").
    if (!g_dataDir.empty())
    {
        std::string path = g_dataDir + "\\native.log";
        FILE* f = nullptr;
        if (fopen_s(&f, path.c_str(), "a") == 0 && f)
        {
            fputs(line, f);
            fclose(f);
        }
    }
}

Thread* Thread_Create(std::function<void()> func)
{
    auto* t = new Thread{nullptr, std::move(func)};
    t->h = CreateThread(nullptr, 0,
        [](LPVOID p) -> DWORD { static_cast<Thread*>(p)->fn(); return 0; },
        t, 0, nullptr);
    return t;
}

void Thread_Free(Thread* thread)
{
    if (!thread) return;
    if (thread->h) CloseHandle(thread->h);
    delete thread;
}

void Thread_Wait(Thread* thread)
{
    if (thread && thread->h) WaitForSingleObjectEx(thread->h, INFINITE, FALSE);
}

Semaphore* Semaphore_Create()
{
    return new Semaphore{CreateSemaphoreExW(nullptr, 0, 0x7fffffff, nullptr, 0, SEMAPHORE_ALL_ACCESS)};
}

void Semaphore_Free(Semaphore* sema)
{
    if (!sema) return;
    CloseHandle(sema->h);
    delete sema;
}

void Semaphore_Reset(Semaphore* sema)
{
    while (WaitForSingleObjectEx(sema->h, 0, FALSE) == WAIT_OBJECT_0) {}
}

void Semaphore_Wait(Semaphore* sema)
{
    WaitForSingleObjectEx(sema->h, INFINITE, FALSE);
}

bool Semaphore_TryWait(Semaphore* sema, int timeout_ms)
{
    return WaitForSingleObjectEx(sema->h, (DWORD)timeout_ms, FALSE) == WAIT_OBJECT_0;
}

void Semaphore_Post(Semaphore* sema, int count)
{
    ReleaseSemaphore(sema->h, count, nullptr);
}

Mutex* Mutex_Create()
{
    auto* m = new Mutex{};
    InitializeCriticalSectionEx(&m->cs, 0, 0);
    return m;
}

void Mutex_Free(Mutex* mutex)
{
    if (!mutex) return;
    DeleteCriticalSection(&mutex->cs);
    delete mutex;
}

void Mutex_Lock(Mutex* mutex) { EnterCriticalSection(&mutex->cs); }
void Mutex_Unlock(Mutex* mutex) { LeaveCriticalSection(&mutex->cs); }
bool Mutex_TryLock(Mutex* mutex) { return TryEnterCriticalSection(&mutex->cs) != 0; }

void Sleep(u64 usecs)
{
    ::Sleep((DWORD)(usecs / 1000));
}

u64 GetMSCount()
{
    return GetTickCount64();
}

u64 GetUSCount()
{
    LARGE_INTEGER freq{}, now{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return (u64)((double)now.QuadPart * 1000000.0 / (double)freq.QuadPart);
}

// Persist the cartridge's save RAM into the app's local folder. The core hands us
// the whole buffer plus the changed range; rewriting the whole file is simple and
// cheap enough at the rate DS games write saves.
void WriteNDSSave(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen, void* userdata)
{
    if (g_dataDir.empty() || !savedata || savelen == 0) return;
    std::string path = g_dataDir + "\\" + BridgeState::SaveName + ".sav";
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") == 0 && f)
    {
        fwrite(savedata, 1, savelen, f);
        fclose(f);
    }
}
void WriteGBASave(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen, void* userdata) {}
void WriteFirmware(const Firmware& firmware, u32 writeoffset, u32 writelen, void* userdata) {}
void WriteDateTime(int year, int month, int day, int hour, int minute, int second, void* userdata) {}

void SignalStop(StopReason reason, void* userdata) {}

// Multiplayer, networking, camera, microphone, AAC, addons and dynamic libraries are not
// supported in this build. These stubs keep the core linking.
void MP_Begin(void* userdata) {}
void MP_End(void* userdata) {}
int MP_SendPacket(u8* data, int len, u64 timestamp, void* userdata) { return 0; }
int MP_RecvPacket(u8* data, u64* timestamp, void* userdata) { return 0; }
int MP_SendCmd(u8* data, int len, u64 timestamp, void* userdata) { return 0; }
int MP_SendReply(u8* data, int len, u64 timestamp, u16 aid, void* userdata) { return 0; }
int MP_SendAck(u8* data, int len, u64 timestamp, void* userdata) { return 0; }
int MP_RecvHostPacket(u8* data, u64* timestamp, void* userdata) { return 0; }
u16 MP_RecvReplies(u8* data, u64 timestamp, u16 aidmask, void* userdata) { return 0; }
int Net_SendPacket(u8* data, int len, void* userdata) { return 0; }
int Net_RecvPacket(u8* data, void* userdata) { return 0; }
void Camera_Start(int num, void* userdata) {}
void Camera_Stop(int num, void* userdata) {}
void Camera_CaptureFrame(int num, u32* frame, int width, int height, bool yuv, void* userdata) {}
void Mic_Start(void* userdata) {}
void Mic_Stop(void* userdata) {}
int Mic_ReadInput(s16* data, int maxlength, void* userdata) { return 0; }
AACDecoder* AAC_Init() { return nullptr; }
void AAC_DeInit(AACDecoder* dec) {}
bool AAC_Configure(AACDecoder* dec, int frequency, int channels) { return false; }
bool AAC_DecodeFrame(AACDecoder* dec, const void* input, int inputlen, void* output, int outputlen) { return false; }
bool Addon_KeyDown(KeyType type, void* userdata) { return false; }
void Addon_RumbleStart(u32 len, void* userdata) {}
void Addon_RumbleStop(void* userdata) {}
float Addon_MotionQuery(MotionQueryType type, void* userdata) { return 0.0f; }
DynamicLibrary* DynamicLibrary_Load(const char* lib) { return nullptr; }
void DynamicLibrary_Unload(DynamicLibrary* lib) {}
void* DynamicLibrary_LoadFunction(DynamicLibrary* lib, const char* name) { return nullptr; }

} // namespace melonDS::Platform

// Called by the app before booting a game: the app's local data folder (no trailing slash).
extern "C" __declspec(dllexport) void mel_set_data_dir(const char* dir)
{
    melonDS::Platform::g_dataDir = dir ? dir : "";
    if (!melonDS::Platform::g_dataDir.empty())
    {
        std::string path = melonDS::Platform::g_dataDir + "\\native.log";
        FILE* f = nullptr;
        if (fopen_s(&f, path.c_str(), "w") == 0 && f)
        {
            fprintf(f, "melonDS native log (new session)\r\n");
            fclose(f);
        }
    }
}

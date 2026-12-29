#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>

typedef int BOOL;
typedef uint32_t DWORD, UINT, ULONG;
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef int32_t LONG;
typedef int16_t SHORT;
typedef int INT;
typedef uint64_t ULONG_PTR, SIZE_T, UINT64, ULONGLONG, DWORD64;
typedef int64_t LONG_PTR, INT64, LONGLONG;
typedef intptr_t LPARAM;
typedef uintptr_t WPARAM;
typedef void *LPVOID, *HANDLE, *HWND, *HMODULE, *HINSTANCE, *HDC, *HBITMAP, *HGDIOBJ, *PVOID;
typedef const void* LPCVOID;
typedef const wchar_t* LPCWSTR;
typedef wchar_t* LPWSTR;
typedef const char* LPCSTR;
typedef void (*FARPROC)();
typedef uint32_t COLORREF;
typedef union { struct { DWORD LowPart; LONG HighPart; }; LONGLONG QuadPart; } LARGE_INTEGER;
typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME;
typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { LONG x, y; } POINT;
typedef struct {
    PVOID BaseAddress, AllocationBase;
    DWORD AllocationProtect;
    SIZE_T RegionSize;
    DWORD State, Protect, Type;
} MEMORY_BASIC_INFORMATION;

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define WINAPI
#define APIENTRY
#define CALLBACK
#undef __fastcall
#undef __stdcall
#define __fastcall
#define __stdcall
#ifndef __declspec
#define __declspec(x)
#endif
#define MAX_PATH 260
#define DLL_PROCESS_ATTACH 1
#define DLL_PROCESS_DETACH 0
#define CP_UTF8 65001
#define ERROR_SUCCESS 0u
#define ERROR_ALREADY_EXISTS 183u
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define MOVEFILE_COPY_ALLOWED 2
#ifndef MAX_PATH
#define MAX_PATH 260
#endif
typedef enum { GetFileExInfoStandard, GetFileExMaxInfoLevel } GET_FILEEX_INFO_LEVELS;
typedef struct {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;
typedef struct {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
    wchar_t cFileName[MAX_PATH], cAlternateFileName[14];
} WIN32_FIND_DATAW;
#define FILE_ATTRIBUTE_DIRECTORY 0x10u
#define FILE_ATTRIBUTE_NORMAL 0x80u
#define MOVEFILE_REPLACE_EXISTING 1u
#define MEM_COMMIT 0x1000u
#define MEM_RESERVE 0x2000u
#define MEM_RELEASE 0x8000u
#define PAGE_NOACCESS 0x01u
#define PAGE_READONLY 0x02u
#define PAGE_READWRITE 0x04u
#define PAGE_WRITECOPY 0x08u
#define PAGE_EXECUTE 0x10u
#define PAGE_EXECUTE_READ 0x20u
#define PAGE_EXECUTE_READWRITE 0x40u
#define PAGE_EXECUTE_WRITECOPY 0x80u
#define PAGE_GUARD 0x100u
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 4u
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 2u
#define STACK_SIZE_PARAM_IS_A_RESERVATION 0x10000u
#define LOWORD(v) ((WORD)((uintptr_t)(v) & 0xffff))
#define HIWORD(v) ((WORD)((uintptr_t)(v) >> 16 & 0xffff))
#define _TRUNCATE ((size_t)-1)
#define _stricmp strcasecmp
#define _strnicmp strncasecmp

#define VK_LBUTTON 0x01
#define VK_RBUTTON 0x02
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_PRIOR 0x21
#define VK_NEXT 0x22
#define VK_END 0x23
#define VK_HOME 0x24
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_INSERT 0x2D
#define VK_DELETE 0x2E
#define VK_F1 0x70
#define VK_F4 0x73
#define VK_LSHIFT 0xA0
#define VK_RSHIFT 0xA1
#define VK_LCONTROL 0xA2
#define VK_LMENU 0xA4
#define VK_OEM_PERIOD 0xBE
#define VK_MBUTTON 0x04
#define VK_XBUTTON1 0x05
#define VK_XBUTTON2 0x06
#define VK_CLEAR 0x0C
#define VK_PAUSE 0x13
#define VK_CAPITAL 0x14
#define VK_SNAPSHOT 0x2C
#define VK_LWIN 0x5B
#define VK_RWIN 0x5C
#define VK_APPS 0x5D
#define VK_NUMPAD0 0x60
#define VK_NUMPAD1 0x61
#define VK_NUMPAD2 0x62
#define VK_NUMPAD3 0x63
#define VK_NUMPAD4 0x64
#define VK_NUMPAD5 0x65
#define VK_NUMPAD6 0x66
#define VK_NUMPAD7 0x67
#define VK_NUMPAD8 0x68
#define VK_NUMPAD9 0x69
#define VK_MULTIPLY 0x6A
#define VK_ADD 0x6B
#define VK_SEPARATOR 0x6C
#define VK_SUBTRACT 0x6D
#define VK_DECIMAL 0x6E
#define VK_DIVIDE 0x6F
#define VK_F2 0x71
#define VK_F3 0x72
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76
#define VK_F8 0x77
#define VK_F9 0x78
#define VK_F10 0x79
#define VK_F11 0x7A
#define VK_F12 0x7B
#define VK_F13 0x7C
#define VK_F14 0x7D
#define VK_F15 0x7E
#define VK_F16 0x7F
#define VK_F17 0x80
#define VK_F18 0x81
#define VK_F19 0x82
#define VK_F20 0x83
#define VK_F21 0x84
#define VK_F22 0x85
#define VK_F23 0x86
#define VK_F24 0x87
#define VK_NUMLOCK 0x90
#define VK_SCROLL 0x91
#define VK_RCONTROL 0xA3
#define VK_RMENU 0xA5
#define VK_OEM_1 0xBA
#define VK_OEM_PLUS 0xBB
#define VK_OEM_COMMA 0xBC
#define VK_OEM_MINUS 0xBD
#define VK_OEM_2 0xBF
#define VK_OEM_3 0xC0
#define VK_OEM_4 0xDB
#define VK_OEM_5 0xDC
#define VK_OEM_6 0xDD
#define VK_OEM_7 0xDE
#define VK_OEM_8 0xDF
#define VK_OEM_102 0xE2
#define VK_PROCESSKEY 0xE5
#define VK_PACKET 0xE7

#include <stdlib.h>
#define _atoi64 atoll
typedef int32_t HRESULT;
#define S_OK 0
#define E_FAIL ((HRESULT)0x80004005)
#define SUCCEEDED(h) ((HRESULT)(h) >= 0)
#define FAILED(h) ((HRESULT)(h) < 0)

extern "C" {
DWORD GetLastError();
HMODULE GetModuleHandleW(LPCWSTR name);
BOOL GetModuleHandleExW(DWORD flags, LPCWSTR name, HMODULE* out);
DWORD GetModuleFileNameW(HMODULE m, LPWSTR out, DWORD cap);
FARPROC GetProcAddress(HMODULE m, LPCSTR name);
HMODULE LoadLibraryW(LPCWSTR name);
BOOL FreeLibrary(HMODULE m);
[[noreturn]] void FreeLibraryAndExitThread(HMODULE m, DWORD code);
BOOL DisableThreadLibraryCalls(HMODULE m);

HANDLE GetCurrentProcess();
DWORD GetCurrentProcessId();
DWORD GetCurrentThreadId();
BOOL GetProcessTimes(HANDLE p, FILETIME* start, FILETIME* exit, FILETIME* kernel, FILETIME* user);
HANDLE CreateThread(void* attr, SIZE_T stack, DWORD (*fn)(void*), void* arg, DWORD flags, DWORD* id);
BOOL CloseHandle(HANDLE h);
BOOL ReadProcessMemory(HANDLE p, LPCVOID from, void* to, SIZE_T n, SIZE_T* got);
SIZE_T VirtualQuery(LPCVOID p, MEMORY_BASIC_INFORMATION* out, SIZE_T n);

ULONGLONG GetTickCount64();
BOOL QueryPerformanceFrequency(LARGE_INTEGER* out);
BOOL QueryPerformanceCounter(LARGE_INTEGER* out);

DWORD GetFileAttributesW(LPCWSTR path);
BOOL CreateDirectoryW(LPCWSTR path, void* attr);
BOOL DeleteFileW(LPCWSTR path);
BOOL MoveFileW(LPCWSTR from, LPCWSTR to);
BOOL MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags);
DWORD GetTickCount();
LONG CompareFileTime(const FILETIME* a, const FILETIME* b);
int _wcsnicmp(const wchar_t* a, const wchar_t* b, size_t n);
BOOL GetFileAttributesExW(LPCWSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID out);
HANDLE FindFirstFileW(LPCWSTR pattern, WIN32_FIND_DATAW* out);
BOOL FindNextFileW(HANDLE search, WIN32_FIND_DATAW* out);
BOOL FindClose(HANDLE search);
BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL fail_if_exists);
FILE* _wfopen(LPCWSTR path, LPCWSTR mode);

int WideCharToMultiByte(UINT cp, DWORD flags, LPCWSTR in, int n, char* out, int cap, LPCSTR def, BOOL* used);
int MultiByteToWideChar(UINT cp, DWORD flags, LPCSTR in, int n, LPWSTR out, int cap);

SHORT GetAsyncKeyState(int vk);
SHORT GetKeyState(int vk);
HWND GetForegroundWindow();
DWORD GetWindowThreadProcessId(HWND w, DWORD* pid);
BOOL GetClientRect(HWND w, RECT* out);
}
#include "windows_none.h"

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef int BOOL;
typedef unsigned long DWORD;
typedef unsigned int UINT;
typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef long LONG;
typedef short SHORT;
typedef void* LPVOID;
typedef void* HANDLE;
typedef void* HWND;
typedef void* HMODULE;
typedef long long INT64;
typedef long long* PINT64;
typedef unsigned long long UINT64;
typedef int (*FARPROC)();

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

#define APIENTRY
#define WINAPI
#define CALLBACK
#define MAX_PATH 260

#ifdef __cplusplus
}
#endif

#define DLL_PROCESS_ATTACH 1
#define DLL_PROCESS_DETACH 0

#ifndef __try
#define __try if (true)
#define __except(filter) else if (false)
#endif
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_SEARCH 0

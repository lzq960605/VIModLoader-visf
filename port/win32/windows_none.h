#pragma once

typedef HANDLE HKEY, HMONITOR;
typedef BOOL (*WNDENUMPROC)(HWND, LPARAM);
typedef struct { DWORD cbSize; RECT rcMonitor, rcWork; DWORD dwFlags; } MONITORINFO;
typedef struct {
    DWORD cbSize, flags;
    HWND hwndActive, hwndFocus, hwndCapture, hwndMenuOwner, hwndMoveSize, hwndCaret;
    RECT rcCaret;
} GUITHREADINFO;

#define HKEY_CURRENT_USER ((HKEY)(uintptr_t)0x80000001u)
#define HKEY_LOCAL_MACHINE ((HKEY)(uintptr_t)0x80000002u)
#define KEY_QUERY_VALUE 1
#define KEY_SET_VALUE 2
#define KEY_READ 0x20019
#define REG_SZ 1
#define REG_DWORD 4
#ifndef ERROR_SUCCESS
#define ERROR_SUCCESS 0
#endif
#define GW_OWNER 4
#define GWL_STYLE (-16)
#define GWL_EXSTYLE (-20)
#define GWLP_WNDPROC (-4)
#define GWLP_USERDATA (-21)
#define WS_EX_TRANSPARENT 0x20
#define WS_EX_TOOLWINDOW 0x80
#define WS_EX_LAYERED 0x80000
#define WS_EX_NOACTIVATE 0x8000000
#define MONITOR_DEFAULTTONULL 0
#define MONITOR_DEFAULTTOPRIMARY 1
#define MONITOR_DEFAULTTONEAREST 2
#define WDA_NONE 0
#define WDA_MONITOR 1
#define WDA_EXCLUDEFROMCAPTURE 0x11

inline LONG RegOpenKeyExA(HKEY, LPCSTR, DWORD, DWORD, HKEY*) { return 2; }
inline LONG RegOpenKeyExW(HKEY, LPCWSTR, DWORD, DWORD, HKEY*) { return 2; }
inline LONG RegCreateKeyExA(HKEY, LPCSTR, DWORD, LPWSTR, DWORD, DWORD, void*, HKEY*, DWORD*) { return 5; }
inline LONG RegQueryValueExA(HKEY, LPCSTR, DWORD*, DWORD*, BYTE*, DWORD*) { return 2; }
inline LONG RegQueryValueExW(HKEY, LPCWSTR, DWORD*, DWORD*, BYTE*, DWORD*) { return 2; }
inline LONG RegSetValueExA(HKEY, LPCSTR, DWORD, DWORD, const BYTE*, DWORD) { return 5; }
inline LONG RegCloseKey(HKEY) { return 0; }

inline char vp_overlay_window;
inline BOOL IsWindow(HWND w) { return w == &vp_overlay_window; }
inline BOOL IsWindowVisible(HWND w) { return w == &vp_overlay_window; }
inline BOOL EnumWindows(WNDENUMPROC each, LPARAM user) { return each(&vp_overlay_window, user); }
inline HWND GetWindow(HWND, UINT) { return nullptr; }
inline HWND FindWindowW(LPCWSTR, LPCWSTR) { return nullptr; }
inline int GetClassNameW(HWND w, LPWSTR out, int n) {
    const wchar_t* const name = w == &vp_overlay_window ? L"ViceHookOverlay" : L"";
    int i = 0;
    for (; i + 1 < n && name[i]; i++) out[i] = name[i];
    if (n > 0) out[i] = 0;
    return i;
}
inline int GetWindowTextW(HWND, LPWSTR out, int n) { return n > 0 ? (out[0] = 0) : 0; }
inline BOOL GetWindowRect(HWND, RECT*) { return 0; }
inline LONG GetWindowLongW(HWND, int) { return 0; }
inline LONG_PTR GetWindowLongPtrW(HWND, int) { return 0; }
inline LONG_PTR SetWindowLongPtrW(HWND, int, LONG_PTR) { return 0; }
inline BOOL GetWindowDisplayAffinity(HWND, DWORD*) { return 0; }
inline BOOL SetWindowDisplayAffinity(HWND, DWORD) { return 0; }
inline BOOL GetGUIThreadInfo(DWORD, GUITHREADINFO*) { return 0; }
inline HMONITOR MonitorFromWindow(HWND, DWORD) { return nullptr; }
inline BOOL GetMonitorInfoW(HMONITOR, MONITORINFO*) { return 0; }
inline DWORD GetEnvironmentVariableA(LPCSTR, char*, DWORD) { return 0; }
inline DWORD GetEnvironmentVariableW(LPCWSTR, LPWSTR, DWORD) { return 0; }

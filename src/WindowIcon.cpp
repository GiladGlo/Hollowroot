#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

void ApplyWindowIcon(void* handle) {
    HWND hwnd = static_cast<HWND>(handle);
    const HANDLE small = LoadImageW(GetModuleHandleW(nullptr), L"GLFW_ICON", IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                    GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    const HANDLE large = LoadImageW(GetModuleHandleW(nullptr), L"GLFW_ICON", IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                    GetSystemMetrics(SM_CYICON), LR_SHARED);
    if (small) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(small));
    if (large) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(large));
}
#endif

/*
 * HoaxTimer - System Tray Timer
 *
 * Version History:
 * v1.0  - Initial working version. Window without title bar, custom close button,
 *         tray icon with cycling H/M/S, color thresholds.
 * v1.01 - Added initial window positioning directly above the system tray.
 *         Modified Reset button: sets timer to 00:25:00, orange threshold to 10, red to 5.
 * v1.02 - Removed startup tray balloon notification.
 *         Fixed timer end logic: display reaches 00:00:00 before alarm sound and notification.
 * v1.03 - Improved tray icon text clarity: increased icon size to 256x256.
 * v1.04 - Significantly increased font size in tray icon for better visibility.
 * v1.05 - Fixed tray icon text rendering: replaced DrawTextW with TextOutW.
 * v1.06 - Dynamic tray icon display: hides hours when < 1h, hides minutes when < 1min.
 *         Added version status bar at the bottom of the window.
 * v1.07 - Added custom app icon: white "H" letter on black background.
 * v1.08 - Added smiley face icon shown after timer completes.
 * v1.09 - Added smile animation with 5 frames.
 * v1.10 - Fixed eyes visibility.
 * v1.11 - Fixed compilation error: WM_SET_FONT -> WM_SETFONT.
 * v1.12 - Made eyes HUGE.
 * v1.13 - Rewrote icon creation using 32-bit ARGB.
 * v1.14 - Fixed icon creation: using 24-bit DIB.
 * v1.15 - Removed smiley. After timer completes, tray icon animates with rainbow colors.
 * v1.16 - Added .ico file generation for file explorer.
 * v1.17 - Rainbow animation now changes color of letter "H" on black background.
 *         All edit fields now use bold font.
 */

#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <math.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")

#define WM_TRAYICON (WM_USER + 100)
#define ID_TIMER     100
#define ID_ANIM_TIMER 101
#define ID_TRAY      1000
#define IDM_SHOW     1001
#define IDM_EXIT     1002
#define IDM_TRAY_SETTINGS 1003

#define ID_BTN_START 1
#define ID_BTN_PAUSE 2
#define ID_BTN_STOP  3
#define ID_BTN_RESET 4
#define ID_BTN_CLOSE 5

#define APP_VERSION L"v1.17"
#define RAINBOW_FRAMES 12

typedef struct {
    HWND hWnd;
    HWND hEditHour, hEditMin, hEditSec;
    HWND hEditOrange, hEditRed;
    HWND hDisplay;
    HWND hStatusBar;
    NOTIFYICONDATAW nid;
    HICON hAppIcon;
    HICON hRainbowIcons[RAINBOW_FRAMES];
    int currentRainbowFrame;
    HICON hIcon;
    int remaining;
    int running;
    int paused;
    int orange_threshold;
    int red_threshold;
    int cycle;
    int comp_count;
    int comp_types[3];
    int comp_colors[3];
} AppState;

AppState state = {0};

#define COLOR_BLACK    RGB(0,0,0)
#define COLOR_ORANGE   RGB(255,165,0)
#define COLOR_RED      RGB(255,0,0)
#define COLOR_LINE_RED    RGB(255,0,0)
#define COLOR_LINE_GREEN  RGB(0,255,0)
#define COLOR_LINE_BLUE   RGB(0,0,255)

LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
void UpdateTrayIcon(int seconds);
void UpdateDisplay(int seconds);
void StartTimer();
void StopTimer();
void ResetTimer();
void Alarm();
void CreateTrayIcon();
void DestroyTrayIcon();
void ShowContextMenu(HWND hWnd);
HICON CreateIconFromText(const wchar_t* text, COLORREF textColor, COLORREF lineColor);
HICON CreateAppIcon();
HICON CreateRainbowHIcon(int frameIndex);
void ShowExistingWindow();
void GenerateIcoFile(const wchar_t* filename);

// v1.17: HSB to RGB conversion
static void HSBtoRGB(float h, float s, float b, BYTE* r, BYTE* g, BYTE* bl) {
    float c = b * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = b - c;
    float r1, g1, b1;
    if (h < 60) { r1 = c; g1 = x; b1 = 0; }
    else if (h < 120) { r1 = x; g1 = c; b1 = 0; }
    else if (h < 180) { r1 = 0; g1 = c; b1 = x; }
    else if (h < 240) { r1 = 0; g1 = x; b1 = c; }
    else if (h < 300) { r1 = x; g1 = 0; b1 = c; }
    else { r1 = c; g1 = 0; b1 = x; }
    *r = (BYTE)((r1 + m) * 255);
    *g = (BYTE)((g1 + m) * 255);
    *bl = (BYTE)((b1 + m) * 255);
}

// v1.17: Иконка с цветной буквой H на черном фоне
HICON CreateRainbowHIcon(int frameIndex) {
    int size = 256;
    HDC hdc = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdc);
    HBITMAP hBitmap = CreateCompatibleBitmap(hdc, size, size);
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, hBitmap);

    // Черный фон
    RECT rect = {0, 0, size, size};
    HBRUSH hBrushBlack = CreateSolidBrush(RGB(0,0,0));
    FillRect(hdcMem, &rect, hBrushBlack);
    DeleteObject(hBrushBlack);

    // Вычисляем цвет радуги для этого кадра
    float hue = (float)frameIndex * (360.0f / RAINBOW_FRAMES);
    BYTE r, g, b;
    HSBtoRGB(hue, 1.0f, 1.0f, &r, &g, &b);
    COLORREF rainbowColor = RGB(r, g, b);

    // Рисуем букву H цветным шрифтом
    LOGFONTW lf = {0};
    lf.lfHeight = -200;
    lf.lfWeight = FW_BOLD;
    lf.lfQuality = ANTIALIASED_QUALITY;
    lf.lfCharSet = DEFAULT_CHARSET;
    wcscpy(lf.lfFaceName, L"Arial");
    HFONT hFont = CreateFontIndirectW(&lf);
    HFONT hOldFont = (HFONT)SelectObject(hdcMem, hFont);

    SetBkMode(hdcMem, TRANSPARENT);
    SetTextColor(hdcMem, rainbowColor);
    
    const wchar_t* text = L"H";
    SIZE sz;
    GetTextExtentPoint32W(hdcMem, text, 1, &sz);
    
    int x = (size - sz.cx) / 2;
    int y = (size - sz.cy) / 2;
    
    TextOutW(hdcMem, x, y, text, 1);

    SelectObject(hdcMem, hOldFont);
    SelectObject(hdcMem, hOldBitmap);
    DeleteObject(hFont);

    // Маска (все черное = все непрозрачное)
    HBITMAP hMask = CreateBitmap(size, size, 1, 1, NULL);
    HDC hdcMask = CreateCompatibleDC(hdc);
    HBITMAP hOldMask = (HBITMAP)SelectObject(hdcMask, hMask);
    PatBlt(hdcMask, 0, 0, size, size, BLACKNESS);
    SelectObject(hdcMask, hOldMask);
    DeleteDC(hdcMask);

    ICONINFO ii = {0};
    ii.fIcon = TRUE;
    ii.hbmColor = hBitmap;
    ii.hbmMask = hMask;

    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hMask);
    DeleteObject(hBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdc);

    return hIcon;
}

HICON CreateAppIcon() {
    int size = 256;
    HDC hdc = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdc);
    HBITMAP hBitmap = CreateCompatibleBitmap(hdc, size, size);
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, hBitmap);

    RECT rect = {0, 0, size, size};
    HBRUSH hBrushBlack = CreateSolidBrush(RGB(0,0,0));
    FillRect(hdcMem, &rect, hBrushBlack);
    DeleteObject(hBrushBlack);

    LOGFONTW lf = {0};
    lf.lfHeight = -200;
    lf.lfWeight = FW_BOLD;
    lf.lfQuality = ANTIALIASED_QUALITY;
    lf.lfCharSet = DEFAULT_CHARSET;
    wcscpy(lf.lfFaceName, L"Arial");
    HFONT hFont = CreateFontIndirectW(&lf);
    HFONT hOldFont = (HFONT)SelectObject(hdcMem, hFont);

    SetBkMode(hdcMem, TRANSPARENT);
    SetTextColor(hdcMem, RGB(255,255,255));
    
    const wchar_t* text = L"H";
    SIZE sz;
    GetTextExtentPoint32W(hdcMem, text, 1, &sz);
    
    int x = (size - sz.cx) / 2;
    int y = (size - sz.cy) / 2;
    
    TextOutW(hdcMem, x, y, text, 1);

    SelectObject(hdcMem, hOldFont);
    SelectObject(hdcMem, hOldBitmap);
    DeleteObject(hFont);

    HBITMAP hMask = CreateBitmap(size, size, 1, 1, NULL);
    HDC hdcMask = CreateCompatibleDC(hdc);
    HBITMAP hOldMask = (HBITMAP)SelectObject(hdcMask, hMask);
    PatBlt(hdcMask, 0, 0, size, size, BLACKNESS);
    SelectObject(hdcMask, hOldMask);
    DeleteDC(hdcMask);

    ICONINFO ii = {0};
    ii.fIcon = TRUE;
    ii.hbmColor = hBitmap;
    ii.hbmMask = hMask;

    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hMask);
    DeleteObject(hBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdc);

    return hIcon;
}

// v1.16: Generate .ico file for file explorer
void GenerateIcoFile(const wchar_t* filename) {
    int size = 256;
    HDC hdc = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdc);
    HBITMAP hBitmap = CreateCompatibleBitmap(hdc, size, size);
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, hBitmap);

    // Черный фон
    RECT rect = {0, 0, size, size};
    HBRUSH hBrushBlack = CreateSolidBrush(RGB(0,0,0));
    FillRect(hdcMem, &rect, hBrushBlack);
    DeleteObject(hBrushBlack);

    // Белая буква H
    LOGFONTW lf = {0};
    lf.lfHeight = -200;
    lf.lfWeight = FW_BOLD;
    lf.lfQuality = ANTIALIASED_QUALITY;
    lf.lfCharSet = DEFAULT_CHARSET;
    wcscpy(lf.lfFaceName, L"Arial");
    HFONT hFont = CreateFontIndirectW(&lf);
    HFONT hOldFont = (HFONT)SelectObject(hdcMem, hFont);

    SetBkMode(hdcMem, TRANSPARENT);
    SetTextColor(hdcMem, RGB(255,255,255));
    
    const wchar_t* text = L"H";
    SIZE sz;
    GetTextExtentPoint32W(hdcMem, text, 1, &sz);
    
    int x = (size - sz.cx) / 2;
    int y = (size - sz.cy) / 2;
    
    TextOutW(hdcMem, x, y, text, 1);

    SelectObject(hdcMem, hOldFont);
    DeleteObject(hFont);

    // Получаем пиксели
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    BYTE* pixels = (BYTE*)malloc(size * size * 4);
    GetDIBits(hdc, hBitmap, 0, size, pixels, &bmi, DIB_RGB_COLORS);

    SelectObject(hdcMem, hOldBitmap);
    DeleteObject(hBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdc);

    // Создаем .ico файл
    HANDLE hFile = CreateFileW(filename, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        free(pixels);
        return;
    }

    // ICONDIR
    WORD reserved = 0;
    WORD type = 1;
    WORD count = 1;
    DWORD written;
    WriteFile(hFile, &reserved, 2, &written, NULL);
    WriteFile(hFile, &type, 2, &written, NULL);
    WriteFile(hFile, &count, 2, &written, NULL);

    // ICONDIRENTRY
    BYTE width = 0;
    BYTE height = 0;
    BYTE colorCount = 0;
    BYTE reserved2 = 0;
    WORD planes = 1;
    WORD bitCount = 32;
    DWORD sizeOfData = 40 + size * size * 4 + size * size / 8;
    DWORD offset = 22;

    WriteFile(hFile, &width, 1, &written, NULL);
    WriteFile(hFile, &height, 1, &written, NULL);
    WriteFile(hFile, &colorCount, 1, &written, NULL);
    WriteFile(hFile, &reserved2, 1, &written, NULL);
    WriteFile(hFile, &planes, 2, &written, NULL);
    WriteFile(hFile, &bitCount, 2, &written, NULL);
    WriteFile(hFile, &sizeOfData, 4, &written, NULL);
    WriteFile(hFile, &offset, 4, &written, NULL);

    // BITMAPINFOHEADER
    BITMAPINFOHEADER bih = {0};
    bih.biSize = 40;
    bih.biWidth = size;
    bih.biHeight = size * 2;
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;
    bih.biSizeImage = size * size * 4;

    WriteFile(hFile, &bih, 40, &written, NULL);

    // Пиксели (BGRA)
    WriteFile(hFile, pixels, size * size * 4, &written, NULL);

    // Маска
    BYTE* mask = (BYTE*)calloc(size * size / 8, 1);
    WriteFile(hFile, mask, size * size / 8, &written, NULL);

    free(mask);
    free(pixels);
    CloseHandle(hFile);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"HoaxTimerMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        ShowExistingWindow();
        CloseHandle(hMutex);
        return 0;
    }

    state.hAppIcon = CreateAppIcon();
    
    // v1.17: Создаем кадры радужной анимации (цветная H на черном)
    for (int i = 0; i < RAINBOW_FRAMES; i++) {
        state.hRainbowIcons[i] = CreateRainbowHIcon(i);
    }
    state.currentRainbowFrame = 0;

    // v1.16: Генерируем .ico файл для проводника
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(NULL, exePath, MAX_PATH);
    wchar_t* lastSlash = wcsrchr(exePath, L'\\');
    if (lastSlash) {
        *(lastSlash + 1) = L'\0';
        wcscat(exePath, L"HoaxTimer.ico");
        GenerateIcoFile(exePath);
    }

    MSG msg;
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"HoaxTimerClass";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW+1);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = state.hAppIcon;
    wc.hIconSm = state.hAppIcon;
    if (!RegisterClassExW(&wc)) return 1;

    RECT workArea;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    
    int windowWidth = 300;
    int windowHeight = 290;
    int posX = workArea.right - windowWidth;
    int posY = workArea.bottom - windowHeight;

    HWND hWnd = CreateWindowExW(0, L"HoaxTimerClass", L"HoaxTimer", 
        WS_POPUP | WS_BORDER | WS_VISIBLE,
        posX, posY, windowWidth, windowHeight,
        NULL, NULL, hInstance, NULL);
    if (!hWnd) return 1;

    state.hWnd = hWnd;
    state.orange_threshold = 10 * 60;
    state.red_threshold = 5 * 60;

    HFONT hFontBig = CreateFontW(28,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,0,0,L"Segoe UI");
    // v1.17: Жирный шрифт для полей ввода
    HFONT hFontSmallBold = CreateFontW(16,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,0,0,L"Segoe UI");
    HFONT hFontStatus = CreateFontW(12,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,0,0,L"Segoe UI");

    CreateWindowW(L"BUTTON", L"X", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        270, 5, 20, 20, hWnd, (HMENU)ID_BTN_CLOSE, hInstance, NULL);

    CreateWindowW(L"STATIC", L"HoaxTimer", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 8, 100, 20, hWnd, NULL, hInstance, NULL);

    CreateWindowW(L"STATIC", L"H", WS_CHILD|WS_VISIBLE|SS_CENTER, 10, 35, 35, 20, hWnd, NULL, hInstance, NULL);
    CreateWindowW(L"STATIC", L"M", WS_CHILD|WS_VISIBLE|SS_CENTER, 60, 35, 35, 20, hWnd, NULL, hInstance, NULL);
    CreateWindowW(L"STATIC", L"S", WS_CHILD|WS_VISIBLE|SS_CENTER, 110, 35, 35, 20, hWnd, NULL, hInstance, NULL);

    state.hEditHour = CreateWindowW(L"EDIT", L"0", WS_CHILD|WS_VISIBLE|WS_BORDER|ES_CENTER|ES_NUMBER, 10, 55, 35, 22, hWnd, NULL, hInstance, NULL);
    state.hEditMin = CreateWindowW(L"EDIT", L"25", WS_CHILD|WS_VISIBLE|WS_BORDER|ES_CENTER|ES_NUMBER, 60, 55, 35, 22, hWnd, NULL, hInstance, NULL);
    state.hEditSec = CreateWindowW(L"EDIT", L"0", WS_CHILD|WS_VISIBLE|WS_BORDER|ES_CENTER|ES_NUMBER, 110, 55, 35, 22, hWnd, NULL, hInstance, NULL);

    // v1.17: Применяем жирный шрифт ко всем полям ввода
    SendMessageW(state.hEditHour, WM_SETFONT, (WPARAM)hFontSmallBold, TRUE);
    SendMessageW(state.hEditMin, WM_SETFONT, (WPARAM)hFontSmallBold, TRUE);
    SendMessageW(state.hEditSec, WM_SETFONT, (WPARAM)hFontSmallBold, TRUE);

    HWND lineH = CreateWindowW(L"STATIC", L"", WS_CHILD|WS_VISIBLE|SS_LEFT, 10, 79, 35, 6, hWnd, (HMENU)101, hInstance, NULL);
    HWND lineM = CreateWindowW(L"STATIC", L"", WS_CHILD|WS_VISIBLE|SS_LEFT, 60, 79, 35, 6, hWnd, (HMENU)102, hInstance, NULL);
    HWND lineS = CreateWindowW(L"STATIC", L"", WS_CHILD|WS_VISIBLE|SS_LEFT, 110, 79, 35, 6, hWnd, (HMENU)103, hInstance, NULL);
    SetWindowLongPtrW(lineH, GWLP_USERDATA, 101);
    SetWindowLongPtrW(lineM, GWLP_USERDATA, 102);
    SetWindowLongPtrW(lineS, GWLP_USERDATA, 103);

    state.hDisplay = CreateWindowW(L"STATIC", L"00:25:00", WS_CHILD|WS_VISIBLE|SS_CENTER, 10, 93, 260, 35, hWnd, NULL, hInstance, NULL);
    SendMessageW(state.hDisplay, WM_SETFONT, (WPARAM)hFontBig, TRUE);

    CreateWindowW(L"BUTTON", L"Start", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON, 10, 140, 60, 25, hWnd, (HMENU)ID_BTN_START, hInstance, NULL);
    CreateWindowW(L"BUTTON", L"Pause", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON, 80, 140, 60, 25, hWnd, (HMENU)ID_BTN_PAUSE, hInstance, NULL);
    CreateWindowW(L"BUTTON", L"Stop", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON, 150, 140, 60, 25, hWnd, (HMENU)ID_BTN_STOP, hInstance, NULL);
    CreateWindowW(L"BUTTON", L"Reset", WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON, 220, 140, 60, 25, hWnd, (HMENU)ID_BTN_RESET, hInstance, NULL);

    CreateWindowW(L"STATIC", L"Threshold(m):", WS_CHILD|WS_VISIBLE|SS_LEFT, 10, 180, 80, 20, hWnd, NULL, hInstance, NULL);
    state.hEditOrange = CreateWindowW(L"EDIT", L"10", WS_CHILD|WS_VISIBLE|WS_BORDER|ES_CENTER|ES_NUMBER, 95, 178, 40, 22, hWnd, NULL, hInstance, NULL);
    CreateWindowW(L"STATIC", L">", WS_CHILD|WS_VISIBLE|SS_CENTER, 140, 180, 15, 20, hWnd, NULL, hInstance, NULL);
    state.hEditRed = CreateWindowW(L"EDIT", L"5", WS_CHILD|WS_VISIBLE|WS_BORDER|ES_CENTER|ES_NUMBER, 160, 178, 40, 22, hWnd, NULL, hInstance, NULL);

    // v1.17: Жирный шрифт для пороговых полей
    SendMessageW(state.hEditOrange, WM_SETFONT, (WPARAM)hFontSmallBold, TRUE);
    SendMessageW(state.hEditRed, WM_SETFONT, (WPARAM)hFontSmallBold, TRUE);

    state.hStatusBar = CreateWindowW(L"STATIC", APP_VERSION, 
        WS_CHILD | WS_VISIBLE | SS_CENTER,
        10, 260, 260, 18, hWnd, NULL, hInstance, NULL);
    SendMessageW(state.hStatusBar, WM_SETFONT, (WPARAM)hFontStatus, TRUE);

    CreateTrayIcon();
    UpdateWindow(hWnd);

    state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;

    SetTimer(hWnd, ID_TIMER, 1000, NULL);

    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    DestroyTrayIcon();
    if (state.hAppIcon) DestroyIcon(state.hAppIcon);
    for (int i = 0; i < RAINBOW_FRAMES; i++) {
        if (state.hRainbowIcons[i]) DestroyIcon(state.hRainbowIcons[i]);
    }
    DeleteObject(hFontBig);
    DeleteObject(hFontSmallBold);
    DeleteObject(hFontStatus);
    CloseHandle(hMutex);
    return (int)msg.wParam;
}

void ShowExistingWindow() {
    HWND hWnd = FindWindowW(L"HoaxTimerClass", NULL);
    if (hWnd) {
        if (IsIconic(hWnd)) ShowWindow(hWnd, SW_RESTORE);
        else ShowWindow(hWnd, SW_SHOW);
        SetForegroundWindow(hWnd);
    }
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static HBRUSH hBrushRed = NULL, hBrushGreen = NULL, hBrushBlue = NULL;
    if (!hBrushRed) {
        hBrushRed = CreateSolidBrush(RGB(255,0,0));
        hBrushGreen = CreateSolidBrush(RGB(0,255,0));
        hBrushBlue = CreateSolidBrush(RGB(0,0,255));
    }

    switch (msg) {
        case WM_LBUTTONDOWN:
            ReleaseCapture(); 
            SendMessage(hWnd, WM_NCLBUTTONDOWN, HTCAPTION, 0); 
            return 0;
        
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wParam;
            HWND hStatic = (HWND)lParam;
            LONG_PTR id = GetWindowLongPtrW(hStatic, GWLP_USERDATA);
            if (id == 101) { SetBkMode(hdc, TRANSPARENT); return (LRESULT)hBrushRed; }
            else if (id == 102) { SetBkMode(hdc, TRANSPARENT); return (LRESULT)hBrushGreen; }
            else if (id == 103) { SetBkMode(hdc, TRANSPARENT); return (LRESULT)hBrushBlue; }
            else if (hStatic == state.hStatusBar) {
                SetTextColor(hdc, RGB(128,128,128));
                SetBkMode(hdc, TRANSPARENT);
                return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
            }
            break;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wParam;
            HWND hEdit = (HWND)lParam;
            if (hEdit == state.hEditOrange) {
                SetTextColor(hdc, RGB(255,165,0));
                SetBkColor(hdc, GetSysColor(COLOR_WINDOW));
                return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
            } else if (hEdit == state.hEditRed) {
                SetTextColor(hdc, RGB(255,0,0));
                SetBkColor(hdc, GetSysColor(COLOR_WINDOW));
                return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == ID_BTN_START) StartTimer();
            else if (id == ID_BTN_PAUSE) { if (state.running) state.paused = !state.paused; }
            else if (id == ID_BTN_STOP) StopTimer();
            else if (id == ID_BTN_RESET) ResetTimer();
            else if (id == ID_BTN_CLOSE) {
                ShowWindow(hWnd, SW_HIDE);
            }
            else if (id == IDM_SHOW) {
                ShowWindow(hWnd, SW_RESTORE);
                SetForegroundWindow(hWnd);
            } else if (id == IDM_EXIT) {
                DestroyWindow(hWnd);
            } else if (id == IDM_TRAY_SETTINGS) {
                ShellExecuteW(hWnd, L"open", L"ms-settings:taskbar", NULL, NULL, SW_SHOW);
            }
            break;
        }
        case WM_TIMER: {
            if (wParam == ID_TIMER) {
                if (state.running && !state.paused) {
                    state.remaining--;
                    if (state.remaining <= 0) {
                        state.remaining = 0;
                        state.running = 0;
                        UpdateDisplay(0);
                        UpdateTrayIcon(0);
                        UpdateWindow(state.hWnd); 
                        Alarm();
                    } else {
                        UpdateDisplay(state.remaining);
                        UpdateTrayIcon(state.remaining);
                    }
                }
            }
            else if (wParam == ID_ANIM_TIMER) {
                // v1.17: Радужная анимация буквы H
                if (!state.running && state.remaining == 0) {
                    state.currentRainbowFrame = (state.currentRainbowFrame + 1) % RAINBOW_FRAMES;
                    
                    bool isCommonIcon = false;
                    if (state.nid.hIcon == state.hAppIcon) isCommonIcon = true;
                    for (int i = 0; i < RAINBOW_FRAMES; i++) {
                        if (state.nid.hIcon == state.hRainbowIcons[i]) {
                            isCommonIcon = true;
                            break;
                        }
                    }
                    if (!isCommonIcon && state.nid.hIcon) {
                        DestroyIcon(state.nid.hIcon);
                    }
                    
                    state.nid.hIcon = state.hRainbowIcons[state.currentRainbowFrame];
                    state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
                    Shell_NotifyIconW(NIM_MODIFY, &state.nid);
                }
            }
            break;
        }
        case WM_TRAYICON: {
            if (lParam == WM_RBUTTONUP) ShowContextMenu(hWnd);
            else if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
                ShowWindow(hWnd, SW_RESTORE);
                SetForegroundWindow(hWnd);
            }
            break;
        }
        case WM_DESTROY: {
            KillTimer(hWnd, ID_TIMER);
            KillTimer(hWnd, ID_ANIM_TIMER);
            DestroyTrayIcon();
            if (hBrushRed) DeleteObject(hBrushRed);
            if (hBrushGreen) DeleteObject(hBrushGreen);
            if (hBrushBlue) DeleteObject(hBrushBlue);
            PostQuitMessage(0);
            break;
        }
        default:
            return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    return 0;
}

void CreateTrayIcon() {
    state.nid.cbSize = sizeof(NOTIFYICONDATAW);
    state.nid.hWnd = state.hWnd;
    state.nid.uID = ID_TRAY;
    state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    state.nid.uCallbackMessage = WM_TRAYICON;
    state.nid.hIcon = state.hAppIcon;
    wcscpy(state.nid.szTip, L"HoaxTimer");
    Shell_NotifyIconW(NIM_ADD, &state.nid);
}

void DestroyTrayIcon() {
    Shell_NotifyIconW(NIM_DELETE, &state.nid);
    bool isCommonIcon = false;
    if (state.nid.hIcon == state.hAppIcon) isCommonIcon = true;
    for (int i = 0; i < RAINBOW_FRAMES; i++) {
        if (state.nid.hIcon == state.hRainbowIcons[i]) {
            isCommonIcon = true;
            break;
        }
    }
    if (!isCommonIcon && state.nid.hIcon) {
        DestroyIcon(state.nid.hIcon);
    }
    state.nid.hIcon = NULL;
}

HICON CreateIconFromText(const wchar_t* text, COLORREF textColor, COLORREF lineColor) {
    int size = 256;
    HDC hdc = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdc);
    HBITMAP hBitmap = CreateCompatibleBitmap(hdc, size, size);
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, hBitmap);

    RECT rect = {0, 0, size, size};
    HBRUSH hBrushWhite = CreateSolidBrush(RGB(255,255,255));
    FillRect(hdcMem, &rect, hBrushWhite);
    DeleteObject(hBrushWhite);

    LOGFONTW lf = {0};
    lf.lfHeight = -200;
    lf.lfWeight = FW_BOLD;
    lf.lfQuality = ANTIALIASED_QUALITY;
    lf.lfCharSet = DEFAULT_CHARSET;
    wcscpy(lf.lfFaceName, L"Arial");
    HFONT hFont = CreateFontIndirectW(&lf);
    HFONT hOldFont = (HFONT)SelectObject(hdcMem, hFont);

    SetBkMode(hdcMem, TRANSPARENT);
    SetTextColor(hdcMem, textColor);
    
    SIZE sz;
    GetTextExtentPoint32W(hdcMem, text, wcslen(text), &sz);
    
    int x = (size - sz.cx) / 2;
    int y = (size - 20 - sz.cy) / 2;
    
    TextOutW(hdcMem, x, y, text, wcslen(text));

    RECT lineRect = {0, size - 20, size, size};
    HBRUSH hBrushLine = CreateSolidBrush(lineColor);
    FillRect(hdcMem, &lineRect, hBrushLine);
    DeleteObject(hBrushLine);

    HPEN hPen = CreatePen(PS_SOLID, 2, RGB(0,0,0));
    HPEN hOldPen = (HPEN)SelectObject(hdcMem, hPen);
    HBRUSH hOldBrush = (HBRUSH)SelectObject(hdcMem, GetStockObject(NULL_BRUSH));
    Rectangle(hdcMem, 1, 1, size-1, size-1);
    
    SelectObject(hdcMem, hOldBrush);
    SelectObject(hdcMem, hOldPen);
    SelectObject(hdcMem, hOldFont);
    SelectObject(hdcMem, hOldBitmap);
    DeleteObject(hPen);

    HBITMAP hMask = CreateBitmap(size, size, 1, 1, NULL);
    HDC hdcMask = CreateCompatibleDC(hdc);
    HBITMAP hOldMask = (HBITMAP)SelectObject(hdcMask, hMask);
    PatBlt(hdcMask, 0, 0, size, size, BLACKNESS);
    SelectObject(hdcMask, hOldMask);
    DeleteDC(hdcMask);

    ICONINFO ii = {0};
    ii.fIcon = TRUE;
    ii.hbmColor = hBitmap;
    ii.hbmMask = hMask;

    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hMask);
    DeleteObject(hFont);
    DeleteObject(hBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdc);

    return hIcon;
}

void UpdateTrayIcon(int seconds) {
    if (seconds <= 0) {
        bool isCommonIcon = false;
        if (state.nid.hIcon == state.hAppIcon) isCommonIcon = true;
        for (int i = 0; i < RAINBOW_FRAMES; i++) {
            if (state.nid.hIcon == state.hRainbowIcons[i]) {
                isCommonIcon = true;
                break;
            }
        }
        if (!isCommonIcon && state.nid.hIcon) {
            DestroyIcon(state.nid.hIcon);
        }
        state.nid.hIcon = state.hAppIcon;
        state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        Shell_NotifyIconW(NIM_MODIFY, &state.nid);
        return;
    }

    int h = seconds / 3600;
    int m = (seconds % 3600) / 60;
    int s = seconds % 60;

    state.comp_count = 0;
    if (h > 0) {
        state.comp_types[0] = 0; state.comp_colors[0] = 0; state.comp_count++;
        state.comp_types[1] = 1; state.comp_colors[1] = 1; state.comp_count++;
        state.comp_types[2] = 2; state.comp_colors[2] = 2; state.comp_count++;
    } else if (m > 0) {
        state.comp_types[0] = 1; state.comp_colors[0] = 1; state.comp_count++;
        state.comp_types[1] = 2; state.comp_colors[1] = 2; state.comp_count++;
    } else {
        state.comp_types[0] = 2; state.comp_colors[0] = 2; state.comp_count++;
    }

    int idx = state.cycle % state.comp_count;
    int type = state.comp_types[idx];
    int lineColorIdx = state.comp_colors[idx];
    
    COLORREF lineColor;
    switch (lineColorIdx) {
        case 0: lineColor = COLOR_LINE_RED; break;
        case 1: lineColor = COLOR_LINE_GREEN; break;
        case 2: lineColor = COLOR_LINE_BLUE; break;
        default: lineColor = COLOR_BLACK;
    }
    
    wchar_t buf[16];
    if (type == 0) swprintf(buf, 16, L"%02d", h);
    else if (type == 1) swprintf(buf, 16, L"%02d", m);
    else swprintf(buf, 16, L"%02d", s);

    COLORREF textColor;
    if (seconds <= state.red_threshold) textColor = COLOR_RED;
    else if (seconds <= state.orange_threshold) textColor = COLOR_ORANGE;
    else textColor = COLOR_BLACK;

    HICON newIcon = CreateIconFromText(buf, textColor, lineColor);
    
    bool isCommonIcon = false;
    if (state.nid.hIcon == state.hAppIcon) isCommonIcon = true;
    for (int i = 0; i < RAINBOW_FRAMES; i++) {
        if (state.nid.hIcon == state.hRainbowIcons[i]) {
            isCommonIcon = true;
            break;
        }
    }
    if (!isCommonIcon && state.nid.hIcon) {
        DestroyIcon(state.nid.hIcon);
    }
    state.nid.hIcon = newIcon;
    
    state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &state.nid);

    state.cycle = (state.cycle + 1) % state.comp_count;
}

void UpdateDisplay(int seconds) {
    wchar_t buf[20];
    int h = seconds / 3600;
    int m = (seconds % 3600) / 60;
    int s = seconds % 60;
    swprintf(buf, 20, L"%02d:%02d:%02d", h, m, s);
    SetWindowTextW(state.hDisplay, buf);
    
    state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    swprintf(state.nid.szTip, 128, L"HoaxTimer\n%02d:%02d:%02d", h, m, s);
    Shell_NotifyIconW(NIM_MODIFY, &state.nid);
}

void StartTimer() {
    if (state.paused) { 
        state.paused = 0; 
        UpdateDisplay(state.remaining);
        UpdateTrayIcon(state.remaining);
        return; 
    }
    if (state.running) return;

    KillTimer(state.hWnd, ID_ANIM_TIMER);

    wchar_t buf[32];
    GetWindowTextW(state.hEditHour, buf, 32);
    int h = _wtoi(buf);
    GetWindowTextW(state.hEditMin, buf, 32);
    int m = _wtoi(buf);
    GetWindowTextW(state.hEditSec, buf, 32);
    int s = _wtoi(buf);

    state.remaining = h * 3600 + m * 60 + s;
    if (state.remaining <= 0) {
        SetWindowTextW(state.hDisplay, L"Set time > 0");
        return;
    }

    GetWindowTextW(state.hEditOrange, buf, 32);
    int orange = _wtoi(buf);
    GetWindowTextW(state.hEditRed, buf, 32);
    int red = _wtoi(buf);
    
    if (red > orange && orange > 0) {
        red = orange;
        wchar_t tmp[32];
        swprintf(tmp, 32, L"%d", red);
        SetWindowTextW(state.hEditRed, tmp);
    }
    
    state.orange_threshold = orange * 60;
    state.red_threshold = red * 60;

    state.cycle = 0;

    state.running = 1;
    state.paused = 0;
    UpdateDisplay(state.remaining);
    UpdateTrayIcon(state.remaining);
}

void StopTimer() {
    state.running = 0;
    state.paused = 0;
    state.remaining = 0;
    state.cycle = 0;
    KillTimer(state.hWnd, ID_ANIM_TIMER);
    UpdateDisplay(0);
    UpdateTrayIcon(0);
}

void ResetTimer() {
    StopTimer();
    
    SetWindowTextW(state.hEditHour, L"0");
    SetWindowTextW(state.hEditMin, L"25");
    SetWindowTextW(state.hEditSec, L"0");
    
    SetWindowTextW(state.hEditOrange, L"10");
    SetWindowTextW(state.hEditRed, L"5");
    
    state.orange_threshold = 10 * 60;
    state.red_threshold = 5 * 60;
    
    SetWindowTextW(state.hDisplay, L"00:25:00");
    
    UpdateTrayIcon(0); 
}

void Alarm() {
    for (int i = 0; i < 5; i++) {
        Beep(750, 500);
        Sleep(200);
    }
    state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_INFO;
    wcscpy(state.nid.szInfoTitle, L"HoaxTimer");
    wcscpy(state.nid.szInfo, L"Time's up!");
    state.nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &state.nid);
    state.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    
    // v1.17: Запускаем радужную анимацию буквы H
    bool isCommonIcon = false;
    if (state.nid.hIcon == state.hAppIcon) isCommonIcon = true;
    for (int i = 0; i < RAINBOW_FRAMES; i++) {
        if (state.nid.hIcon == state.hRainbowIcons[i]) {
            isCommonIcon = true;
            break;
        }
    }
    if (!isCommonIcon && state.nid.hIcon) {
        DestroyIcon(state.nid.hIcon);
    }
    
    state.currentRainbowFrame = 0;
    state.nid.hIcon = state.hRainbowIcons[0];
    Shell_NotifyIconW(NIM_MODIFY, &state.nid);
    
    SetTimer(state.hWnd, ID_ANIM_TIMER, 200, NULL);
}

void ShowContextMenu(HWND hWnd) {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, IDM_SHOW, L"Show");
    AppendMenuW(hMenu, MF_STRING, IDM_TRAY_SETTINGS, L"Tray settings");
    AppendMenuW(hMenu, MF_STRING, IDM_EXIT, L"Exit");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hWnd);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd, NULL);
    PostMessage(hWnd, WM_NULL, 0, 0);
    DestroyMenu(hMenu);
}
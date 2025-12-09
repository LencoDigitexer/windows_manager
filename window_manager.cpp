#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <vector>
#include <string>
#include <commctrl.h>
#include <algorithm>

// Для корректной работы макросов GET_X_LPARAM и GET_Y_LPARAM
#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#endif

#ifndef GET_Y_LPARAM
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))
#endif

// Константы для панели задач
const int TASKBAR_HEIGHT = 40;
const COLORREF TASKBAR_COLOR = RGB(25, 25, 35);
const COLORREF TASKBAR_BUTTON_COLOR = RGB(40, 40, 55);
const COLORREF TASKBAR_BUTTON_HOVER_COLOR = RGB(60, 60, 75);
const COLORREF TASKBAR_BUTTON_ACTIVE_COLOR = RGB(70, 70, 85);
const COLORREF TEXT_COLOR = RGB(220, 220, 240);

// Структура для информации об окне
struct WindowInfo {
    HWND hwnd;
    std::wstring title;
    bool isActive;
    RECT buttonRect;
};

// Глобальные переменные
HWND g_hTaskbar = NULL;
HWND g_hTaskbarContent = NULL;
std::vector<WindowInfo> g_windowList;
UINT_PTR g_updateTimer = 0;

// Функция для завершения процесса explorer.exe
BOOL KillExplorerProcess() {
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) return FALSE;

    PROCESSENTRY32 pe32;
    pe32.dwSize = sizeof(PROCESSENTRY32);

    if (!Process32First(hSnapshot, &pe32)) {
        CloseHandle(hSnapshot);
        return FALSE;
    }

    do {
        if (_wcsicmp(pe32.szExeFile, L"explorer.exe") == 0) {
            HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, pe32.th32ProcessID);
            if (hProcess) {
                TerminateProcess(hProcess, 0);
                CloseHandle(hProcess);
            }
        }
    } while (Process32Next(hSnapshot, &pe32));

    CloseHandle(hSnapshot);
    return TRUE;
}

// Функция для восстановления explorer.exe при выходе
void RestoreExplorer() {
    SHELLEXECUTEINFO sei = {0};
    sei.cbSize = sizeof(SHELLEXECUTEINFO);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"open";
    sei.lpFile = L"explorer.exe";
    sei.nShow = SW_SHOW;
    
    ShellExecuteEx(&sei);
}

// Функция для получения заголовка окна
std::wstring GetWindowTitle(HWND hwnd) {
    const int bufferSize = 256;
    wchar_t buffer[bufferSize];
    GetWindowText(hwnd, buffer, bufferSize);
    return std::wstring(buffer);
}

// Коллбэк для перечисления окон
BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM lParam) {
    std::vector<WindowInfo>* windowList = (std::vector<WindowInfo>*)lParam;
    
    // Пропускаем невидимые окна
    if (!IsWindowVisible(hwnd)) return TRUE;
    
    // Пропускаем дочерние окна
    if (GetWindowLong(hwnd, GWL_STYLE) & WS_CHILD) return TRUE;
    
    // Пропускаем вспомогательные окна
    if (GetWindowLong(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    
    // Пропускаем окна без заголовка
    std::wstring title = GetWindowTitle(hwnd);
    if (title.empty()) return TRUE;
    
    // Пропускаем наше собственное окно панели задач
    if (hwnd == g_hTaskbar || hwnd == g_hTaskbarContent) return TRUE;
    
    // Пропускаем окна программного обеспечения (например, NVIDIA Share)
    wchar_t className[256];
    GetClassName(hwnd, className, 256);
    if (wcscmp(className, L"Progman") == 0 || wcscmp(className, L"WorkerW") == 0) return TRUE;
    
    // Пропускаем окна, которые не должны отображаться в панели задач
    if (GetWindowLong(hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE) return TRUE;
    
    // Добавляем окно в список
    WindowInfo info;
    info.hwnd = hwnd;
    info.title = title;
    info.isActive = (GetForegroundWindow() == hwnd);
    
    windowList->push_back(info);
    return TRUE;
}

// Обновление списка окон
void UpdateWindowList() {
    g_windowList.clear();
    EnumWindows(EnumWindowsProc, (LPARAM)&g_windowList);
}

// Процедура окна содержимого панели задач
LRESULT CALLBACK TaskbarContentProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            
            // Обновляем список окон
            UpdateWindowList();
            
            // Фон панели задач
            RECT rect;
            GetClientRect(hwnd, &rect);
            HBRUSH bgBrush = CreateSolidBrush(TASKBAR_COLOR);
            FillRect(hdc, &rect, bgBrush);
            DeleteObject(bgBrush);
            
            // Отрисовка кнопок окон
            int buttonHeight = 32;
            int buttonY = (rect.bottom - buttonHeight) / 2;
            int buttonX = 10;
            int maxButtonWidth = 150;
            int totalWidth = 0;
            
            // Сначала вычисляем общую ширину всех кнопок
            for (size_t i = 0; i < g_windowList.size(); i++) {
                WindowInfo& win = g_windowList[i];
                SIZE textSize;
                GetTextExtentPoint32(hdc, win.title.c_str(), (int)win.title.length(), &textSize);
                int textWidth = static_cast<int>(textSize.cx + 20);
                int minWidth = 80;
                int calculatedWidth = std::max(minWidth, textWidth);
                int buttonWidth = std::min(maxButtonWidth, calculatedWidth);
                totalWidth += buttonWidth + 5;
            }
            
            // Центрируем кнопки по горизонтали
            if (totalWidth < rect.right) {
                buttonX = (rect.right - totalWidth) / 2;
            }
            
            for (size_t i = 0; i < g_windowList.size(); i++) {
                WindowInfo& win = g_windowList[i];
                
                // Определяем ширину кнопки
                SIZE textSize;
                GetTextExtentPoint32(hdc, win.title.c_str(), (int)win.title.length(), &textSize);
                int textWidth = static_cast<int>(textSize.cx + 20);
                int minWidth = 80;
                int calculatedWidth = std::max(minWidth, textWidth);
                int buttonWidth = std::min(maxButtonWidth, calculatedWidth);
                
                // Устанавливаем прямоугольник кнопки
                win.buttonRect = { buttonX, buttonY, buttonX + buttonWidth, buttonY + buttonHeight };
                
                // Цвет кнопки в зависимости от состояния
                COLORREF btnColor;
                if (win.isActive) {
                    btnColor = TASKBAR_BUTTON_ACTIVE_COLOR;
                } else {
                    btnColor = TASKBAR_BUTTON_COLOR;
                }
                
                // Проверка наведения мыши
                POINT mousePos;
                GetCursorPos(&mousePos);
                ScreenToClient(hwnd, &mousePos);
                
                if (PtInRect(&win.buttonRect, mousePos)) {
                    if (win.isActive) {
                        btnColor = RGB(90, 90, 105); // Активное + наведение
                    } else {
                        btnColor = TASKBAR_BUTTON_HOVER_COLOR;
                    }
                }
                
                // Отрисовка кнопки
                HBRUSH btnBrush = CreateSolidBrush(btnColor);
                FillRect(hdc, &win.buttonRect, btnBrush);
                DeleteObject(btnBrush);
                
                // Отрисовка текста
                SetTextColor(hdc, RGB(220, 220, 240));
                SetBkMode(hdc, TRANSPARENT);
                
                RECT textRect = win.buttonRect;
                textRect.left += 5;
                textRect.right -= 5;
                DrawText(hdc, win.title.c_str(), -1, &textRect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
                
                buttonX += buttonWidth + 5;
            }
            
            // Если нет открытых окон
            if (g_windowList.empty()) {
                SetTextColor(hdc, RGB(150, 150, 170));
                wchar_t noWindows[] = L"No open windows";
                DrawText(hdc, noWindows, -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
            }
            
            // Рисуем разделитель сверху
            RECT topLine = {0, 0, rect.right, 2};
            HBRUSH lineBrush = CreateSolidBrush(RGB(60, 60, 75));
            FillRect(hdc, &topLine, lineBrush);
            DeleteObject(lineBrush);
            
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            
            // Проверяем клик по кнопкам окон
            for (size_t i = 0; i < g_windowList.size(); i++) {
                WindowInfo& win = g_windowList[i];
                if (PtInRect(&win.buttonRect, pt)) {
                    // Активируем выбранное окно
                    SetForegroundWindow(win.hwnd);
                    ShowWindow(win.hwnd, SW_RESTORE);
                    break;
                }
            }
            
            return 0;
        }
        case WM_MOUSEMOVE: {
            // Принудительно перерисовываем при движении мыши для эффекта наведения
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case WM_TIMER: {
            if (wParam == 1) {
                // Периодическое обновление списка окон
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

// Процедура окна панели задач
LRESULT CALLBACK TaskbarProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_CREATE: {
            // Создаем дочернее окно для содержимого панели задач
            RECT rect;
            GetClientRect(hwnd, &rect);
            
            g_hTaskbarContent = CreateWindowEx(
                0,
                L"TaskbarContentClass",
                NULL,
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                0, 0, rect.right, rect.bottom,
                hwnd, NULL, GetModuleHandle(NULL), NULL
            );
            
            // Устанавливаем таймер для обновления каждые 500 мс
            SetTimer(hwnd, 1, 500, NULL);
            return 0;
        }
        case WM_SIZE: {
            // Изменяем размер дочернего окна при изменении размера панели задач
            if (g_hTaskbarContent) {
                RECT rect;
                GetClientRect(hwnd, &rect);
                SetWindowPos(g_hTaskbarContent, NULL, 0, 0, rect.right, rect.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_TIMER: {
            if (wParam == 1) {
                // Обновляем содержимое панели задач
                if (g_hTaskbarContent) {
                    InvalidateRect(g_hTaskbarContent, NULL, FALSE);
                }
            }
            return 0;
        }
        case WM_DESTROY: {
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
            return 0;
        }
        case WM_CLOSE: {
            // Восстановление explorer перед закрытием
            RestoreExplorer();
            DestroyWindow(hwnd);
            return 0;
        }
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // Убиваем explorer.exe для замены
    if (!KillExplorerProcess()) {
        MessageBox(NULL, L"Failed to kill explorer.exe. Run as administrator?", L"Warning", MB_OK | MB_ICONWARNING);
    }
    
    // Включение визуальных стилей
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(INITCOMMONCONTROLSEX);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    // Регистрация класса для содержимого панели задач
    WNDCLASS wcTaskbarContent = {0};
    wcTaskbarContent.lpfnWndProc = TaskbarContentProc;
    wcTaskbarContent.hInstance = hInstance;
    wcTaskbarContent.lpszClassName = L"TaskbarContentClass";
    wcTaskbarContent.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wcTaskbarContent.hCursor = LoadCursor(NULL, IDC_ARROW);
    
    if (!RegisterClass(&wcTaskbarContent)) {
        MessageBox(NULL, L"Taskbar content registration failed!", L"Error", MB_OK | MB_ICONERROR);
        return 1;
    }
    
    // Регистрация класса панели задач
    WNDCLASS wcTaskbar = {0};
    wcTaskbar.lpfnWndProc = TaskbarProc;
    wcTaskbar.hInstance = hInstance;
    wcTaskbar.lpszClassName = L"CustomTaskbarClass";
    wcTaskbar.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wcTaskbar.hCursor = LoadCursor(NULL, IDC_ARROW);
    wcTaskbar.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    
    if (!RegisterClass(&wcTaskbar)) {
        MessageBox(NULL, L"Taskbar registration failed!", L"Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    // Создание панели задач
    RECT desktopRect;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &desktopRect, 0);
    
    g_hTaskbar = CreateWindowEx(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"CustomTaskbarClass",
        L"Custom Taskbar",
        WS_POPUP | WS_VISIBLE,
        desktopRect.left, 
        desktopRect.bottom - TASKBAR_HEIGHT,
        desktopRect.right - desktopRect.left, 
        TASKBAR_HEIGHT,
        NULL, NULL, hInstance, NULL
    );
    
    if (!g_hTaskbar) {
        MessageBox(NULL, L"Taskbar creation failed!", L"Error", MB_OK | MB_ICONERROR);
        RestoreExplorer();
        return 1;
    }

    // Цикл обработки сообщений
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return (int)msg.wParam;
}
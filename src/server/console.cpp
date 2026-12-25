#include "console.hpp"
#include "net.hpp"
#include <shellapi.h>
#include <fstream>
#include <cstdio>

namespace skybox {
// The server thread polls console events between ticks, so there is no
// blocking read or input thread to unwind during a restart.
struct Console::Window {
    HWND tray{};
    NOTIFYICONDATAW icon{};
    UINT taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    HANDLE input{}, output{};
    std::wstring draft, history;
    std::ofstream file;
    int day = -1;
    bool attached = false;

    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        if (msg == WM_NCCREATE) {
            auto data = reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams;
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(data));
        }
        auto self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (self && msg == self->taskbar) {
            Shell_NotifyIconW(NIM_ADD, &self->icon);
            return 0;
        }
        if (self && msg == WM_APP+1 && (l == WM_LBUTTONUP || l == WM_RBUTTONUP)) {
            self->show();
            return 0;
        }
        return DefWindowProcW(h,msg,w,l);
    }
    explicit Window(bool headless) {
        if (headless) return;
        attached = AllocConsole() != FALSE;
        if (!attached && !GetConsoleWindow())
            throw std::runtime_error("Unable to open the Windows console.");
        SetConsoleTitleW(L"Skybox Server");
        input = GetStdHandle(STD_INPUT_HANDLE);
        output = GetStdHandle(STD_OUTPUT_HANDLE);
        SetConsoleMode(input, ENABLE_PROCESSED_INPUT | ENABLE_EXTENDED_FLAGS);
        auto instance = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpszClassName = L"SkyboxServerTray";
        wc.hInstance = instance;
        wc.lpfnWndProc = proc;
        RegisterClassW(&wc);
        tray = CreateWindowW(wc.lpszClassName,L"",WS_OVERLAPPED,0,0,0,0,nullptr,nullptr,instance,this);
        icon.cbSize = sizeof icon;
        icon.hWnd = tray;
        icon.uID = 1;
        icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        icon.uCallbackMessage = WM_APP+1;
        icon.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(101));
        wcscpy_s(icon.szTip,L"Skybox Server");
        if (tray) Shell_NotifyIconW(NIM_ADD,&icon);
        show();
    }
    ~Window() {
        if (tray) {
            Shell_NotifyIconW(NIM_DELETE,&icon);
            DestroyWindow(tray);
        }
        if (attached) FreeConsole();
    }
    void show() {
        if (HWND h = GetConsoleWindow()) {
            ShowWindow(h,SW_RESTORE);
            SetForegroundWindow(h);
        }
    }
    void write(const std::wstring& text) {
        if (!output) return;
        DWORD sent;
        WriteConsoleW(output,text.data(),DWORD(text.size()),&sent,nullptr);
    }
    void erasePrompt() {
        write(L"\r"+std::wstring(2+draft.size(),L' ')+L"\r");
    }
    void prompt() { write(L"> "+draft); }
    void log(const std::string& message) {
        SYSTEMTIME now;
        GetLocalTime(&now);
        if (day != now.wDay || !file.is_open()) {
            if (file.is_open()) file.close();
            char name[40];
            int year = now.wYear, month = now.wMonth;
            day = now.wDay;
            std::snprintf(name,sizeof name,"%04d-%02d-%02d.log",year,month,day);
            std::error_code ec;
            auto logs = home() / "logs";
            fs::create_directories(logs,ec);
            if (!ec) file.open(logs/name,std::ios::app);
        }
        char stamp[20];
        std::snprintf(stamp,sizeof stamp,"[%02d:%02d:%02d] ",int(now.wHour),int(now.wMinute),int(now.wSecond));
        std::string text = stamp + message;
        if (file) file << text << std::endl;
        if (!output) return;
        std::wstring wide(text.size(),L' ');
        int size = MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),wide.data(),int(wide.size()));
        wide.resize(size);
        erasePrompt();
        write(wide+L"\r\n");
        prompt();
    }
    std::string read() {
        if (!input) return {};
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        DWORD available = 0;
        GetNumberOfConsoleInputEvents(input,&available);
        for (DWORD i=0; i<std::min(available,64ul); ++i) {
            INPUT_RECORD event{};
            DWORD n;
            if (!ReadConsoleInputW(input,&event,1,&n) || !n) break;
            auto& key = event.Event.KeyEvent;
            if (event.EventType != KEY_EVENT || !key.bKeyDown) continue;
            wchar_t c = key.uChar.UnicodeChar;
            if (key.wVirtualKeyCode == VK_RETURN && !draft.empty()) {
                erasePrompt();
                history = draft;
                draft.clear();
                std::string cmd;
                for (wchar_t letter : history) cmd += char(letter);
                auto start = cmd.find_first_not_of(" ");
                if (start == std::string::npos) { prompt(); continue; }
                cmd = cmd.substr(start,cmd.find_last_not_of(" ")-start+1);
                log("> "+cmd);
                CharLowerBuffA(cmd.data(),DWORD(cmd.size()));
                return cmd;
            }
            erasePrompt();
            if (key.wVirtualKeyCode == VK_BACK && !draft.empty()) draft.pop_back();
            else if (key.wVirtualKeyCode == VK_ESCAPE) draft.clear();
            else if (key.wVirtualKeyCode == VK_UP) draft = history;
            else if (c >= 32 && c < 127 && draft.size() < 32) draft += c;
            prompt();
        }
        return {};
    }
};
Console::Console(bool headless) : window(std::make_unique<Window>(headless)) {
    log("Skybox Server  /  Type help for commands.");
}
Console::~Console() = default;
void Console::log(const std::string& message) { window->log(message); }
void Console::show() { window->show(); }
std::string Console::command() {
    auto cmd = window->read();
    if (cmd.empty() || cmd=="status" || cmd=="players" || cmd=="restart" || cmd=="quit")
        return cmd;
    if (cmd=="help") log("status    players    restart    quit    hide    help");
    else if (cmd=="hide") ShowWindow(GetConsoleWindow(),SW_MINIMIZE);
    else log("Unknown command. Type help for commands.");
    return {};
}
} // namespace skybox

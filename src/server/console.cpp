#include "console.hpp"
#include "net.hpp"
#include <shellapi.h>
#include <fstream>
#include <cstdio>
#include <deque>
#include <thread>

namespace skybox {
namespace {
bool receive(HANDLE pipe, std::string& buffer) {
    DWORD n = 0;
    if (!PeekNamedPipe(pipe,nullptr,0,nullptr,&n,nullptr)) return false;
    if (!n) return true;
    char bytes[4096];
    if (!ReadFile(pipe,bytes,std::min(DWORD(sizeof bytes),n),&n,nullptr)) return false;
    buffer.append(bytes,n);
    return buffer.size() <= 65536;
}
struct Terminal {
    HANDLE input{}, output{};
    std::wstring draft,history;
    void show() {
        auto h = GetConsoleWindow();
        ShowWindow(h,SW_RESTORE);
        SetForegroundWindow(h);
    }
    int run() {
        HANDLE feed = GetStdHandle(STD_INPUT_HANDLE);
        HANDLE reply = GetStdHandle(STD_OUTPUT_HANDLE);
        if (GetFileType(feed)!=FILE_TYPE_PIPE || GetFileType(reply)!=FILE_TYPE_PIPE || !AllocConsole())
            return 1;
        SetConsoleTitleW(L"Skybox Server");
        auto device = [](const wchar_t* name) {
            return CreateFileW(name,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_WRITE|FILE_SHARE_READ,
                               nullptr,OPEN_EXISTING,0,nullptr);
        };
        input = device(L"CONIN$");
        output = device(L"CONOUT$");
        if (input == INVALID_HANDLE_VALUE || output == INVALID_HANDLE_VALUE) return 1;
        SetConsoleMode(input, ENABLE_PROCESSED_INPUT | ENABLE_EXTENDED_FLAGS);
        show();
        std::string pending;
        while (receive(feed,pending)) {
            for (;;) {
                auto end = pending.find('\n');
                if (end == std::string::npos) break;
                auto line = pending.substr(0,end);
                pending.erase(0,end+1);
                if (line=="!show") show();
                else if (line=="!hide") ShowWindow(GetConsoleWindow(),SW_MINIMIZE);
                else print(line);
            }
            auto command = read();
            if (!command.empty()) {
                DWORD written;
                command += '\n';
                if (!WriteFile(reply,command.data(),DWORD(command.size()),&written,nullptr)) break;
            }
            Sleep(14);
        }
        CloseHandle(input);
        CloseHandle(output);
        FreeConsole();
        return 0;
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
    void print(const std::string& text) {
        std::wstring wide(text.size(),L' ');
        int size = MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),wide.data(),int(wide.size()));
        wide.resize(size);
        erasePrompt();
        write(wide+L"\r\n");
        prompt();
    }
    std::string read() {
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
                prompt();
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
} // namespace
int Console::viewer() { return Terminal{}.run(); }

struct Console::Window {
    HWND tray{};
    NOTIFYICONDATAW icon{};
    UINT taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    std::ofstream file;
    int day = -1;

    std::string trayCommand;
    bool menuOpen = false;
    void showMenu() {
        if (menuOpen) return;
        menuOpen = true;
        POINT cursor{};
        GetCursorPos(&cursor);
        // TrackPopupMenu runs a modal loop. Keep the server ticking and
        // deliver its result through the host's normal command queue.
        std::thread([host=tray,cursor] {
            HWND owner = CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,
                cursor.x,cursor.y,0,0,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            HMENU popup = CreatePopupMenu();
            int choice = 0;
            if (owner && popup) {
                AppendMenuW(popup,MF_STRING,1,L"Open console");
                SetMenuDefaultItem(popup,1,FALSE);
                AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
                AppendMenuW(popup,MF_STRING,2,L"Restart");
                AppendMenuW(popup,MF_STRING,3,L"Quit");
                SetForegroundWindow(owner);
                choice = TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,
                                        cursor.x,cursor.y,0,owner,nullptr);
            }
            if (popup) DestroyMenu(popup);
            if (owner) DestroyWindow(owner);
            PostMessageW(host,WM_APP+2,choice,0);
        }).detach();
    }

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
        if (self && msg == WM_APP+1) {
            if (l == WM_LBUTTONUP) self->show();
            if (l == WM_RBUTTONUP) self->showMenu();
            return 0;
        }
        if (self && msg == WM_APP+2 && self->menuOpen) {
            self->menuOpen = false;
            if (w == 1) self->show();
            if (w == 2) self->trayCommand = "restart";
            if (w == 3) self->trayCommand = "quit";
            return 0;
        }
        return DefWindowProcW(h,msg,w,l);
    }
    explicit Window(bool headless) {
        if (headless) return;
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
        if (!tray || !Shell_NotifyIconW(NIM_ADD,&icon))
            throw std::runtime_error("Could not add the Skybox Server tray icon.");
        show();
    }
    ~Window() {
        detach();
        if (tray) {
            Shell_NotifyIconW(NIM_DELETE,&icon);
            DestroyWindow(tray);
        }
    }
    // Windows ends a process when its native console is closed. Only a
    // disposable viewer owns a console. The simulation keeps the tray icon,
    // log, sockets and command processing for the lifetime of the server.
    HANDLE viewer{}, commands{}, feed{}, monitor{};
    std::deque<std::string> recent;
    std::string pending;
    void detach() {
        if (tray) RemovePropW(tray,L"SkyboxViewer");
        // EOF ends the viewer. On shutdown let it release the executable
        // before returning, without making the simulation wait on a window.
        if (feed) CloseHandle(feed);
        if (viewer) WaitForSingleObject(viewer,1000);
        for (HANDLE handle : {monitor,commands,viewer})
            if (handle) CloseHandle(handle);
        viewer = commands = feed = monitor = nullptr;
        pending.clear();
    }
    void send(const std::string& line) {
        if (!viewer) return;
        // Limit unread data even if output is paused in the terminal.
        // The complete history is always available in the daily log.
        DWORD queued = 0, written;
        if (line.size() > 4096 || !PeekNamedPipe(monitor,nullptr,0,nullptr,&queued,nullptr) ||
            queued > 16384) return;
        std::string data = line + '\n';
        WriteFile(feed,data.data(),DWORD(data.size()),&written,nullptr);
    }
    void show() {
        if (!tray) return;
        if (viewer && WaitForSingleObject(viewer,0) == WAIT_TIMEOUT) {
            send("!show");
            return;
        }
        detach();
        SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
        HANDLE reply{};
        if (!CreatePipe(&monitor,&feed,&security,65536) ||
            !CreatePipe(&commands,&reply,&security,4096) ||
            !SetHandleInformation(feed,HANDLE_FLAG_INHERIT,0) ||
            !SetHandleInformation(commands,HANDLE_FLAG_INHERIT,0)) {
            if (reply) CloseHandle(reply);
            detach();
            log("Cannot open console pipes.");
            return;
        }
        // Reopening while players are connected must not duplicate the
        // listening socket or any of the live player sockets in the viewer.
        STARTUPINFOEXW start{};
        auto& info = start.StartupInfo;
        info.cb = sizeof start;
        info.dwFlags = STARTF_USESTDHANDLES;
        info.hStdInput = monitor;
        info.hStdOutput = info.hStdError = reply;
        PROCESS_INFORMATION process{};
        wchar_t path[32768]{};
        GetModuleFileNameW(nullptr,path,32768);
        std::wstring line = L"\"" + std::wstring(path) + L"\" --console";
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr,1,0,&size);
        std::vector<unsigned char> attributes(size);
        start.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        HANDLE allowed[]{monitor,reply};
        BOOL ok = FALSE;
        if (InitializeProcThreadAttributeList(start.lpAttributeList,1,0,&size)) {
            if (UpdateProcThreadAttribute(start.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                          allowed,sizeof allowed,nullptr,nullptr))
                ok = CreateProcessW(path,line.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT,
                                    nullptr,nullptr,&info,&process);
            DeleteProcThreadAttributeList(start.lpAttributeList);
        }
        CloseHandle(reply);
        SetHandleInformation(monitor,HANDLE_FLAG_INHERIT,0);
        if (!ok) {
            detach();
            log("Could not open console. Click the tray icon to retry.");
            return;
        }
        CloseHandle(process.hThread);
        viewer = process.hProcess;
        SetPropW(tray,L"SkyboxViewer",reinterpret_cast<HANDLE>(DWORD_PTR(process.dwProcessId)));
        for (const auto& text : recent) send(text);
    }
    std::string read() {
        if (!tray) return {};
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        if (!trayCommand.empty()) {
            std::string cmd;
            cmd.swap(trayCommand);
            log("> "+cmd);
            return cmd;
        }
        if (!viewer) return {};
        if (!receive(commands,pending)) {
            detach();
            return {};
        }
        auto end = pending.find('\n');
        if (end == std::string::npos) return {};
        auto cmd = pending.substr(0,end);
        pending.erase(0,end+1);
        log("> "+cmd);
        return cmd;
    }
    void log(const std::string& message) {
        SYSTEMTIME now;
        GetLocalTime(&now);
        int date = now.wYear * 10000 + now.wMonth * 100 + now.wDay;
        if (day != date || !file.is_open()) {
            if (file.is_open()) file.close();
            char name[40];
            int year = now.wYear, month = now.wMonth;
            day = date;
            std::snprintf(name,sizeof name,"%04d-%02d-%02d.log",year,month,int(now.wDay));
            std::error_code ec;
            auto logs = home() / "logs";
            fs::create_directories(logs,ec);
            if (!ec) file.open(logs/name,std::ios::app);
        }
        char stamp[20];
        std::snprintf(stamp,sizeof stamp,"[%02d:%02d:%02d] ",int(now.wHour),int(now.wMinute),int(now.wSecond));
        std::string text = stamp + message;
        if (file) file << text << std::endl;
        if (tray) {
            recent.push_back(text);
            if (recent.size()>100) recent.pop_front();
            send(text);
        }
    }
};
Console::Console(bool headless) : window(std::make_unique<Window>(headless)) {
    log("Skybox Server  /  Type help for commands.");
}
Console::~Console() = default;
void Console::log(const std::string& message) { window->log(message); }
void Console::show() { window->show(); }
std::string Console::input() { return window->read(); }
std::string Console::command() {
    auto cmd = input();
    // Preserve the spelling of the account name. Only verbs ignore case.
    const size_t start = !cmd.empty() && cmd.front()=='/' ? 1 : 0;
    if (_strnicmp(cmd.c_str()+start,"admin",5)==0 &&
        (cmd.size()==start+5 || cmd[start+5]==' '))
        return "admin"+cmd.substr(start+5);
    CharLowerBuffA(cmd.data(),DWORD(cmd.size()));
    if (cmd.empty() || cmd=="status" || cmd=="players" || cmd=="clock pause" || cmd=="clock resume" ||
        cmd=="restart" || cmd=="quit")
        return cmd;
    if (cmd=="help") {
        log("status    players    clock pause    clock resume    restart    quit    hide    help");
        log("/admin list    /admin set Name    /admin remove Name");
        log("/admin teleport    /admin teleport on    /admin teleport off");
    }
    else if (cmd=="hide") window->send("!hide");
    else log("Unknown command. Type help for commands.");
    return {};
}
} // namespace skybox

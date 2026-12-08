#include <winsock2.h>
#include <windows.h>
#include "KeyboardState.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <thread>

namespace {
constexpr unsigned short port = 39574;
constexpr wchar_t windowClass[] = L"InputUI.OBS.RawMouse";
HMODULE plugin;
HANDLE stopEvent, readyEvent;
SOCKET listener = INVALID_SOCKET;
bool captureReady;
std::thread capture, server;
std::atomic<long long> totalX{0}, totalY{0};
std::atomic<long long> wheelTotal{0};
// The low bit is the held state. Each press also advances the counter so
// the browser can show a click that started and ended between polls.
std::atomic<unsigned long long> leftButton{0}, rightButton{0};
std::atomic<std::uint32_t> keyStates[256]{};
std::atomic<bool> capsLock{false};
std::atomic<ULONGLONG> mouseActivity{0}, keyboardActivity{0}, controllerActivity{0}, controllerHeartbeat{0};
constexpr ULONGLONG controllerEchoMs = 220;
constexpr ULONGLONG desktopSettleMs = 140;
constexpr USHORT displayedKeys[] = {
    VK_ESCAPE, VK_OEM_3, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
    VK_OEM_MINUS, VK_OEM_PLUS, VK_BACK, VK_TAB, 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I',
    'O', 'P', VK_OEM_4, VK_OEM_6, VK_OEM_5, VK_CAPITAL, 'A', 'S', 'D', 'F', 'G',
    'H', 'J', 'K', 'L', VK_OEM_1, VK_OEM_7, VK_RETURN, VK_LSHIFT, 'Z', 'X', 'C',
    'V', 'B', 'N', 'M', VK_OEM_COMMA, VK_OEM_PERIOD, VK_OEM_2, VK_RSHIFT, VK_UP,
    VK_LCONTROL, VK_LWIN, VK_LMENU, VK_SPACE, VK_RMENU, VK_RCONTROL, VK_LEFT, VK_DOWN, VK_RIGHT
};
std::string session;
std::filesystem::path overlayFolder;
std::atomic<int> cursorMonitor{0};
bool physicalKeys[256]{};

void loadCursorMonitor()
{
    int selection = 0;
    std::ifstream file(overlayFolder / L"InputUI.config.json", std::ios::binary);
    if (file) {
        const std::string config{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        static const std::regex setting(R"json("cursorMonitor"\s*:\s*"(primary|DISPLAY([1-9][0-9]?))")json",
                                        std::regex_constants::icase);
        std::smatch value;
        if (std::regex_search(config, value, setting))
            selection = value[2].matched ? std::stoi(value[2].str()) : -1;
    }
    cursorMonitor.store(selection);
}

bool cursorOnMonitor()
{
    const int selection = cursorMonitor.load();
    if (selection == 0) return true;
    POINT point{};
    if (!GetCursorPos(&point)) return false;
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromPoint(point, MONITOR_DEFAULTTONULL), &monitor)) return false;
    return selection == -1 ? (monitor.dwFlags & MONITORINFOF_PRIMARY) != 0 :
        monitor.szDevice == L"\\\\.\\DISPLAY" + std::to_wstring(selection);
}

void noteDesktopActivity(std::atomic<ULONGLONG> &device)
{
    const auto controller = controllerActivity.load();
    const auto now = GetTickCount64();
    if (!controller || now > controller + controllerEchoMs) device.store(now);
}

void updateButton(std::atomic<unsigned long long> &button, USHORT flags, USHORT down, USHORT up)
{
    if (flags & down) button.store((button.load() & ~1ULL) + 3);
    if (flags & up) button.fetch_and(~1ULL);
}

void updateKey(const RAWKEYBOARD &keyboard)
{
    USHORT key = keyboard.VKey;
    const bool extended = (keyboard.Flags & RI_KEY_E0) != 0;
    if (key == VK_SHIFT) key = keyboard.MakeCode == 0x36 ? VK_RSHIFT : VK_LSHIFT;
    if (key == VK_CONTROL) key = extended ? VK_RCONTROL : VK_LCONTROL;
    if (key == VK_MENU) key = extended ? VK_RMENU : VK_LMENU;
    if (key == 0 || key >= 255) return;
    const bool down = !(keyboard.Flags & RI_KEY_BREAK);
    const bool newPress = down && !physicalKeys[key];
    physicalKeys[key] = down;
    if (newPress && key == VK_CAPITAL) capsLock.store(!capsLock.load());
    auto &state = keyStates[key];
    const auto previous = state.load();
    const bool accepted = newPress && cursorOnMonitor();
    const bool displayed = accepted &&
        std::find(std::begin(displayedKeys), std::end(displayedKeys), key) != std::end(displayedKeys);
    if (accepted) noteDesktopActivity(keyboardActivity);
    state.store(keyboard::transition(previous, down && (accepted || keyboard::held(previous)), displayed));
}

LRESULT CALLBACK mouseWindow(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_INPUT) {
        RAWINPUT input{};
        UINT size = sizeof(input);
        const auto bytes = GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &input, &size,
                                           sizeof(RAWINPUTHEADER));
        if (bytes != UINT(-1) && bytes >= sizeof(RAWINPUTHEADER) + sizeof(RAWKEYBOARD) &&
            input.header.dwType == RIM_TYPEKEYBOARD) updateKey(input.data.keyboard);
        if (bytes == sizeof(input) &&
            input.header.dwType == RIM_TYPEMOUSE) {
            const auto flags = input.data.mouse.usButtonFlags;
            if (!cursorOnMonitor()) {
                leftButton.fetch_and(~1ULL);
                rightButton.fetch_and(~1ULL);
                return DefWindowProcW(window, message, wp, lp);
            }
            if (flags & RI_MOUSE_WHEEL) wheelTotal.fetch_add(static_cast<SHORT>(input.data.mouse.usButtonData));
            constexpr USHORT activityFlags = RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN |
                RI_MOUSE_MIDDLE_BUTTON_DOWN | RI_MOUSE_BUTTON_4_DOWN | RI_MOUSE_BUTTON_5_DOWN |
                RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL;
            if ((flags & activityFlags) || (!(input.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) &&
                    (input.data.mouse.lLastX != 0 || input.data.mouse.lLastY != 0)))
                noteDesktopActivity(mouseActivity);
            updateButton(leftButton, flags, RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP);
            updateButton(rightButton, flags, RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP);
            if (!(input.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                totalX.fetch_add(input.data.mouse.lLastX, std::memory_order_relaxed);
                totalY.fetch_add(input.data.mouse.lLastY, std::memory_order_relaxed);
            }
        }
    }
    return DefWindowProcW(window, message, wp, lp);
}

void captureLoop()
{
    WNDCLASSW cls{};
    cls.lpfnWndProc = mouseWindow;
    cls.hInstance = plugin;
    cls.lpszClassName = windowClass;
    const ATOM registered = RegisterClassW(&cls);
    HWND window = registered ? CreateWindowExW(0, windowClass, L"", 0, 0, 0, 0, 0,
                                               HWND_MESSAGE, nullptr, plugin, nullptr) : nullptr;
    RAWINPUTDEVICE devices[] = {{1, 2, RIDEV_INPUTSINK, window}, {1, 6, RIDEV_INPUTSINK, window}};
    captureReady = window && RegisterRawInputDevices(devices, ARRAYSIZE(devices), sizeof(devices[0]));
    SetEvent(readyEvent);
    if (captureReady) {
        while (MsgWaitForMultipleObjects(1, &stopEvent, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
            MSG event;
            while (WaitForSingleObject(stopEvent, 0) == WAIT_TIMEOUT &&
                   PeekMessageW(&event, nullptr, 0, 0, PM_REMOVE))
                DispatchMessageW(&event);
        }
        for (auto &device : devices) {
            device.dwFlags = RIDEV_REMOVE;
            device.hwndTarget = nullptr;
        }
        RegisterRawInputDevices(devices, ARRAYSIZE(devices), sizeof(devices[0]));
    }
    if (window) DestroyWindow(window);
    if (registered) UnregisterClassW(windowClass, plugin);
}

void sendAll(SOCKET client, const std::string &data)
{
    size_t offset = 0;
    while (offset < data.size()) {
        const int count = send(client, data.data() + offset, static_cast<int>(data.size() - offset), 0);
        if (count <= 0) return;
        offset += count;
    }
}

std::string integrationState()
{
    // The loopback server serializes all calls to this function.
    static ULONGLONG desktopCandidate = 0;
    static ULONGLONG confirmedDesktop = 0;
    const auto now = GetTickCount64();
    const auto heartbeat = controllerHeartbeat.load();
    if (!heartbeat || now - heartbeat > 1800) {
        desktopCandidate = confirmedDesktop = 0;
        return "{\"connected\":false,\"active\":\"none\",\"activity\":0}";
    }
    const auto mouse = mouseActivity.load();
    const auto keyboard = keyboardActivity.load();
    const auto desktop = mouse > keyboard ? mouse : keyboard;
    const auto controller = controllerActivity.load();
    if (!controller || confirmedDesktop > controller) {
        confirmedDesktop = desktop;
    } else if (desktop <= controller + controllerEchoMs) {
        desktopCandidate = 0;
    } else {
        if (desktopCandidate <= controller) desktopCandidate = now;
        if (now - desktopCandidate >= desktopSettleMs) confirmedDesktop = desktop;
    }
    const bool controllerActive = controller && controller >= confirmedDesktop;
    const char *active = controllerActive ? "controller" : confirmedDesktop ? "desktop" : "none";
    return std::string("{\"connected\":true,\"active\":\"") + active +
           "\",\"activity\":" + std::to_string(controllerActive ? controller : confirmedDesktop) +
           ",\"mouseActivity\":" + std::to_string(!controllerActive && mouse > controller ? mouse : 0) +
           ",\"keyboardActivity\":" + std::to_string(!controllerActive && keyboard > controller ? keyboard : 0) + "}";
}

void respond(SOCKET client)
{
    const DWORD timeout = 250;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&timeout), sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char *>(&timeout), sizeof(timeout));
    std::string request;
    char buffer[2048];
    const auto deadline = GetTickCount64() + timeout;
    while (request.size() < 8192 && request.find("\r\n\r\n") == std::string::npos) {
        if (GetTickCount64() >= deadline) return;
        const int size = recv(client, buffer, sizeof(buffer), 0);
        if (size <= 0) return;
        request.append(buffer, size);
    }
    const auto end = request.find("\r\n");
    if (end == std::string::npos || request.find("\r\n\r\n") == std::string::npos) return;
    const std::string line = request.substr(0, end);
    std::string headers = "Connection: close\r\nCache-Control: no-store\r\n";
    std::string status = "404 Not Found", body;
    if ((line.rfind("POST /flydigi-sync HTTP/1.", 0) == 0 ||
         line.rfind("POST /flydigi-sync/activity HTTP/1.", 0) == 0) &&
        request.find("\r\nX-InputUI-Link: FlydigiOBSLink\r\n") != std::string::npos) {
        const auto now = GetTickCount64();
        controllerHeartbeat.store(now);
        if (line.rfind("POST /flydigi-sync/activity ", 0) == 0) controllerActivity.store(now);
        status = "200 OK";
        headers += "Content-Type: application/json\r\n";
        body = integrationState();
    } else if (line.rfind("GET /motion HTTP/1.", 0) == 0 || line.rfind("OPTIONS /motion HTTP/1.", 0) == 0) {
        headers += "Access-Control-Allow-Origin: null\r\n"
                   "Access-Control-Allow-Private-Network: true\r\n"
                   "Access-Control-Allow-Methods: GET, OPTIONS\r\n";
        status = "204 No Content";
        if (line.front() == 'G') {
            status = "200 OK";
            headers += "Content-Type: application/json\r\n";
            body = "{\"session\":\"" + session + "\",\"x\":" + std::to_string(totalX.load()) +
                   ",\"y\":" + std::to_string(totalY.load()) +
                   ",\"left\":" + std::to_string(leftButton.load()) +
                   ",\"right\":" + std::to_string(rightButton.load()) +
                   ",\"wheel\":" + std::to_string(wheelTotal.load()) +
                   ",\"cursorAllowed\":" + (cursorOnMonitor() ? "true" : "false") +
                   ",\"integration\":" + integrationState() + "}";
        }
    } else if (line.rfind("GET /keys HTTP/1.", 0) == 0) {
        status = "200 OK";
        headers += "Content-Type: application/json\r\n";
        const bool allowed = cursorOnMonitor();
        std::uint32_t snapshot[256]{};
        for (const auto key : displayedKeys) snapshot[key] = keyStates[key].load();
        const auto held = [&](USHORT key) { return allowed && keyboard::held(snapshot[key]); };
        const bool compactKeys[] = {held('Q'), held('W'), held('E'), held('R'), held('A'),
            held('S'), held('D'), held(VK_LSHIFT) || held(VK_RSHIFT),
            held(VK_LCONTROL) || held(VK_RCONTROL), held(VK_SPACE)};
        unsigned compact = 0;
        for (unsigned i = 0; i < ARRAYSIZE(compactKeys); ++i)
            if (compactKeys[i]) compact |= 1u << i;
        body = "{\"session\":\"" + session + "\",\"held\":" + std::to_string(compact) +
               ",\"caps\":" + (allowed && capsLock.load() ? "true" : "false") +
               ",\"cursorAllowed\":" + (allowed ? "true" : "false") + ",\"pressed\":[";
        const char *separator = "";
        for (const auto key : displayedKeys) {
            if (!held(key)) continue;
            body += separator + std::to_string(key);
            separator = ",";
        }
        body += "],\"pressCounts\":{";
        separator = "";
        for (const auto key : displayedKeys) {
            const auto count = keyboard::presses(snapshot[key]);
            if (!count) continue;
            body += separator + std::string("\"") + std::to_string(key) + "\":" + std::to_string(count);
            separator = ",";
        }
        body += "},\"integration\":" + integrationState() + "}";
    } else if (!overlayFolder.empty()) {
        struct Asset { const char *request; const wchar_t *file; const char *type; };
        constexpr Asset assets[] = {
            {"GET / HTTP/1.", L"InputUI.html", "text/html"},
            {"GET /keyboard HTTP/1.", L"Keyboard.html", "text/html"},
            {"GET /config HTTP/1.", L"InputUI.config.json", "application/json"},
            {"GET /overlay-config.js HTTP/1.", L"OverlayConfig.js", "text/javascript"}
        };
        for (const auto &asset : assets) {
            if (line.rfind(asset.request, 0) != 0) continue;
            std::ifstream file(overlayFolder / asset.file, std::ios::binary);
            if (file) {
                status = "200 OK";
                headers += std::string("Content-Type: ") + asset.type + "; charset=utf-8\r\n";
                body.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            break;
        }
    }
    sendAll(client, "HTTP/1.1 " + status + "\r\n" + headers +
                    "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
}

void serve()
{
    auto nextSettingsCheck = GetTickCount64() + 1000;
    while (WaitForSingleObject(stopEvent, 0) == WAIT_TIMEOUT) {
        const auto now = GetTickCount64();
        if (now >= nextSettingsCheck) {
            loadCursorMonitor();
            nextSettingsCheck = now + 1000;
        }
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(listener, &readable);
        timeval interval{0, 100000};
        if (select(0, &readable, nullptr, nullptr, &interval) <= 0) continue;
        const SOCKET client = accept(listener, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;
        respond(client);
        closesocket(client);
    }
}

void cleanup()
{
    if (stopEvent) SetEvent(stopEvent);
    if (server.joinable()) server.join();
    if (capture.joinable()) capture.join();
    if (listener != INVALID_SOCKET) closesocket(listener);
    if (readyEvent) CloseHandle(readyEvent);
    if (stopEvent) CloseHandle(stopEvent);
    WSACleanup();
}
}

extern "C" __declspec(dllexport) void obs_module_set_pointer(void *) {}
extern "C" __declspec(dllexport) uint32_t obs_module_ver() { return 33u << 24; }
extern "C" __declspec(dllexport) const char *obs_module_name() { return "InputUI"; }

extern "C" __declspec(dllexport) bool obs_module_load()
{
    capsLock.store((GetKeyState(VK_CAPITAL) & 1) != 0);
    WSADATA winsock{};
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0) return false;
    try {
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&plugin), &plugin);
        std::wstring modulePath(32768, L'\0');
        const DWORD length = GetModuleFileNameW(plugin, modulePath.data(),
                                                static_cast<DWORD>(modulePath.size()));
        if (!length || length >= modulePath.size()) {
            cleanup();
            return false;
        }
        modulePath.resize(length);
        overlayFolder = std::filesystem::path(modulePath).parent_path() / L"data";
        loadCursorMonitor();
        session = "obs-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64());
        listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        const BOOL exclusive = TRUE;
        if (listener != INVALID_SOCKET &&
            setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                       reinterpret_cast<const char *>(&exclusive), sizeof(exclusive)) == 0 &&
            bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == 0 &&
            listen(listener, SOMAXCONN) == 0) {
            stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            readyEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (stopEvent && readyEvent) {
                capture = std::thread(captureLoop);
                if (WaitForSingleObject(readyEvent, 3000) == WAIT_OBJECT_0 && captureReady) {
                    server = std::thread(serve);
                    return true;
                }
            }
        }
    } catch (...) {
        // Keep startup failures within the OBS module boundary.
    }
    cleanup();
    return false;
}

extern "C" __declspec(dllexport) void obs_module_unload() { cleanup(); }

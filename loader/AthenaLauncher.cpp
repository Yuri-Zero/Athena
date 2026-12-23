// AthenaLauncher.exe - starts v2game.exe suspended, injects Athena.dll into it,
// calls AthenaStart before the game's entry point runs, then resumes the game.
//
// This replaces the old d3d9.dll bootstrap. The game EXE is not modified.
// Build with MSVC x86, e.g.:
//   cl /nologo /EHsc /std:c++20 /MT /utf-8 /O2 /W4 /DUNICODE /D_UNICODE \
//      AthenaLauncher.cpp /link /SUBSYSTEM:WINDOWS /OUT:AthenaLauncher.exe \
//      user32.lib shell32.lib

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr wchar_t kGameExe[] = L"v2game.exe";
constexpr wchar_t kLoaderDll[] = L"Athena.dll";
constexpr wchar_t kLogName[] = L"AthenaLauncher.log";
constexpr wchar_t kTitle[] = L"Athena Launcher";
constexpr wchar_t kVersion[] = L"1.0";
constexpr char kStartExport[] = "AthenaStart";

fs::path g_logPath;
bool g_quiet = false;

struct Handle {
    HANDLE value = nullptr;

    Handle() = default;
    explicit Handle(HANDLE value) : value(value) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;

    ~Handle() {
        if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value);
    }

    HANDLE get() const { return value; }
    explicit operator bool() const { return value && value != INVALID_HANDLE_VALUE; }
};

std::wstring formatError(DWORD error) {
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, error, 0, reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    if (!length || !buffer) return L"Windows 错误 " + std::to_wstring(error);
    std::wstring text(buffer, length);
    LocalFree(buffer);
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' ||
                             text.back() == L' ' || text.back() == L'\t')) {
        text.pop_back();
    }
    return text;
}

void logLine(const wchar_t* format, ...) {
    if (g_logPath.empty()) return;

    wchar_t message[2048]{};
    va_list args;
    va_start(args, format);
    _vsnwprintf_s(message, _countof(message), _TRUNCATE, format, args);
    va_end(args);

    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t line[2300]{};
    _snwprintf_s(line, _countof(line), _TRUNCATE,
                 L"%04u-%02u-%02u %02u:%02u:%02u.%03u  %ls\r\n",
                 now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
                 now.wSecond, now.wMilliseconds, message);

    const int bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1) return;
    std::string utf8(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8.data(), bytes, nullptr, nullptr);

    FILE* file = nullptr;
    if (!_wfopen_s(&file, g_logPath.c_str(), L"ab") && file) {
        fwrite(utf8.c_str(), 1, utf8.size() - 1, file);
        fclose(file);
    }
}

void showMessage(const std::wstring& text, UINT icon) {
    if (!g_quiet) MessageBoxW(nullptr, text.c_str(), kTitle, MB_OK | icon);
}

std::wstring modulePath() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (!length) return {};
        if (length < buffer.size() - 1) {
            buffer.resize(length);
            return buffer;
        }
        if (buffer.size() >= 32768) return buffer;
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring quoteArg(const std::wstring& arg) {
    if (arg.empty()) return L"\"\"";
    bool needsQuotes = false;
    for (wchar_t c : arg) {
        if (c == L' ' || c == L'\t' || c == L'"') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) return arg;

    std::wstring result;
    result.push_back(L'"');
    size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            result.append(backslashes * 2 + 1, L'\\');
            result.push_back(L'"');
            backslashes = 0;
        } else {
            result.append(backslashes, L'\\');
            backslashes = 0;
            result.push_back(c);
        }
    }
    result.append(backslashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

std::optional<std::vector<unsigned char>> readFile(const fs::path& path) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size == 0 || size > 64u * 1024u * 1024u) return std::nullopt;

    std::ifstream stream(path, std::ios::binary);
    if (!stream) return std::nullopt;
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!stream) return std::nullopt;
    return bytes;
}

// Returns the RVA of an exported symbol from a 32-bit PE image. Only used to
// locate AthenaStart inside the already-validated Athena.dll.
std::optional<uint32_t> findExportRva(const fs::path& path, const char* wanted) {
    const auto file = readFile(path);
    if (!file) return std::nullopt;
    const auto& data = *file;

    auto u16 = [&](size_t offset, uint16_t& value) -> bool {
        if (offset + 2 > data.size()) return false;
        value = static_cast<uint16_t>(data[offset] | (static_cast<uint16_t>(data[offset + 1]) << 8));
        return true;
    };
    auto u32 = [&](size_t offset, uint32_t& value) -> bool {
        if (offset + 4 > data.size()) return false;
        value = static_cast<uint32_t>(data[offset]) |
                (static_cast<uint32_t>(data[offset + 1]) << 8) |
                (static_cast<uint32_t>(data[offset + 2]) << 16) |
                (static_cast<uint32_t>(data[offset + 3]) << 24);
        return true;
    };

    uint32_t pe = 0;
    if (!u32(0x3c, pe) || pe + 24 > data.size()) return std::nullopt;
    uint32_t signature = 0;
    if (!u32(pe, signature) || signature != 0x00004550u) return std::nullopt;

    uint16_t machine = 0, sectionCount = 0, optionalSize = 0;
    if (!u16(pe + 4, machine) || !u16(pe + 6, sectionCount) || !u16(pe + 20, optionalSize)) {
        return std::nullopt;
    }
    if (machine != 0x14cu || sectionCount == 0 || sectionCount > 96 || optionalSize < 0x60) {
        return std::nullopt;
    }
    const size_t optional = static_cast<size_t>(pe) + 24;
    if (optional + optionalSize > data.size()) return std::nullopt;
    uint16_t magic = 0;
    if (!u16(optional, magic) || magic != 0x10bu || optionalSize < 104) return std::nullopt;

    uint32_t exportRva = 0, exportSize = 0;
    if (!u32(optional + 96, exportRva) || !u32(optional + 100, exportSize) || exportRva == 0) {
        return std::nullopt;
    }

    const size_t sectionTable = optional + optionalSize;
    auto mapRva = [&](uint32_t rva, uint32_t& fileOffset) -> bool {
        for (uint16_t i = 0; i < sectionCount; ++i) {
            const size_t section = sectionTable + static_cast<size_t>(i) * 40;
            uint32_t virtualSize = 0, virtualAddress = 0, rawSize = 0, rawPointer = 0;
            if (!u32(section + 8, virtualSize) || !u32(section + 12, virtualAddress) ||
                !u32(section + 16, rawSize) || !u32(section + 20, rawPointer)) {
                return false;
            }
            const uint32_t mapped = virtualSize ? virtualSize : rawSize;
            if (rva >= virtualAddress && rva - virtualAddress < mapped) {
                const uint64_t offset = static_cast<uint64_t>(rawPointer) + (rva - virtualAddress);
                if (offset >= data.size()) return false;
                fileOffset = static_cast<uint32_t>(offset);
                return true;
            }
        }
        return false;
    };

    uint32_t exportOffset = 0;
    if (!mapRva(exportRva, exportOffset) || static_cast<size_t>(exportOffset) + 40 > data.size()) {
        return std::nullopt;
    }

    uint32_t functionCount = 0, nameCount = 0, functionsRva = 0, namesRva = 0, ordinalsRva = 0;
    if (!u32(exportOffset + 20, functionCount) || !u32(exportOffset + 24, nameCount) ||
        !u32(exportOffset + 28, functionsRva) || !u32(exportOffset + 32, namesRva) ||
        !u32(exportOffset + 36, ordinalsRva)) {
        return std::nullopt;
    }
    if (nameCount == 0 || nameCount > 65536 || functionCount == 0 || functionCount > 65536) {
        return std::nullopt;
    }

    uint32_t functionsOffset = 0, namesOffset = 0, ordinalsOffset = 0;
    if (!mapRva(functionsRva, functionsOffset) || !mapRva(namesRva, namesOffset) ||
        !mapRva(ordinalsRva, ordinalsOffset)) {
        return std::nullopt;
    }

    const size_t wantedLength = std::strlen(wanted);
    for (uint32_t i = 0; i < nameCount; ++i) {
        uint32_t nameRva = 0;
        if (!u32(static_cast<size_t>(namesOffset) + static_cast<size_t>(i) * 4, nameRva)) {
            return std::nullopt;
        }
        uint32_t nameOffset = 0;
        if (!mapRva(nameRva, nameOffset)) continue;
        if (static_cast<size_t>(nameOffset) + wantedLength + 1 > data.size()) continue;
        if (std::memcmp(data.data() + nameOffset, wanted, wantedLength + 1) != 0) continue;

        uint16_t ordinal = 0;
        if (!u16(static_cast<size_t>(ordinalsOffset) + static_cast<size_t>(i) * 2, ordinal) ||
            ordinal >= functionCount) {
            return std::nullopt;
        }
        uint32_t functionRva = 0;
        if (!u32(static_cast<size_t>(functionsOffset) + static_cast<size_t>(ordinal) * 4, functionRva) ||
            functionRva == 0) {
            return std::nullopt;
        }
        if (functionRva >= exportRva && functionRva - exportRva < exportSize) {
            return std::nullopt;  // forwarded export, not a local function
        }
        return functionRva;
    }
    return std::nullopt;
}

enum class ThreadState { Completed, Timeout, Failed };

struct ThreadResult {
    ThreadState state = ThreadState::Failed;
    DWORD exitCode = 0;
    DWORD error = 0;
};

ThreadResult runRemoteThread(HANDLE process, LPTHREAD_START_ROUTINE start, void* parameter,
                             DWORD timeoutMs) {
    ThreadResult result;
    HANDLE thread = CreateRemoteThread(process, nullptr, 0, start, parameter, 0, nullptr);
    if (!thread) {
        result.error = GetLastError();
        return result;
    }
    const DWORD wait = WaitForSingleObject(thread, timeoutMs);
    if (wait == WAIT_OBJECT_0) {
        if (GetExitCodeThread(thread, &result.exitCode)) {
            result.state = ThreadState::Completed;
        } else {
            result.error = GetLastError();
        }
    } else if (wait == WAIT_TIMEOUT) {
        result.state = ThreadState::Timeout;
        result.error = ERROR_TIMEOUT;
    } else {
        result.error = GetLastError();
    }
    CloseHandle(thread);
    return result;
}

bool writeRemote(HANDLE process, void* remote, const void* data, size_t size) {
    SIZE_T written = 0;
    return WriteProcessMemory(process, remote, data, size, &written) && written == size;
}

struct Options {
    bool quiet = false;
    bool wait = false;
    bool noInject = false;
    std::vector<std::wstring> forwarded;
};

void parseOptions(int argc, wchar_t** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--quiet") {
            options.quiet = true;
        } else if (arg == L"--wait") {
            options.wait = true;
        } else if (arg == L"--no-inject") {
            options.noInject = true;
        } else if (arg == L"--") {
            for (int j = i + 1; j < argc; ++j) options.forwarded.emplace_back(argv[j]);
            break;
        } else {
            options.forwarded.emplace_back(arg);
        }
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    try {
        const std::wstring launcher = modulePath();
        if (launcher.empty()) {
            showMessage(L"无法取得 AthenaLauncher.exe 的路径。", MB_ICONERROR);
            return 1;
        }
        const fs::path gameDir = fs::path(launcher).parent_path();
        g_logPath = gameDir / kLogName;

        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (!argv) {
            logLine(L"CommandLineToArgvW failed: %lu", GetLastError());
            showMessage(L"无法读取命令行参数。", MB_ICONERROR);
            return 1;
        }
        Options options;
        parseOptions(argc, argv, options);
        LocalFree(argv);
        g_quiet = options.quiet;

        logLine(L"AthenaLauncher %ls (x86) starting", kVersion);
        logLine(L"game dir: %ls", gameDir.c_str());
        for (size_t i = 0; i < options.forwarded.size(); ++i) {
            logLine(L"arg[%zu]: %ls", i, options.forwarded[i].c_str());
        }

        const fs::path gameExe = gameDir / kGameExe;
        const fs::path loaderDll = gameDir / kLoaderDll;
        std::error_code ec;
        if (!fs::is_regular_file(gameExe, ec)) {
            const std::wstring message = L"未找到 " + gameExe.wstring() +
                                         L"。请把 AthenaLauncher.exe 放在 v2game.exe 所在的游戏根目录。";
            logLine(L"error: %ls", message.c_str());
            showMessage(message, MB_ICONERROR);
            return 1;
        }
        if (fs::is_regular_file(gameDir / L"d3d9.dll", ec)) {
            logLine(L"note: legacy d3d9.dll is present; it is not used by AthenaLauncher and can be removed");
        }

        bool inject = !options.noInject;
        uint32_t startRva = 0;
        std::wstring precheckWarning;
        if (inject) {
            if (!fs::is_regular_file(loaderDll, ec)) {
                inject = false;
                precheckWarning = L"未找到 " + loaderDll.wstring() +
                                  L"。游戏仍会启动，但 Athena 插件不会加载。";
            } else {
                const auto rva = findExportRva(loaderDll, kStartExport);
                if (!rva) {
                    inject = false;
                    precheckWarning = L"无法从 Athena.dll 读取 AthenaStart 导出；"
                                      L"请确认 Athena.dll 是 32 位插件加载器且文件完整。游戏仍会启动。";
                } else {
                    startRva = *rva;
                }
            }
            if (!inject) {
                logLine(L"warning: %ls", precheckWarning.c_str());
                showMessage(precheckWarning, MB_ICONWARNING);
            }
        }

        std::wstring commandLine = quoteArg(gameExe.wstring());
        for (const auto& arg : options.forwarded) {
            commandLine.push_back(L' ');
            commandLine += quoteArg(arg);
        }
        std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
        mutableCommand.push_back(L'\0');

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(gameExe.c_str(), mutableCommand.data(), nullptr, nullptr, FALSE,
                            CREATE_SUSPENDED, nullptr, gameDir.c_str(), &startup, &process)) {
            const DWORD error = GetLastError();
            const std::wstring message = L"无法启动 v2game.exe（" + formatError(error) + L"）。";
            logLine(L"CreateProcessW failed: %lu (%ls)", error, formatError(error).c_str());
            showMessage(message, MB_ICONERROR);
            return 1;
        }
        Handle processHandle(process.hProcess);
        Handle threadHandle(process.hThread);
        logLine(L"started v2game.exe pid=%lu", process.dwProcessId);

        bool fatalInjection = false;
        std::wstring injectionError;

        if (inject) {
            HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
            const auto loadLibrary = kernel32
                ? reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(kernel32, "LoadLibraryW"))
                : nullptr;
            if (!loadLibrary) {
                injectionError = L"无法解析 LoadLibraryW；Athena 未注入。";
                logLine(L"GetProcAddress(LoadLibraryW) failed: %lu", GetLastError());
                inject = false;
            } else {
                const std::wstring loaderText = loaderDll.wstring();
                const size_t pathBytes = (loaderText.size() + 1) * sizeof(wchar_t);
                void* remotePath = VirtualAllocEx(processHandle.get(), nullptr, pathBytes,
                                                  MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
                if (!remotePath) {
                    const DWORD error = GetLastError();
                    injectionError = L"无法在游戏进程中分配内存（" + formatError(error) + L"）；Athena 未注入。";
                    logLine(L"VirtualAllocEx(path) failed: %lu (%ls)", error, formatError(error).c_str());
                    inject = false;
                } else if (!writeRemote(processHandle.get(), remotePath, loaderText.c_str(), pathBytes)) {
                    const DWORD error = GetLastError();
                    VirtualFreeEx(processHandle.get(), remotePath, 0, MEM_RELEASE);
                    injectionError = L"无法写入 Athena.dll 路径（" + formatError(error) + L"）；Athena 未注入。";
                    logLine(L"WriteProcessMemory(path) failed: %lu (%ls)", error, formatError(error).c_str());
                    inject = false;
                } else {
                    const ThreadResult loadResult = runRemoteThread(processHandle.get(), loadLibrary,
                                                                    remotePath, 30000);
                    if (loadResult.state != ThreadState::Timeout) {
                        VirtualFreeEx(processHandle.get(), remotePath, 0, MEM_RELEASE);
                    }
                    if (loadResult.state == ThreadState::Timeout) {
                        fatalInjection = true;
                        injectionError = L"加载 Athena.dll 超时，游戏已停止。";
                        logLine(L"LoadLibraryW remote thread timed out");
                    } else if (loadResult.state == ThreadState::Failed) {
                        injectionError = L"无法创建远程线程加载 Athena.dll（" + formatError(loadResult.error) +
                                         L"）；Athena 未注入。";
                        logLine(L"LoadLibraryW remote thread failed: %lu (%ls)",
                                loadResult.error, formatError(loadResult.error).c_str());
                        inject = false;
                    } else if (loadResult.exitCode == 0) {
                        injectionError = L"Athena.dll 加载失败；游戏仍会启动，但插件不会加载。";
                        logLine(L"LoadLibraryW returned 0; Athena.dll was not loaded");
                        inject = false;
                    } else {
                        const uintptr_t moduleBase = static_cast<uintptr_t>(loadResult.exitCode);
                        const uintptr_t startAddress = moduleBase + startRva;
                        logLine(L"Athena.dll loaded at 0x%08X; AthenaStart RVA=0x%X address=0x%08X",
                                static_cast<unsigned>(moduleBase), startRva, static_cast<unsigned>(startAddress));

                        std::vector<unsigned char> stub;
                        stub.reserve(10);
                        stub.push_back(0xb8);  // mov eax, startAddress
                        for (unsigned shift = 0; shift < 32; shift += 8) {
                            stub.push_back(static_cast<unsigned char>((startAddress >> shift) & 0xff));
                        }
                        stub.push_back(0xff);  // call eax
                        stub.push_back(0xd0);
                        stub.push_back(0xc2);  // ret 4 (thread start stdcall cleanup)
                        stub.push_back(0x04);
                        stub.push_back(0x00);

                        void* remoteStub = VirtualAllocEx(processHandle.get(), nullptr, stub.size(),
                                                          MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
                        if (!remoteStub) {
                            const DWORD error = GetLastError();
                            injectionError = L"无法在游戏进程中分配调用入口（" + formatError(error) +
                                             L"）；Athena 未初始化。";
                            logLine(L"VirtualAllocEx(stub) failed: %lu (%ls)", error, formatError(error).c_str());
                            inject = false;
                        } else if (!writeRemote(processHandle.get(), remoteStub, stub.data(), stub.size())) {
                            const DWORD error = GetLastError();
                            VirtualFreeEx(processHandle.get(), remoteStub, 0, MEM_RELEASE);
                            injectionError = L"无法写入调用入口（" + formatError(error) + L"）；Athena 未初始化。";
                            logLine(L"WriteProcessMemory(stub) failed: %lu (%ls)", error, formatError(error).c_str());
                            inject = false;
                        } else {
                            FlushInstructionCache(processHandle.get(), remoteStub, stub.size());
                            const ThreadResult startThread = runRemoteThread(
                                processHandle.get(), reinterpret_cast<LPTHREAD_START_ROUTINE>(remoteStub),
                                nullptr, 60000);
                            if (startThread.state != ThreadState::Timeout) {
                                VirtualFreeEx(processHandle.get(), remoteStub, 0, MEM_RELEASE);
                            }
                            if (startThread.state == ThreadState::Timeout) {
                                fatalInjection = true;
                                injectionError = L"AthenaStart 初始化超时，游戏已停止。";
                                logLine(L"AthenaStart remote thread timed out");
                            } else if (startThread.state == ThreadState::Failed) {
                                fatalInjection = true;
                                injectionError = L"无法执行 AthenaStart（" + formatError(startThread.error) +
                                                 L"），游戏已停止。";
                                logLine(L"AthenaStart remote thread failed: %lu (%ls)",
                                        startThread.error, formatError(startThread.error).c_str());
                            } else {
                                logLine(L"AthenaStart returned %lu", startThread.exitCode);
                            }
                        }
                    }
                }
            }
        }

        if (fatalInjection) {
            logLine(L"fatal: %ls", injectionError.c_str());
            TerminateProcess(processHandle.get(), 1);
            showMessage(injectionError, MB_ICONERROR);
            return 1;
        }
        if (!injectionError.empty()) {
            logLine(L"warning: %ls", injectionError.c_str());
            showMessage(injectionError, MB_ICONWARNING);
        }

        if (ResumeThread(threadHandle.get()) == static_cast<DWORD>(-1)) {
            const DWORD error = GetLastError();
            logLine(L"ResumeThread failed: %lu (%ls)", error, formatError(error).c_str());
            TerminateProcess(processHandle.get(), 1);
            showMessage(L"无法恢复游戏主线程（" + formatError(error) + L"）。", MB_ICONERROR);
            return 1;
        }
        logLine(L"v2game.exe resumed");

        if (options.wait) {
            WaitForSingleObject(processHandle.get(), INFINITE);
            DWORD exitCode = 0;
            if (GetExitCodeProcess(processHandle.get(), &exitCode)) {
                logLine(L"v2game.exe exited with code %lu", exitCode);
            }
        }
        return 0;
    } catch (const std::exception& error) {
        logLine(L"unhandled exception: %hs", error.what());
        showMessage(L"AthenaLauncher 发生异常，游戏未启动。", MB_ICONERROR);
        return 1;
    } catch (...) {
        logLine(L"unhandled unknown exception");
        showMessage(L"AthenaLauncher 发生异常，游戏未启动。", MB_ICONERROR);
        return 1;
    }
}

// platform.cpp (Windows) — the system's part of kairophoto on Windows. Paths are UTF-8 outside, wide inside.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <thread>
#include "platform/platform.hpp"

namespace kp::platform {
namespace fs = std::filesystem;

static std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}
static std::string narrow(const wchar_t* w, size_t len) {
    if (!len) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w, int(len), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, int(len), s.data(), n, nullptr, nullptr);
    return s;
}
static std::string narrow(const std::wstring& w) { return narrow(w.data(), w.size()); }

// \\?\ in front of a long absolute path: past MAX_PATH the plain form is refused by some calls
static std::wstring longw(const std::string& path) {
    std::wstring w = widen(path);
    for (auto& c : w) if (c == L'/') c = L'\\';
    if (w.size() >= 240 && w.rfind(L"\\\\", 0) != 0 && w.size() > 2 && w[1] == L':') return L"\\\\?\\" + w;
    return w;
}
static std::string last_error() {
    DWORD e = GetLastError();
    wchar_t* buf = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, (LPWSTR)&buf, 0, nullptr);
    std::string m = buf ? narrow(buf, wcslen(buf)) : "error " + std::to_string(e);
    if (buf) LocalFree(buf);
    while (!m.empty() && (m.back() == '\n' || m.back() == '\r' || m.back() == '.')) m.pop_back();
    return m;
}
static int64_t filetime_ms(const FILETIME& ft) {
    const uint64_t t = (uint64_t(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;     // 100 ns since 1601
    return int64_t(t / 10000) - 11644473600000LL;
}

char separator() { return '\\'; }
std::string key_of(const std::string& path) {
    std::wstring w = widen(path);
    CharLowerBuffW(w.data(), DWORD(w.size()));
    for (auto& c : w) if (c == L'/') c = L'\\';
    return narrow(w);
}
std::string absolute(const std::string& path) {
    std::wstring w = widen(path), out(32768, L'\0');
    DWORD n = GetFullPathNameW(w.c_str(), DWORD(out.size()), out.data(), nullptr);
    if (!n || n >= out.size()) return path;
    out.resize(n);
    while (out.size() > 3 && (out.back() == L'\\' || out.back() == L'/')) out.pop_back();
    return narrow(out);
}
bool is_dir(const std::string& path) { DWORD a = GetFileAttributesW(longw(path).c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
bool exists(const std::string& path) { return GetFileAttributesW(longw(path).c_str()) != INVALID_FILE_ATTRIBUTES; }
bool stat_file(const std::string& path, uint64_t& size, int64_t& mtime) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(longw(path).c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    size = (uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
    mtime = filetime_ms(d.ftLastWriteTime);
    return true;
}
bool make_dirs(const std::string& path) {
    std::error_code ec;
    fs::create_directories(fs::path(longw(path)), ec);
    return is_dir(path);
}

void walk(const std::string& root, const std::vector<std::string>& skip, const std::function<void(const DirEntry&)>& on_file,
          const std::function<void(const std::string&, const std::string&)>& on_error, const std::function<bool(const std::string&)>& skip_dir) {
    std::vector<std::string> skip_keys;
    for (auto& s : skip) skip_keys.push_back(key_of(absolute(s)));
    std::vector<std::string> stack{absolute(root)};
    while (!stack.empty()) {
        std::string dir = stack.back();
        stack.pop_back();
        WIN32_FIND_DATAW d;
        // the basic form (no short names) and large fetches: one call returns many entries, sizes and times included
        HANDLE h = FindFirstFileExW((longw(dir) + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) { if (GetLastError() != ERROR_FILE_NOT_FOUND) on_error(dir, last_error()); continue; }
        std::vector<std::string> subdirs;
        do {
            const wchar_t* n = d.cFileName;
            if (!wcscmp(n, L".") || !wcscmp(n, L"..")) continue;
            std::string full = dir + (dir.back() == '\\' ? "" : "\\") + narrow(n, wcslen(n));
            if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (d.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
                if (n[0] == L'.' || !_wcsicmp(n, L"$RECYCLE.BIN") || !_wcsicmp(n, L"System Volume Information")) continue;
                const std::string k = key_of(full);
                if (std::find(skip_keys.begin(), skip_keys.end(), k) != skip_keys.end()) continue;
                if (skip_dir && skip_dir(full)) continue;
                subdirs.push_back(full);
                continue;
            }
            if (d.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
            DirEntry e;
            e.path = full;
            e.size = (uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
            e.mtime = filetime_ms(d.ftLastWriteTime);
            e.created = filetime_ms(d.ftCreationTime);
            on_file(e);
        } while (FindNextFileW(h, &d));
        FindClose(h);
        std::sort(subdirs.rbegin(), subdirs.rend());                    // popped in name order
        for (auto& s : subdirs) stack.push_back(s);
    }
}

bool remove_file(const std::string& path) { return DeleteFileW(longw(path).c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND; }

bool read_file(const std::string& path, std::string& out, std::string& error) {
    HANDLE h = CreateFileW(longw(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) { error = last_error(); return false; }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart > (int64_t(4) << 30)) { error = "cannot read its size, or it is larger than 4 GB"; CloseHandle(h); return false; }
    out.resize(size_t(sz.QuadPart));
    size_t done = 0;
    while (done < out.size()) {
        DWORD got = 0, want = DWORD(std::min<size_t>(out.size() - done, size_t(64) << 20));
        if (!ReadFile(h, out.data() + done, want, &got, nullptr)) { error = last_error(); CloseHandle(h); return false; }
        if (!got) break;
        done += got;
    }
    CloseHandle(h);
    out.resize(done);
    return true;
}

bool read_part(const std::string& path, uint64_t offset, size_t len, std::string& out, std::string& error) {
    HANDLE h = CreateFileW(longw(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { error = last_error(); return false; }
    LARGE_INTEGER at;
    at.QuadPart = int64_t(offset);
    out.resize(len);
    DWORD got = 0;
    const bool ok = SetFilePointerEx(h, at, nullptr, FILE_BEGIN) && ReadFile(h, out.data(), DWORD(len), &got, nullptr);
    if (!ok) error = last_error();
    CloseHandle(h);
    out.resize(got);
    return ok;
}

static void (*g_interrupt)() = nullptr;
static BOOL WINAPI console_handler(DWORD) { if (g_interrupt) { auto f = g_interrupt; g_interrupt = nullptr; f(); return TRUE; } return FALSE; }
void on_interrupt(void (*f)()) { g_interrupt = f; SetConsoleCtrlHandler(console_handler, TRUE); }

std::FILE* open_append(const std::string& path) { return _wfopen(longw(path).c_str(), L"ab"); }

bool write_file_atomic(const std::string& path, const void* data, size_t size, std::string& error) {
    const std::string tmp = path + ".tmp" + std::to_string(GetCurrentThreadId());
    HANDLE h = CreateFileW(longw(tmp).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { error = last_error(); return false; }
    DWORD put = 0;
    const bool ok = WriteFile(h, data, DWORD(size), &put, nullptr) && put == size;
    CloseHandle(h);
    if (!ok || !MoveFileExW(longw(tmp).c_str(), longw(path).c_str(), MOVEFILE_REPLACE_EXISTING)) { error = last_error(); DeleteFileW(longw(tmp).c_str()); return false; }
    return true;
}

bool move_file(const std::string& from, const std::string& to, std::string& error) {
    if (exists(to)) { error = "already there: " + to; return false; }
    const size_t cut = to.find_last_of("\\/");
    if (cut != std::string::npos && !make_dirs(to.substr(0, cut))) { error = "cannot make the folder " + to.substr(0, cut); return false; }
    uint64_t size = 0, size2 = 0;
    int64_t t = 0;
    if (!stat_file(from, size, t)) { error = "not there any more: " + from; return false; }
    if (MoveFileExW(longw(from).c_str(), longw(to).c_str(), MOVEFILE_WRITE_THROUGH)) return true;    // same drive: a rename
    if (GetLastError() != ERROR_NOT_SAME_DEVICE) { error = last_error(); return false; }
    if (!CopyFileExW(longw(from).c_str(), longw(to).c_str(), nullptr, nullptr, nullptr, COPY_FILE_FAIL_IF_EXISTS)) { error = last_error(); return false; }
    if (!stat_file(to, size2, t) || size2 != size) { error = "the copy came out wrong; the original is kept"; DeleteFileW(longw(to).c_str()); return false; }
    if (!DeleteFileW(longw(from).c_str())) { error = "copied, but the original could not be removed: " + last_error(); return false; }
    return true;
}

int64_t created_ms(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(longw(path).c_str(), GetFileExInfoStandard, &a)) return 0;
    return filetime_ms(a.ftCreationTime);
}

static HANDLE open_read(const std::string& path, DWORD flags) {
    return CreateFileW(longw(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, flags, nullptr);
}

int same_file(const std::string& a, const std::string& b) {
    HANDLE ha = open_read(a, 0), hb = open_read(b, 0);
    int r = -1;
    BY_HANDLE_FILE_INFORMATION ia, ib;
    if (ha != INVALID_HANDLE_VALUE && hb != INVALID_HANDLE_VALUE && GetFileInformationByHandle(ha, &ia) && GetFileInformationByHandle(hb, &ib))
        r = ia.dwVolumeSerialNumber == ib.dwVolumeSerialNumber && ia.nFileIndexHigh == ib.nFileIndexHigh && ia.nFileIndexLow == ib.nFileIndexLow;
    if (ha != INVALID_HANDLE_VALUE) CloseHandle(ha);
    if (hb != INVALID_HANDLE_VALUE) CloseHandle(hb);
    return r;
}

int same_bytes(const std::string& a, const std::string& b, std::string& error) {
    HANDLE ha = open_read(a, FILE_FLAG_SEQUENTIAL_SCAN);
    if (ha == INVALID_HANDLE_VALUE) { error = "cannot read " + a + ": " + last_error(); return -1; }
    HANDLE hb = open_read(b, FILE_FLAG_SEQUENTIAL_SCAN);
    if (hb == INVALID_HANDLE_VALUE) { error = "cannot read " + b + ": " + last_error(); CloseHandle(ha); return -1; }
    int r = -1;
    LARGE_INTEGER sa, sb;
    if (!GetFileSizeEx(ha, &sa) || !GetFileSizeEx(hb, &sb)) error = last_error();
    else if (sa.QuadPart != sb.QuadPart) r = 0;
    else {
        const DWORD chunk = DWORD(4) << 20;
        std::string ba(chunk, '\0'), bb(chunk, '\0');
        int64_t left = sa.QuadPart;
        r = 1;
        while (left > 0) {
            DWORD ga = 0, gb = 0;
            const DWORD want = DWORD(std::min<int64_t>(left, chunk));
            if (!ReadFile(ha, ba.data(), want, &ga, nullptr) || !ReadFile(hb, bb.data(), want, &gb, nullptr)) { error = last_error(); r = -1; break; }
            if (ga != want || gb != want) { error = "a file changed while it was read"; r = -1; break; }
            if (std::memcmp(ba.data(), bb.data(), want) != 0) { r = 0; break; }
            left -= want;
        }
    }
    CloseHandle(ha);
    CloseHandle(hb);
    return r;
}

static int remove_empty_below(const std::wstring& dir, bool& empty) {
    int removed = 0;
    empty = true;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) { empty = false; return 0; }
    do {
        if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue;
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            const std::wstring sub = dir + L"\\" + d.cFileName;
            bool sub_empty = false;
            removed += remove_empty_below(sub, sub_empty);
            if (sub_empty && RemoveDirectoryW(sub.c_str())) removed++;
            else empty = false;
        } else empty = false;
    } while (FindNextFileW(h, &d));
    FindClose(h);
    return removed;
}
int remove_empty_dirs(const std::string& root) {
    bool empty = false;
    std::wstring w = longw(absolute(root));
    while (!w.empty() && w.back() == L'\\') w.pop_back();
    return remove_empty_below(w, empty);
}

std::string data_dir() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::string base = n && n < MAX_PATH ? narrow(buf, n) : exe_dir();
    return base + "\\KairoPhoto";
}
std::string exe_dir() {
    std::wstring w(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, w.data(), DWORD(w.size()));
    w.resize(n);
    const size_t cut = w.find_last_of(L"\\/");
    return narrow(cut == std::wstring::npos ? w : w.substr(0, cut));
}
std::string find_program(const std::string& name) {
    for (const std::string& p : {exe_dir() + "\\" + name + ".exe", exe_dir() + "\\ffmpeg\\" + name + ".exe"}) if (exists(p)) return p;
    wchar_t buf[MAX_PATH];
    if (SearchPathW(nullptr, widen(name).c_str(), L".exe", MAX_PATH, buf, nullptr)) return narrow(buf, wcslen(buf));
    return "";
}

static std::wstring quote_arg(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
    std::wstring q = L"\"";
    size_t slashes = 0;
    for (wchar_t c : a) {
        if (c == L'\\') { slashes++; continue; }
        if (c == L'"') q.append(slashes * 2 + 1, L'\\'); else q.append(slashes, L'\\');
        slashes = 0;
        q += c;
    }
    q.append(slashes * 2, L'\\');
    return q + L"\"";
}

bool run(const std::vector<std::string>& args, std::string& out, int timeout_ms, std::string& error, const std::atomic<bool>* stop) {
    out.clear();
    std::wstring cmd;
    for (auto& a : args) cmd += (cmd.empty() ? L"" : L" ") + quote_arg(widen(a));
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 1 << 20)) { error = last_error(); return false; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = nul;
    PROCESS_INFORMATION pi{};
    HANDLE job = nullptr;
    if (stop) {                                 // the program and all it starts: one job, ended when its handle closes
        job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    }
    const BOOL started = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | (job ? CREATE_SUSPENDED : 0), nullptr, nullptr, &si, &pi);
    if (started && job) { AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); }
    CloseHandle(wr);
    CloseHandle(nul);
    if (!started) { error = "cannot start " + args[0] + ": " + last_error(); CloseHandle(rd); if (job) CloseHandle(job); return false; }
    std::thread reader([&] {
        char buf[1 << 16];
        DWORD got;
        while (ReadFile(rd, buf, sizeof buf, &got, nullptr) && got) out.append(buf, got);
    });
    DWORD w = WAIT_TIMEOUT;
    bool ended = false;
    if (!stop) w = WaitForSingleObject(pi.hProcess, timeout_ms > 0 ? DWORD(timeout_ms) : INFINITE);
    else for (ULONGLONG t0 = GetTickCount64(); (w = WaitForSingleObject(pi.hProcess, 200)) == WAIT_TIMEOUT;) {
        if ((ended = stop->load())) break;
        if (timeout_ms > 0 && GetTickCount64() - t0 > ULONGLONG(timeout_ms)) break;
    }
    if (w == WAIT_TIMEOUT) { if (job) TerminateJobObject(job, 1); TerminateProcess(pi.hProcess, 1); }
    WaitForSingleObject(pi.hProcess, INFINITE);
    reader.join();
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(rd);
    if (job) CloseHandle(job);
    if (ended) { error = "stopped"; return false; }
    if (w == WAIT_TIMEOUT) { error = args[0] + " took longer than " + std::to_string(timeout_ms / 1000) + " s"; return false; }
    if (code != 0) { error = args[0] + " failed (exit code " + std::to_string(code) + ")"; return false; }
    return true;
}

std::vector<std::string> lan_addresses() {
    std::vector<std::string> out;
    ULONG len = 16 << 10;
    std::vector<char> buf(len);
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr,
                             reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &len) == ERROR_BUFFER_OVERFLOW) {
        buf.resize(len);
        if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr,
                                 reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &len) != NO_ERROR) return out;
    }
    for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            char s[64];
            auto* in = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
            if (inet_ntop(AF_INET, &in->sin_addr, s, sizeof s) && strncmp(s, "169.254.", 8) != 0) out.push_back(s);
        }
    }
    return out;
}

std::string random_token(int bytes) {
    std::vector<unsigned char> b(static_cast<size_t>(bytes));
    BCryptGenRandom(nullptr, b.data(), ULONG(b.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    static const char* hex = "0123456789abcdef";
    std::string s;
    for (unsigned char c : b) { s += hex[c >> 4]; s += hex[c & 15]; }
    return s;
}

int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

std::string native(std::string path) { for (char& c : path) if (c == '/') c = '\\'; return path; }
void local_tm(int64_t secs, std::tm& out) { const time_t t = time_t(secs); localtime_s(&out, &t); }

}  // namespace kp::platform

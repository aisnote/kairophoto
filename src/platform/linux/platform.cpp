// platform.cpp (Linux) — the system's part of kairophoto on Linux. Paths are UTF-8 bytes as the kernel keeps them.
#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>
#include "platform/platform.hpp"

extern char** environ;

namespace kp::platform {
namespace fs = std::filesystem;

static std::string err_text(int e) { return std::strerror(e); }
static int64_t ts_ms(const struct timespec& t) { return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000; }
static int64_t sx_ms(const struct statx_timestamp& t) { return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000; }

int64_t created_ms(const std::string& path) {
    struct statx sx;
    if (::statx(AT_FDCWD, path.c_str(), 0, STATX_BTIME, &sx) != 0 || !(sx.stx_mask & STATX_BTIME)) return 0;
    return sx_ms(sx.stx_btime);
}

char separator() { return '/'; }
std::string native(std::string path) { return path; }
std::string key_of(const std::string& path) { return path; }                 // Linux names are case-sensitive
std::string absolute(const std::string& path) {
    std::error_code ec;
    std::string s = fs::absolute(fs::path(path), ec).lexically_normal().string();
    if (ec) return path;
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    return s;
}
bool is_dir(const std::string& path) { struct stat st; return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
bool exists(const std::string& path) { struct stat st; return ::lstat(path.c_str(), &st) == 0; }
bool stat_file(const std::string& path, uint64_t& size, int64_t& mtime) {
    struct stat st;
    if (::stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
    size = uint64_t(st.st_size);
    mtime = ts_ms(st.st_mtim);
    return true;
}
bool make_dirs(const std::string& path) {
    std::error_code ec;
    fs::create_directories(fs::path(path), ec);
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
        DIR* d = ::opendir(dir.c_str());
        if (!d) { if (errno != ENOENT) on_error(dir, err_text(errno)); continue; }
        const int dfd = ::dirfd(d);
        std::vector<std::string> subdirs;
        while (struct dirent* e = ::readdir(d)) {
            const char* n = e->d_name;
            if (!std::strcmp(n, ".") || !std::strcmp(n, "..")) continue;
            const std::string full = dir + (dir.back() == '/' ? "" : "/") + n;
            struct statx sx;
            // no symlinks followed (Windows: reparse points are not entered); the size and times come from the same call
            if (::statx(dfd, n, AT_SYMLINK_NOFOLLOW, STATX_BASIC_STATS | STATX_BTIME, &sx) != 0) { on_error(full, err_text(errno)); continue; }
            if (S_ISDIR(sx.stx_mode)) {
                if (n[0] == '.' || !std::strcmp(n, "lost+found")) continue;
                const std::string k = key_of(full);
                if (std::find(skip_keys.begin(), skip_keys.end(), k) != skip_keys.end()) continue;
                if (skip_dir && skip_dir(full)) continue;
                subdirs.push_back(full);
                continue;
            }
            if (!S_ISREG(sx.stx_mode) || n[0] == '.') continue;             // hidden files, like hidden ones on Windows
            DirEntry de;
            de.path = full;
            de.size = uint64_t(sx.stx_size);
            de.mtime = sx_ms(sx.stx_mtime);
            de.created = (sx.stx_mask & STATX_BTIME) ? sx_ms(sx.stx_btime) : 0;   // not every file system keeps it
            on_file(de);
        }
        ::closedir(d);
        std::sort(subdirs.rbegin(), subdirs.rend());                    // popped in name order
        for (auto& s : subdirs) stack.push_back(s);
    }
}

bool remove_file(const std::string& path) { return ::unlink(path.c_str()) == 0 || errno == ENOENT || errno == ENOTDIR; }

bool read_file(const std::string& path, std::string& out, std::string& error) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) { error = err_text(errno); return false; }
    struct stat st;
    if (::fstat(fd, &st) != 0 || st.st_size > (int64_t(4) << 30)) { error = "cannot read its size, or it is larger than 4 GB"; ::close(fd); return false; }
    ::posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
    out.resize(size_t(st.st_size));
    size_t done = 0;
    while (done < out.size()) {
        const ssize_t got = ::read(fd, out.data() + done, std::min<size_t>(out.size() - done, size_t(64) << 20));
        if (got < 0) { if (errno == EINTR) continue; error = err_text(errno); ::close(fd); return false; }
        if (!got) break;
        done += size_t(got);
    }
    ::close(fd);
    out.resize(done);
    return true;
}

bool read_part(const std::string& path, uint64_t offset, size_t len, std::string& out, std::string& error) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) { error = err_text(errno); return false; }
    out.resize(len);
    size_t done = 0;
    bool ok = true;
    while (done < len) {
        const ssize_t got = ::pread(fd, out.data() + done, len - done, off_t(offset + done));
        if (got < 0) { if (errno == EINTR) continue; error = err_text(errno); ok = false; break; }
        if (!got) break;
        done += size_t(got);
    }
    ::close(fd);
    out.resize(done);
    return ok;
}

// Ctrl+C / SIGTERM: the callback runs once on a thread of its own (as Windows runs console handlers), not inside the
// signal handler; a second signal ends the process as usual.
static void (*g_interrupt)() = nullptr;
void on_interrupt(void (*f)()) {
    g_interrupt = f;
    static bool started = false;
    if (started) return;
    started = true;
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &set, nullptr);                          // threads started later inherit the mask
    std::thread([set] {
        int sig = 0;
        sigwait(&set, &sig);
        if (auto f = g_interrupt) { g_interrupt = nullptr; f(); }
        sigset_t s2 = set;
        pthread_sigmask(SIG_UNBLOCK, &s2, nullptr);
        sigwait(&s2, &sig);
        std::_Exit(130);
    }).detach();
}

std::FILE* open_append(const std::string& path) { return std::fopen(path.c_str(), "ab"); }

bool write_file_atomic(const std::string& path, const void* data, size_t size, std::string& error) {
    const std::string tmp = path + ".tmp" + std::to_string(::gettid());
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) { error = err_text(errno); return false; }
    size_t put = 0;
    bool ok = true;
    while (put < size) {
        const ssize_t n = ::write(fd, static_cast<const char*>(data) + put, size - put);
        if (n < 0) { if (errno == EINTR) continue; ok = false; break; }
        put += size_t(n);
    }
    if (ok) ok = ::fsync(fd) == 0;
    const int e = errno;
    ::close(fd);
    if (!ok || ::rename(tmp.c_str(), path.c_str()) != 0) { error = err_text(ok ? errno : e); ::unlink(tmp.c_str()); return false; }
    return true;
}

bool move_file(const std::string& from, const std::string& to, std::string& error) {
    if (exists(to)) { error = "already there: " + to; return false; }
    const size_t cut = to.find_last_of('/');
    if (cut != std::string::npos && cut > 0 && !make_dirs(to.substr(0, cut))) { error = "cannot make the folder " + to.substr(0, cut); return false; }
    uint64_t size = 0, size2 = 0;
    int64_t t = 0;
    if (!stat_file(from, size, t)) { error = "not there any more: " + from; return false; }
    if (::renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0) return true;   // same file system: a rename
    if (errno != EXDEV) { error = err_text(errno); return false; }
    std::error_code ec;
    if (!fs::copy_file(from, to, fs::copy_options::none, ec)) { error = ec ? ec.message() : "copy failed"; return false; }
    if (!stat_file(to, size2, t) || size2 != size) { error = "the copy came out wrong; the original is kept"; ::unlink(to.c_str()); return false; }
    if (::unlink(from.c_str()) != 0) { error = "copied, but the original could not be removed: " + err_text(errno); return false; }
    return true;
}

int same_file(const std::string& a, const std::string& b) {
    struct stat sa, sb;
    if (::stat(a.c_str(), &sa) != 0 || ::stat(b.c_str(), &sb) != 0) return -1;
    return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}

int same_bytes(const std::string& a, const std::string& b, std::string& error) {
    const int fa = ::open(a.c_str(), O_RDONLY | O_CLOEXEC);
    if (fa < 0) { error = "cannot read " + a + ": " + err_text(errno); return -1; }
    const int fb = ::open(b.c_str(), O_RDONLY | O_CLOEXEC);
    if (fb < 0) { error = "cannot read " + b + ": " + err_text(errno); ::close(fa); return -1; }
    posix_fadvise(fa, 0, 0, POSIX_FADV_SEQUENTIAL);
    posix_fadvise(fb, 0, 0, POSIX_FADV_SEQUENTIAL);
    int r = -1;
    struct stat sa, sb;
    if (::fstat(fa, &sa) != 0 || ::fstat(fb, &sb) != 0) error = err_text(errno);
    else if (sa.st_size != sb.st_size) r = 0;
    else {
        const size_t chunk = size_t(4) << 20;
        std::string ba(chunk, '\0'), bb(chunk, '\0');
        int64_t left = sa.st_size;
        r = 1;
        // reads the whole `want` bytes (a read may return fewer)
        auto full = [](int fd, char* p, size_t want) -> ssize_t {
            size_t got = 0;
            while (got < want) {
                const ssize_t n = ::read(fd, p + got, want - got);
                if (n < 0) { if (errno == EINTR) continue; return -1; }
                if (n == 0) break;
                got += size_t(n);
            }
            return ssize_t(got);
        };
        while (left > 0) {
            const size_t want = size_t(std::min<int64_t>(left, int64_t(chunk)));
            const ssize_t ga = full(fa, ba.data(), want), gb = full(fb, bb.data(), want);
            if (ga < 0 || gb < 0) { error = err_text(errno); r = -1; break; }
            if (size_t(ga) != want || size_t(gb) != want) { error = "a file changed while it was read"; r = -1; break; }
            if (std::memcmp(ba.data(), bb.data(), want) != 0) { r = 0; break; }
            left -= int64_t(want);
        }
    }
    ::close(fa);
    ::close(fb);
    return r;
}

static int remove_empty_below(const std::string& dir, bool& empty) {
    int removed = 0;
    empty = true;
    DIR* d = ::opendir(dir.c_str());
    if (!d) { empty = false; return 0; }
    std::vector<std::string> subs;
    while (struct dirent* e = ::readdir(d)) {
        if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
        const std::string p = dir + "/" + e->d_name;
        struct stat st;
        if (::lstat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) subs.push_back(p);     // links are not followed
        else empty = false;
    }
    ::closedir(d);
    for (auto& s : subs) {
        bool sub_empty = false;
        removed += remove_empty_below(s, sub_empty);
        if (sub_empty && ::rmdir(s.c_str()) == 0) removed++;
        else empty = false;
    }
    return removed;
}
int remove_empty_dirs(const std::string& root) {
    bool empty = false;
    std::string r = absolute(root);
    while (r.size() > 1 && r.back() == '/') r.pop_back();
    return remove_empty_below(r, empty);
}

std::string data_dir() {
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return std::string(x) + "/KairoPhoto";
    if (const char* h = std::getenv("HOME"); h && *h) return std::string(h) + "/.local/share/KairoPhoto";
    return exe_dir() + "/KairoPhoto";
}
std::string exe_dir() {
    char buf[PATH_MAX];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return ".";
    std::string s(buf, size_t(n));
    const size_t cut = s.find_last_of('/');
    return cut == std::string::npos ? s : (cut ? s.substr(0, cut) : "/");
}
std::string find_program(const std::string& name) {
    // a file, not the folder: next to the program, "ffmpeg" is also the folder get-ffmpeg.sh fills
    for (const std::string& p : {exe_dir() + "/" + name, exe_dir() + "/ffmpeg/" + name}) if (::access(p.c_str(), X_OK) == 0 && !is_dir(p)) return p;
    const char* path = std::getenv("PATH");
    std::string all = path ? path : "/usr/local/bin:/usr/bin:/bin";
    size_t i = 0;
    while (i <= all.size()) {
        size_t j = all.find(':', i);
        if (j == std::string::npos) j = all.size();
        std::string dir = all.substr(i, j - i);
        if (!dir.empty()) {
            const std::string p = dir + "/" + name;
            if (::access(p.c_str(), X_OK) == 0 && !is_dir(p)) return p;
        }
        i = j + 1;
    }
    return "";
}

bool run(const std::vector<std::string>& args, std::string& out, int timeout_ms, std::string& error, const std::atomic<bool>* stop) {
    out.clear();
    if (args.empty()) { error = "nothing to run"; return false; }
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) { error = err_text(errno); return false; }
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = 0;
    posix_spawnattr_t at;                       // stop: a process group of its own, to end it with what it starts
    posix_spawnattr_init(&at);
    if (stop) { posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP); posix_spawnattr_setpgroup(&at, 0); }
    // a program name without a slash is looked up in PATH, as on Windows
    const int rc = args[0].find('/') == std::string::npos ? ::posix_spawnp(&pid, args[0].c_str(), &fa, &at, argv.data(), environ)
                                                          : ::posix_spawn(&pid, args[0].c_str(), &fa, &at, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    ::close(fds[1]);
    if (rc != 0) { error = "cannot start " + args[0] + ": " + err_text(rc); ::close(fds[0]); return false; }
    const auto t0 = std::chrono::steady_clock::now();
    bool timed_out = false, eof = false, ended = false;
    char buf[1 << 16];
    while (!eof) {
        if (stop && stop->load()) { ended = true; break; }
        int wait = stop ? 200 : -1;
        if (timeout_ms > 0) {
            const auto left = timeout_ms - std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
            if (left <= 0) { timed_out = true; break; }
            wait = int(std::min<int64_t>(left, stop ? 200 : 1000));
        }
        struct pollfd p{fds[0], POLLIN, 0};
        const int r = ::poll(&p, 1, wait);
        if (r < 0) { if (errno == EINTR) continue; break; }
        if (r == 0) continue;
        const ssize_t got = ::read(fds[0], buf, sizeof buf);
        if (got > 0) out.append(buf, size_t(got));
        else if (got == 0 || errno != EINTR) eof = true;
    }
    if (timed_out || ended) ::kill(stop ? -pid : pid, SIGKILL);
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    ::close(fds[0]);
    if (ended) { error = "stopped"; return false; }
    if (timed_out) { error = args[0] + " took longer than " + std::to_string(timeout_ms / 1000) + " s"; return false; }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        error = args[0] + " failed (exit code " + std::to_string(WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status)) + ")";
        return false;
    }
    return true;
}

std::vector<std::string> lan_addresses() {
    std::vector<std::string> out;
    struct ifaddrs* all = nullptr;
    if (::getifaddrs(&all) != 0) return out;
    for (auto* a = all; a; a = a->ifa_next) {
        if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
        if (!(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK)) continue;
        char s[64];
        auto* in = reinterpret_cast<sockaddr_in*>(a->ifa_addr);
        if (inet_ntop(AF_INET, &in->sin_addr, s, sizeof s) && std::strncmp(s, "169.254.", 8) != 0) out.push_back(s);
    }
    ::freeifaddrs(all);
    return out;
}

std::string random_token(int bytes) {
    std::vector<unsigned char> b(static_cast<size_t>(bytes));
    size_t got = 0;
    while (got < b.size()) {
        const ssize_t n = ::getrandom(b.data() + got, b.size() - got, 0);
        if (n < 0) { if (errno == EINTR) continue; break; }
        got += size_t(n);
    }
    static const char* hex = "0123456789abcdef";
    std::string s;
    for (unsigned char c : b) { s += hex[c >> 4]; s += hex[c & 15]; }
    return s;
}

int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

void local_tm(int64_t secs, std::tm& out) { const time_t t = time_t(secs); localtime_r(&t, &out); }

}  // namespace kp::platform

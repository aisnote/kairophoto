// platform.hpp — what kairophoto needs from the operating system. Strings are UTF-8 everywhere; each system implements this
// in its own folder (src/platform/win for now).
#pragma once
#include <atomic>
#include <ctime>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace kp::platform {

struct DirEntry {
    std::string path;          // full path, UTF-8, the system's separators
    uint64_t size = 0;
    int64_t mtime = 0;         // last write time, milliseconds since 1970 (UTC)
    int64_t created = 0;       // when the file was written to this disk (its creation time), ms since 1970; 0: not known
};

// Every file under `root`, depth first, with its size and time from the directory listing itself (no extra call per file).
// Folders whose full path is in `skip` (compared without case on Windows), hidden and system folders and those starting
// with '.' are not entered, nor those for which `skip_dir` (when given) says true. `on_error` hears of folders that
// cannot be read; the walk goes on.
void walk(const std::string& root, const std::vector<std::string>& skip, const std::function<void(const DirEntry&)>& on_file,
          const std::function<void(const std::string& path, const std::string& error)>& on_error,
          const std::function<bool(const std::string& dir)>& skip_dir = nullptr);

std::string absolute(const std::string& path);                  // full, normalized, the system's separators
std::string key_of(const std::string& path);                   // what two spellings of one path share (lower case on Windows)
char separator();
// a path written with '/' in this system's form ('\\' on Windows)
std::string native(std::string path);
bool is_dir(const std::string& path);
bool exists(const std::string& path);
bool remove_file(const std::string& path);                       // true when it is gone
bool stat_file(const std::string& path, uint64_t& size, int64_t& mtime);
bool make_dirs(const std::string& path);

// The whole file; false with `error` set when it cannot be read.
bool read_file(const std::string& path, std::string& out, std::string& error);
// `len` bytes from `offset` (fewer at the end of the file)
bool read_part(const std::string& path, uint64_t offset, size_t len, std::string& out, std::string& error);
// Ctrl+C / closing the console: `f` is called (once) instead of the process ending at once
void on_interrupt(void (*f)());
bool write_file_atomic(const std::string& path, const void* data, size_t size, std::string& error);   // a temporary, then renamed
std::FILE* open_append(const std::string& path);                // for adding to its end (binary); nullptr when it cannot be opened

// Moves a file, making the folders it goes into. Across drives it is copied, the copy checked (size) and only then is the
// original removed. Never overwrites: false when `to` exists.
bool move_file(const std::string& from, const std::string& to, std::string& error);

// When a file was written to this disk (its creation time; a copy has the time it was copied), ms since 1970;
// 0 when the file system does not keep it or the file cannot be read.
int64_t created_ms(const std::string& path);

// Whether two paths name one file on disk (the same file through another spelling, a subst drive, a junction, a
// symbolic or hard link): 1 yes, 0 no, -1 cannot tell (one cannot be opened).
int same_file(const std::string& a, const std::string& b);
// Both files read through and compared byte for byte: 1 the same bytes, 0 different, -1 cannot tell (`error` says why).
int same_bytes(const std::string& a, const std::string& b, std::string& error);
// Folders under `root` (not root itself) left empty: removed, deepest first. Returns how many.
int remove_empty_dirs(const std::string& root);

std::string data_dir();                                         // %LOCALAPPDATA%\KairoPhoto
std::string exe_dir();
std::string find_program(const std::string& name);              // next to this program, in its ffmpeg folder, then PATH; "" if none

// Runs a program (no shell), with its standard output collected; false when it cannot start, fails or outlasts timeout_ms
// (then it is killed). Standard error is discarded.
// stop: when it turns true the program is ended, with the programs it started (error "stopped"); they end with this one too
bool run(const std::vector<std::string>& args, std::string& out, int timeout_ms, std::string& error, const std::atomic<bool>* stop = nullptr);

std::vector<std::string> lan_addresses();                        // this machine's IPv4 addresses, loopback left out
std::string random_token(int bytes);                             // hex, from the system's random source
int64_t now_ms();
// seconds since 1970 UTC -> the calendar time in this machine's time zone
void local_tm(int64_t secs, std::tm& out);

}  // namespace kp::platform

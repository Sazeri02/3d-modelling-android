// POSIX fault injection is linked only into this test executable.
#include "thumbmesh/io.hpp"
#include <cerrno>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

using namespace tmesh;
enum class Fault { None, Interrupted, Short, Full, FileSync, Rename, DirectorySync };
static Fault fault = Fault::None;
static bool triggered = false;
extern "C" int __real_fsync(int);
extern "C" int __real_rename(const char *, const char *);
extern "C" ssize_t __real_write(int, const void *, size_t);

extern "C" ssize_t __wrap_write(int fd, const void *bytes, size_t n) {
    if (fd > STDERR_FILENO && !triggered) {
        if (fault == Fault::Interrupted) {
            triggered = true;
            errno = EINTR;
            return -1;
        }
        if (fault == Fault::Full) {
            triggered = true;
            errno = ENOSPC;
            return -1;
        }
        if (fault == Fault::Short && n > 1) {
            triggered = true;
            return __real_write(fd, bytes, n / 2);
        }
    }
    return __real_write(fd, bytes, n);
}
extern "C" int __wrap_fsync(int fd) {
    struct stat info {};
    if (fstat(fd, &info) < 0)
        return -1;
    if ((S_ISDIR(info.st_mode) ? Fault::DirectorySync : Fault::FileSync) == fault) {
        triggered = true;
        errno = EIO;
        return -1;
    }
    return __real_fsync(fd);
}
extern "C" int __wrap_rename(const char *oldPath, const char *newPath) {
    if (fault == Fault::Rename) {
        triggered = true;
        errno = EIO;
        return -1;
    }
    return __real_rename(oldPath, newPath);
}

int main() {
    const std::string file = "durability.tmesh";
    for (auto mode : {Fault::Interrupted, Fault::Short, Fault::Full, Fault::FileSync, Fault::Rename,
                      Fault::DirectorySync}) {
        Scene before, after;
        before.name = "Original";
        if (!io::saveProject(before, file))
            throw std::runtime_error("Cannot seed original");
        before.name = "Replacement";
        triggered = false;
        fault = mode;
        bool saved = io::saveProject(before, file);
        fault = Fault::None;
        bool retry = mode == Fault::Interrupted || mode == Fault::Short;
        // Directory sync happens after atomic publication. Even when durability
        // cannot be acknowledged, the file must be complete and readable.
        bool published = retry || mode == Fault::DirectorySync;
        if (!triggered || saved != retry || !io::loadProject(file, after) ||
            after.name != (published ? "Replacement" : "Original"))
            throw std::runtime_error("Incorrect save outcome for fault " + std::to_string(int(mode)));
        for (const auto &f : std::filesystem::directory_iterator("."))
            if (f.path().filename().string().starts_with(file + "."))
                throw std::runtime_error("Leaked temporary file");
        std::cout << "Fault " << int(mode) << " acknowledged=" << saved << " reopened=" << after.name
                  << '\n';
    }
}

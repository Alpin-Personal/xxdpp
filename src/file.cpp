#include "file.h"

#include <cerrno>
#include <cstring>
#include <string>

#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

#include "failure.h"

namespace {

[[noreturn]] void fail(int status, const char* path = nullptr) {
    const std::string reason = std::strerror(errno);
    throw Failure(status, path ? path + (": " + reason) : reason);
}

// Text mode matters only on Windows, where it translates line endings.
void set_mode([[maybe_unused]] std::FILE* stream, [[maybe_unused]] Mode mode) {
#ifdef _WIN32
    _setmode(_fileno(stream), mode == Mode::binary ? _O_BINARY : _O_TEXT);
#endif
}

}  // namespace

bool is_standard_stream(const char* path) {
    return path == nullptr || std::string_view(path) == "-";
}

File File::open_input(const char* path, Mode mode) {
    if (is_standard_stream(path)) {
        set_mode(stdin, mode);
        return File(stdin, kReadError);
    }
    std::FILE* stream = std::fopen(path, mode == Mode::binary ? "rb" : "r");
    if (!stream) fail(kReadError, path);
    return File(stream, kReadError);
}

File File::open_output(const char* path, Mode mode, bool truncate) {
    if (is_standard_stream(path)) {
        set_mode(stdout, mode);
        return File(stdout, kWriteError);
    }
    int flags = O_WRONLY | O_CREAT | (truncate ? O_TRUNC : 0);
#ifdef _WIN32
    if (mode == Mode::binary) flags |= O_BINARY;
#endif
    const int descriptor = open(path, flags, 0666);
    if (descriptor < 0) fail(kWriteError, path);
    std::FILE* stream = fdopen(descriptor, mode == Mode::binary ? "wb" : "w");
    if (!stream) {
        const int saved = errno;
        ::close(descriptor);
        errno = saved;
        fail(kWriteError, path);
    }
    return File(stream, kWriteError);
}

int File::get() {
    const int c = std::getc(stream_.get());
    if (c == EOF && std::ferror(stream_.get())) fail(error_status_);
    return c;
}

void File::put(int byte) {
    if (std::putc(byte, stream_.get()) == EOF) fail(error_status_);
}

void File::write(std::string_view text) {
    if (std::fwrite(text.data(), 1, text.size(), stream_.get()) != text.size()) {
        fail(error_status_);
    }
}

void File::close() {
    if (std::fclose(stream_.release()) != 0) fail(error_status_);
}

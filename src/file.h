#pragma once

#include <cstdio>
#include <memory>
#include <string_view>

// Exit statuses shared with the original xxd.
inline constexpr int kReadError = 2;
inline constexpr int kWriteError = 3;
inline constexpr int kSeekError = 4;

enum class Mode { text, binary };

// An owned stdio stream whose operations throw Failure on error. stdio is used
// rather than iostreams because reverting needs to open a file for writing
// without truncating it.
class File {
public:
    // "-" or null selects the standard stream.
    static File open_input(const char* path, Mode mode);
    static File open_output(const char* path, Mode mode, bool truncate);

    int get();  // next byte or EOF
    void put(int byte);
    void write(std::string_view text);
    void close();

    std::FILE* handle() const { return stream_.get(); }

private:
    struct Closer {
        void operator()(std::FILE* f) const { std::fclose(f); }
    };

    File(std::FILE* stream, int error_status)
        : stream_(stream), error_status_(error_status) {}

    std::unique_ptr<std::FILE, Closer> stream_;
    int error_status_;
};

bool is_standard_stream(const char* path);

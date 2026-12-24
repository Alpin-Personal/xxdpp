#include "revert.h"

#include <cerrno>
#include <cstdio>
#include <cstring>

#include "failure.h"

namespace {

int hex_value(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Offsets come from untrusted text; add them with defined wrap-around.
long wrapping_add(long a, long b) {
    return static_cast<long>(static_cast<unsigned long>(a) +
                             static_cast<unsigned long>(b));
}

// Tracks the output position and moves it to where the dump says data belongs.
class PositionedOutput {
public:
    PositionedOutput(File& file, long base) : file_(file), base_(base) {}

    void put(int byte) {
        file_.put(byte);
        ++position_;
    }

    void move_to(long offset) {
        const long target = wrapping_add(base_, offset);
        if (target == position_) return;
        flush();
        const long distance = static_cast<long>(
            static_cast<unsigned long>(target) -
            static_cast<unsigned long>(position_));
        if (std::fseek(file_.handle(), distance, SEEK_CUR) == 0) {
            position_ = target;
        }
        if (target < position_) {
            throw Failure(5, "Sorry, cannot seek backwards.");
        }
        while (position_ < target) put(0);  // not seekable: pad
    }

    void finish() {
        flush();
        std::fseek(file_.handle(), 0, SEEK_END);
    }

private:
    void flush() {
        if (std::fflush(file_.handle()) != 0) {
            throw Failure(kWriteError, std::strerror(errno));
        }
    }

    File& file_;
    long base_;
    long position_ = 0;
};

class Reverter {
public:
    Reverter(const Options& options, File& input, File& output)
        : style_(options.style),
          columns_(options.columns),
          input_(input),
          output_(output, options.signed_seek()) {}

    void run() {
        std::rewind(input_.handle());
        // Like the original, a read error here is treated as end of input.
        for (int c; (c = std::getc(input_.handle())) != EOF;) {
            if (c == '\r') continue;
            // Only plain dumps may contain arbitrary white space; elsewhere it
            // separates the data from the text column.
            if (style_ == Style::plain && (c == ' ' || c == '\n' || c == '\t')) {
                continue;
            }
            // As in the original, a newline that directly ends an offset does
            // not start a new line: what follows is still that offset's data.
            const bool offset_expected = style_ != Style::plain && in_offset_;
            if (accept(c)) c = skip_line(c);
            if (c == '\n' && !offset_expected) start_line();
        }
        output_.finish();
    }

private:
    // Handles one character. Returns true to ignore the rest of the line.
    bool accept(int c) {
        const int digit = hex_value(c);
        if (style_ != Style::bits) {
            before_previous_ = previous_;
            previous_ = current_;
            current_ = digit;
        }
        if (digit < 0 && leading_) return false;
        leading_ = false;

        if (style_ == Style::bits && (c == '0' || c == '1')) {
            bits_ = (bits_ << 1) | static_cast<unsigned>(digit);
            ++bit_count_;
        }
        if (style_ != Style::plain && in_offset_) {
            read_offset(digit);
            return false;
        }
        output_.move_to(offset_);
        return style_ == Style::bits ? accept_bit() : accept_nibble();
    }

    void read_offset(int digit) {
        if (digit < 0) {
            in_offset_ = false;
            column_ = 0;
            bit_count_ = 0;
        } else {
            offset_ = static_cast<long>(
                (static_cast<unsigned long>(offset_) << 4) |
                static_cast<unsigned long>(digit));
        }
    }

    bool accept_bit() {
        if (bit_count_ != 8) return false;
        emit(static_cast<int>(bits_ & 0xFF));
        bits_ = 0;
        bit_count_ = 0;
        return ++column_ >= columns_;
    }

    bool accept_nibble() {
        if (previous_ >= 0 && current_ >= 0) {
            emit((previous_ << 4) | current_);
            current_ = -1;
            return style_ == Style::hex && ++column_ >= columns_;
        }
        // Two garbage characters in a row end the data on this line.
        return current_ < 0 && previous_ < 0 && before_previous_ < 0;
    }

    void emit(int byte) {
        output_.put(byte);
        offset_ = wrapping_add(offset_, 1);
    }

    int skip_line(int c) {
        while (c != '\n' && c != EOF) c = input_.get();
        return c;
    }

    void start_line() {
        if (style_ != Style::plain) offset_ = 0;
        in_offset_ = true;
        leading_ = true;
    }

    Style style_;
    int columns_;
    File& input_;
    PositionedOutput output_;

    bool leading_ = true;    // nothing but garbage seen on this line
    bool in_offset_ = true;  // reading the offset, before the data
    int column_ = 0;
    long offset_ = 0;  // where the next byte belongs

    int current_ = -1;  // values of the last three characters, -1 if not hex
    int previous_ = 0;
    int before_previous_ = 0;

    unsigned bits_ = 0;
    int bit_count_ = 0;
};

}  // namespace

void revert(const Options& options, File& input, File& output) {
    if (options.style != Style::hex && options.style != Style::plain &&
        options.style != Style::bits) {
        throw Failure(-1, "Sorry, cannot revert this type of hexdump");
    }
    Reverter(options, input, output).run();
}

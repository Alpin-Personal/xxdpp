#include "dump.h"

#include <cctype>
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>

#include "failure.h"

namespace {

// Room for the longest line: offset, 256 columns of "01010101 " and text.
constexpr std::size_t kLineCapacity = 39 + 2 + 9 * 256 + 2 + 256 + 2;

const char* hex_digits(const Options& options) {
    return options.uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
}

std::string binary_digits(int byte) {
    std::string out;
    for (int bit = 7; bit >= 0; --bit) out += (byte >> bit) & 1 ? '1' : '0';
    return out;
}

bool within(long count, long limit) { return limit < 0 || count < limit; }

// Moves to the starting position and returns the offset to display for it.
long seek_input(const Options& options, File& input) {
    if (!options.seek_given) return 0;
    int origin = SEEK_SET;
    if (options.seek_relative) {
        origin = SEEK_CUR;
    } else if (options.seek_negative) {
        origin = SEEK_END;
    }
    if (std::fseek(input.handle(), options.signed_seek(), origin) == 0) {
        return std::ftell(input.handle());
    }
    if (options.seek_negative) throw Failure(kSeekError, "Sorry, cannot seek.");
    // Not seekable, so read and discard instead.
    for (long left = options.seek; left != 0; --left) {
        if (input.get() == EOF) throw Failure(kSeekError, "Sorry, cannot seek.");
    }
    return options.seek;
}

// Prints lines, replacing the middle of a run of all-zero lines with "*". The
// first and last lines of a run are always shown.
class LinePrinter {
public:
    explicit LinePrinter(File& output) : output_(output) {}

    void add(const std::string& line, bool zero) {
        if (!zero) {
            end_run();
            output_.write(line);
            zeros_ = 0;
            return;
        }
        if (zeros_ == 0) output_.write(line);
        if (zeros_ == 1) second_ = line;
        if (zeros_ < kManyZeros) ++zeros_;
    }

    // Call when the input ended on a full line, passing that line.
    void finish(const std::string& last) {
        --zeros_;  // the last line is printed, not summarised
        end_run();
        if (zeros_ > 0) output_.write(last);
    }

private:
    static constexpr int kManyZeros = 5;

    void end_run() {
        // "*" for a single line would hide data without saving space.
        if (zeros_ == 2) output_.write(second_);
        if (zeros_ > 2) output_.write("*\n");
    }

    File& output_;
    std::string second_;
    int zeros_ = 0;  // length of the current run, capped at kManyZeros
};

void dump_lines(const Options& options, File& input, File& output, long start) {
    const char* digits = hex_digits(options);
    const bool bits = options.style == Style::bits;
    const bool little_endian = options.style == Style::little_endian;
    const int columns = options.columns;
    const int group = options.group;
    const int group_width = (bits ? 8 : 2) * group + 1;
    const int data_width = little_endian
                               ? group_width * ((columns + group - 1) / group) - 1
                               : (group_width * columns - 1) / group;

    LinePrinter printer(output);
    std::string line;
    int offset_width = 0;
    int column = 0;
    bool zero = true;
    int byte = 0;

    for (long count = 0;
         within(count, options.length) && (byte = input.get()) != EOF; ++count) {
        if (column == 0) {
            char offset[48];
            offset_width = std::snprintf(
                offset, sizeof offset, options.decimal_offset ? "%08lu:" : "%08lx:",
                static_cast<unsigned long>(count) +
                    static_cast<unsigned long>(start) + options.display_offset);
            line.assign(kLineCapacity, ' ');
            line.replace(0, static_cast<std::size_t>(offset_width), offset);
        }

        const int slot = little_endian ? column ^ (group - 1) : column;
        const auto data_at =
            static_cast<std::size_t>(offset_width + 1 + group_width * slot / group);
        if (bits) {
            line.replace(data_at, 8, binary_digits(byte));
        } else {
            line.at(data_at) = digits[byte >> 4];
            line.at(data_at + 1) = digits[byte & 0xF];
        }
        const auto text_at =
            static_cast<std::size_t>(offset_width + 3 + data_width + column);
        line.at(text_at) = byte > 31 && byte < 127 ? static_cast<char>(byte) : '.';
        if (byte != 0) zero = false;

        ++column;
        if (column == columns) {
            line.resize(text_at + 1);
            line += '\n';
            printer.add(line, options.autoskip && zero);
            column = 0;
            zero = true;
        }
    }

    if (column > 0) {
        line.resize(static_cast<std::size_t>(offset_width + 3 + data_width + column));
        line += '\n';
        printer.add(line, false);
    } else if (options.autoskip) {
        printer.finish(line);
    }
}

void dump_plain(const Options& options, File& input, File& output) {
    const char* digits = hex_digits(options);
    int left = options.columns;
    int byte = 0;
    for (long count = 0;
         within(count, options.length) && (byte = input.get()) != EOF; ++count) {
        output.put(digits[byte >> 4]);
        output.put(digits[byte & 0xF]);
        if (options.columns > 0 && --left == 0) {
            output.put('\n');
            left = options.columns;
        }
    }
    if (options.columns == 0 || left < options.columns) output.put('\n');
}

std::string c_identifier(std::string_view name, bool capitalize) {
    std::string out;
    if (!name.empty() && std::isdigit(static_cast<unsigned char>(name[0]))) {
        out = "__";
    }
    for (const char ch : name) {
        const auto c = static_cast<unsigned char>(ch);
        if (!std::isalnum(c)) {
            out += '_';
        } else {
            out += capitalize ? static_cast<char>(std::toupper(c)) : ch;
        }
    }
    return out;
}

void dump_c_include(const Options& options, File& input, File& output) {
    // Standard input has no name; without -n only the values are written.
    const char* source_name = options.variable_name;
    if (!source_name && !is_standard_stream(options.input)) {
        source_name = options.input;
    }
    std::string name;
    if (source_name) {
        name = c_identifier(source_name, options.capitalize);
        output.write("unsigned char " + name + "[] = {\n");
    }

    const char* digits = hex_digits(options);
    long count = 0;
    int byte = 0;
    for (; within(count, options.length) && (byte = input.get()) != EOF; ++count) {
        if (count == 0) {
            output.write("  ");
        } else {
            output.write(count % options.columns == 0 ? ",\n  " : ", ");
        }
        if (options.style == Style::c_include_bits) {
            output.write("0b" + binary_digits(byte));
        } else {
            output.write(options.uppercase ? "0X" : "0x");
            output.put(digits[byte >> 4]);
            output.put(digits[byte & 0xF]);
        }
    }
    if (count > 0) output.write("\n");

    if (source_name) {
        output.write("};\nunsigned int " + name +
                     (options.capitalize ? "_LEN = " : "_len = ") +
                     std::to_string(count) + ";\n");
    }
}

}  // namespace

void dump(const Options& options, File& input, File& output) {
    const long start = seek_input(options, input);
    switch (options.style) {
        case Style::plain: dump_plain(options, input, output); break;
        case Style::c_include:
        case Style::c_include_bits: dump_c_include(options, input, output); break;
        default: dump_lines(options, input, output, start); break;
    }
}

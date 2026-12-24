#include "options.h"

#include <cstdlib>
#include <string_view>

#include "failure.h"

namespace {

constexpr int kMaxColumns = 256;

// Walks the arguments. As in the original, an option is recognised by its
// first letter, so "-p", "-ps", "-plain" and "--postscript" are all the same.
class ArgumentReader {
public:
    ArgumentReader(int argc, char** argv) : argc_(argc), argv_(argv) {}

    const char* current() const {
        return index_ < argc_ ? argv_[index_] : nullptr;
    }
    void advance() { ++index_; }
    int remaining() const { return argc_ - index_; }

    // The value of a one-letter option: the attached text ("-c8"), or the next
    // argument when nothing or the rest of the long name follows ("-cols 8").
    const char* value(const char* attached, std::string_view long_name_rest,
                      bool* was_attached = nullptr) {
        const bool use_attached =
            *attached != '\0' &&
            !std::string_view(attached).starts_with(long_name_rest);
        if (was_attached) *was_attached = use_attached;
        if (use_attached) return attached;
        advance();
        if (!current()) throw UsageError{};
        return current();
    }

private:
    int argc_;
    char** argv_;
    int index_ = 1;
};

long to_long(const char* text) { return std::strtol(text, nullptr, 0); }

void parse_seek(Options& options, const char* text) {
    options.seek_given = true;
    options.seek_relative = *text == '+';
    if (options.seek_relative) ++text;
    options.seek_negative = *text == '-';
    if (options.seek_negative) ++text;
    options.seek = to_long(text);
}

unsigned long parse_display_offset(const char* text, bool attached) {
    if (attached) return std::strtoul(text, nullptr, 0);
    if (*text == '+') ++text;
    const bool negative = *text == '-';
    if (negative) ++text;
    const unsigned long magnitude = std::strtoul(text, nullptr, 0);
    return negative ? 0UL - magnitude : magnitude;
}

struct StyleFlags {
    bool bits = false;
    bool little_endian = false;
    bool plain = false;
    bool c_include = false;

    Style resolve() const {
        const int count = bits + little_endian + plain + c_include;
        if (count == 2 && bits && c_include) return Style::c_include_bits;
        if (count > 1) {
            throw Failure(1, "only one of -b, -e, -u, -p, -i can be used");
        }
        if (bits) return Style::bits;
        if (little_endian) return Style::little_endian;
        if (plain) return Style::plain;
        if (c_include) return Style::c_include;
        return Style::hex;
    }
};

int default_columns(Style style) {
    switch (style) {
        case Style::plain: return 30;
        case Style::c_include: return 12;
        case Style::bits:
        case Style::c_include_bits: return 6;
        default: return 16;
    }
}

int default_group(Style style) {
    switch (style) {
        case Style::bits:
        case Style::c_include_bits: return 1;
        case Style::hex: return 2;
        case Style::little_endian: return 4;
        default: return 0;  // one group per line
    }
}

void resolve_layout(Options& options, bool columns_given) {
    const Style style = options.style;
    const bool plain = style == Style::plain;
    // Plain output accepts 0, meaning no line breaks.
    if (!columns_given || (options.columns == 0 && !plain)) {
        options.columns = default_columns(style);
    }
    if (options.group < 0) options.group = default_group(style);

    const bool has_text_column = style == Style::hex || style == Style::bits ||
                                 style == Style::little_endian;
    if (options.columns < (plain ? 0 : 1) ||
        (has_text_column && options.columns > kMaxColumns)) {
        throw Failure(1, "invalid number of columns (max. " +
                             std::to_string(kMaxColumns) + ").");
    }
    if (options.group < 1 || options.group > options.columns) {
        options.group = options.columns;
    } else if (style == Style::little_endian &&
               (options.group & (options.group - 1)) != 0) {
        throw Failure(
            1, "number of octets per group must be a power of 2 with -e.");
    }
}

}  // namespace

long Options::signed_seek() const {
    // Negated as unsigned so that the most negative value is well defined.
    return seek_negative
               ? static_cast<long>(0UL - static_cast<unsigned long>(seek))
               : seek;
}

Options parse_options(int argc, char** argv) {
    Options options;
    options.group = -1;
    bool columns_given = false;
    StyleFlags flags;
    ArgumentReader args(argc, argv);

    for (; args.current(); args.advance()) {
        const std::string_view whole = args.current();
        if (whole == "--") {
            args.advance();
            break;
        }
        // "--name" is treated as "-name".
        const char* arg = args.current() + (whole.starts_with("--") ? 1 : 0);
        if (arg[0] != '-' || arg[1] == '\0') break;  // not an option

        const char* rest = arg + 2;
        switch (arg[1]) {
            case 'a': options.autoskip = !options.autoskip; break;
            case 'b': flags.bits = true; break;
            case 'e': flags.little_endian = true; break;
            case 'u': options.uppercase = true; break;
            case 'p': flags.plain = true; break;
            case 'i': flags.c_include = true; break;
            case 'C': options.capitalize = true; break;
            case 'd': options.decimal_offset = true; break;
            case 'r': options.revert = true; break;
            case 'v': options.show_version = true; return options;
            case 'c':
                if (std::string_view(rest).starts_with("apitalize")) {
                    options.capitalize = true;
                } else {
                    options.columns =
                        static_cast<int>(to_long(args.value(rest, "ols")));
                    columns_given = true;
                }
                break;
            case 'g':
                options.group =
                    static_cast<int>(to_long(args.value(rest, "roup")));
                break;
            case 'o': {
                bool attached = false;
                const char* text = args.value(rest, "ffset", &attached);
                options.display_offset = parse_display_offset(text, attached);
                break;
            }
            case 's': {
                const bool long_name =
                    std::string_view(rest).starts_with("kip");
                parse_seek(options, args.value(rest, long_name ? "kip" : "eek"));
                break;
            }
            case 'l': options.length = to_long(args.value(rest, "en")); break;
            case 'n': options.variable_name = args.value(rest, "ame"); break;
            case 'E':
            case 'R':
            case 't':
                throw Failure(1, std::string("option -") + arg[1] +
                                     " of xxd is not supported by this port");
            default: throw UsageError{};
        }
    }

    options.style = flags.resolve();
    resolve_layout(options, columns_given);

    if (args.remaining() > 2) throw UsageError{};
    options.input = args.current();
    if (options.input) args.advance();
    options.output = args.current();
    return options;
}

std::string usage(const std::string& program) {
    return "Usage:\n       " + program + " [options] [infile [outfile]]\n" +
           "    or\n       " + program +
           " -r [-s [-]offset] [-c cols] [-ps] [infile [outfile]]\n"
           "Options:\n"
           "    -a          toggle autoskip: a single '*' replaces nul-lines\n"
           "    -b          binary digit dump\n"
           "    -C          capitalize variable names in C include output (-i)\n"
           "    -c cols     octets per line. Default 16 (-i: 12, -ps: 30, -b: 6)\n"
           "    -d          show offsets in decimal\n"
           "    -e          little-endian dump\n"
           "    -g bytes    octets per group. Default 2 (-e: 4, -b: 1)\n"
           "    -h          print this summary\n"
           "    -i          output in C include file style\n"
           "    -l len      stop after <len> octets\n"
           "    -n name     variable name used in C include output (-i)\n"
           "    -o off      add <off> to the displayed file position\n"
           "    -ps         plain hex dump\n"
           "    -r          reverse: convert (or patch) a hex dump into binary\n"
           "    -r -s off   reverse with <off> added to positions in the dump\n"
           "    -s [+][-]seek  start at <seek> bytes (+: relative, -: from end)\n"
           "    -u          upper case hex letters\n"
           "    -v          show version\n";
}

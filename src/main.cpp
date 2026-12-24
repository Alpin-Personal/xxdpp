#include <cstdio>
#include <exception>
#include <string>

#include "dump.h"
#include "failure.h"
#include "file.h"
#include "options.h"
#include "revert.h"

namespace {

constexpr const char* kVersion =
    "xxdpp 0.1.0, a C++ port of xxd by Juergen Weigert et al.";

std::string program_name(const char* path) {
#ifdef _WIN32
    constexpr char separator = '\\';
#else
    constexpr char separator = '/';
#endif
    const std::string name = path ? path : "xxdpp";
    return name.substr(name.rfind(separator) + 1);  // npos + 1 is 0
}

void run(const Options& options) {
    // The dump side is text and the data side is binary. Reverting keeps an
    // existing output file so that it can be patched.
    const bool reverting = options.revert;
    File input = File::open_input(options.input,
                                  reverting ? Mode::text : Mode::binary);
    File output = File::open_output(
        options.output, reverting ? Mode::binary : Mode::text, !reverting);
    if (reverting) {
        revert(options, input, output);
    } else {
        dump(options, input, output);
    }
    output.close();
    input.close();
}

}  // namespace

int main(int argc, char** argv) {
    const std::string program = program_name(argc > 0 ? argv[0] : nullptr);
    try {
        const Options options = parse_options(argc, argv);
        if (options.show_version) {
            std::fprintf(stderr, "%s\n", kVersion);
            return 0;
        }
        run(options);
        return 0;
    } catch (const UsageError&) {
        std::fputs(usage(program).c_str(), stderr);
        return 1;
    } catch (const Failure& e) {
        std::fprintf(stderr, "%s: %s\n", program.c_str(), e.what());
        return e.status();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s: %s\n", program.c_str(), e.what());
        return 1;
    }
}

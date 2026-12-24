#pragma once

#include <string>

enum class Style { hex, little_endian, bits, plain, c_include, c_include_bits };

struct Options {
    Style style = Style::hex;
    int columns = 16;
    int group = 2;  // octets per group
    bool autoskip = false;
    bool uppercase = false;
    bool capitalize = false;  // variable names in C output
    bool decimal_offset = false;
    bool revert = false;
    bool show_version = false;

    // "long" matches the original, so limits and wrap-around agree with it on
    // every platform.
    long length = -1;  // negative: no limit
    unsigned long display_offset = 0;

    bool seek_given = false;
    bool seek_relative = false;  // "+": relative to the current position
    bool seek_negative = false;  // "-": relative to the end of the input
    long seek = 0;               // magnitude

    const char* variable_name = nullptr;
    const char* input = nullptr;
    const char* output = nullptr;

    long signed_seek() const;
};

// Throws UsageError or Failure when the command line is invalid.
Options parse_options(int argc, char** argv);

std::string usage(const std::string& program);

#pragma once

#include "file.h"
#include "options.h"

// Writes the dump described by options from input to output.
void dump(const Options& options, File& input, File& output);

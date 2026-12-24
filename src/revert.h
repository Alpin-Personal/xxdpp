#pragma once

#include "file.h"
#include "options.h"

// Converts a hex, plain or binary dump back into bytes. Offsets in the dump are
// honoured, so an existing output file can be patched in place.
void revert(const Options& options, File& input, File& output);

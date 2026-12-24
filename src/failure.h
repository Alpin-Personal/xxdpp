#pragma once

#include <stdexcept>
#include <string>

// An error that ends the program with a particular exit status.
class Failure : public std::runtime_error {
public:
    Failure(int status, const std::string& message)
        : std::runtime_error(message), status_(status) {}
    int status() const { return status_; }

private:
    int status_;
};

// Invalid usage: the caller prints the usage text.
struct UsageError {};

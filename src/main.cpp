#include "saofara/cli/commands.hpp"

#include <iostream>
#include <new>

int main(int argc, char* argv[]) {
    try {
        return saofara::cli::run(argc, argv);
    } catch (const std::bad_alloc&) {
        std::cerr << "error: out of memory while processing the request\n";
        return 1;
    }
}

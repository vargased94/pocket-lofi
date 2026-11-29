#include <cstdio>
#include <string_view>

int main(int argc, char* argv[]) {
    if (argc == 1 || (argc == 2 && std::string_view{argv[1]} == "--version")) {
        std::puts("Pocket Lo-Fi " POCKET_LOFI_VERSION);
        return 0;
    }

    std::fputs("Usage: pocket-lofi [--version]\n", stderr);
    return 2;
}

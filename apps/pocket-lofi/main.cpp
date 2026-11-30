#include "ui/window.hpp"

#include <cstdio>
#include <string_view>

int main(int argc, char* argv[]) {
    if (argc == 1) {
        return pocket_lofi::ui::runWindow("amber");
    }
    if (argc == 2 && std::string_view{argv[1]} == "--version") {
        std::puts("Pocket Lo-Fi " POCKET_LOFI_VERSION);
        return 0;
    }
    if (argc == 2 && std::string_view{argv[1]} == "--perform-dev") {
        return pocket_lofi::ui::runWindow("amber", false, false, true);
    }
    if (argc == 3 && std::string_view{argv[1]} == "--perform-dev" &&
        std::string_view{argv[2]} == "--smoke-test") {
        return pocket_lofi::ui::runWindow("amber", true, false, true);
    }
    if (argc == 2 && std::string_view{argv[1]} == "--smoke-test") {
        return pocket_lofi::ui::runWindow("amber", true);
    }
    if (argc == 3 && std::string_view{argv[1]} == "--theme") {
        return pocket_lofi::ui::runWindow(argv[2]);
    }

    if ((argc == 2 || (argc == 3 && std::string_view{argv[2]} == "--smoke-test")) &&
        std::string_view{argv[1]} == "--anbernic-dev") {
        return pocket_lofi::ui::runWindow("amber", argc == 3, true);
    }

    std::fputs("Usage: pocket-lofi [--version | --theme ID | --smoke-test | --anbernic-dev | --perform-dev]\n", stderr);
    return 2;
}

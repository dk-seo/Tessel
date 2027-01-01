#include "tessel/samples/sample_host.hpp"

#include <cstring>
#include <iostream>

int main(int argc, char** argv) {
    tessel::HostOptions opts;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--sample") == 0 && i + 1 < argc) {
            opts.initial_sample = argv[++i];
        } else if (std::strcmp(argv[i], "--no-editor") == 0) {
            opts.show_editor = false;
        } else if (std::strcmp(argv[i], "--headless-smoke") == 0) {
            opts.headless_smoke = true;
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::cout << "Usage: Tessel [options]\n"
                      << "  --sample <id>      Start sample: arena (1), breakout (2), gallery (3), lua (4), python (5)\n"
                      << "  --no-editor        Start with Dear ImGui editor hidden (toggle with F1)\n"
                      << "  --headless-smoke   Run 3 offscreen deferred frames for every sample and exit\n";
            return 0;
        }
    }

    tessel::SampleHost host;
    if (!host.init(opts)) {
        std::cerr << "Failed to initialize Tessel sample host.\n";
        return 1;
    }

    const int exit_code = host.run();
    host.shutdown();
    return exit_code;
}

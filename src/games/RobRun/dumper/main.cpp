#include "dumper.h"
#include <conio.h>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void WaitForKey() {
    std::cout << "\nPressione qualquer tecla para fechar..." << std::flush;
    (void)_getch();
    std::cout << '\n';
}

} // namespace

int main(int argc, char* argv[]) {
    using namespace OmniGhost::RobRun::Dumper;

    RobRunDumper dumper;

    std::string il2cpp_path;
    std::string metadata_path;
    std::string output_dir = "./output";

    // Parse argumentos
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "-h" || arg == "--help" || arg == "/?") {
            std::cout << "RobRun IL2CPP Dumper - Offset Generator\n";
            std::cout << "Usage: RobRunDumper.exe [il2cpp_path] [metadata_path] [output_dir]\n";
            std::cout << "\n";
            std::cout << "Arguments:\n";
            std::cout << "  il2cpp_path    Path to GameAssembly.dll (auto-detect if omitted)\n";
            std::cout << "  metadata_path  Path to global-metadata.dat (auto-detect if omitted)\n";
            std::cout << "  output_dir     Output directory (default: ./output)\n";
            std::cout << "\n";
            std::cout << "Auto-detection:\n";
            std::cout << "  Scans C:\\Program Files (x86)\\Steam\\steamapps\\common\\Rob Run\n";
            std::cout << "  for GameAssembly.dll and global-metadata.dat\n";
            WaitForKey();
            return 0;
        }

        if (arg.rfind("-o=", 0) == 0) {
            output_dir = arg.substr(3);
            continue;
        }

        if (il2cpp_path.empty()) {
            il2cpp_path = arg;
        } else if (metadata_path.empty()) {
            metadata_path = arg;
        } else if (output_dir == "./output") {
            output_dir = arg;
        }
    }

    if (!dumper.Run(il2cpp_path, metadata_path, output_dir)) {
        std::cerr << "[Dumper] Dumper execution failed\n";
        WaitForKey();
        return 1;
    }

    std::cout << "[Dumper] Success\n";
    WaitForKey();
    return 0;
}

#include "support.hpp"

int main(int argc, char** argv) {
    using namespace test;
    if (argc == 2 && std::string(argv[1]) == "--list") {
        for (const auto& c : cases())
            std::cout << c.id << '\t' << c.title << '\t' << c.api << '\t' << c.hint << '\n';
        return 0;
    }
    if (argc == 3) {
        for (const auto& c : cases()) {
            if (c.id != std::string(argv[1])) continue;
            try {
                seed = std::stoull(argv[2]);
                c.run();
                if (!checks) throw std::runtime_error("empty case");
                std::cout << "PASS\n";
                return 0;
            } catch (const Stop& stop) {
                return stop.skipped ? 3 : 1;
            } catch (const std::exception& ex) {
                std::cerr << c.id << ": " << ex.what() << std::endl;
                return 2;
            }
        }
    }
    std::cerr << "Use --list or CASE_ID SEED\n";
    return 2;
}

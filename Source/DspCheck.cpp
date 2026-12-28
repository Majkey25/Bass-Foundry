#include "DspChecks.h"

int main() {
    try {
        checkDsp();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

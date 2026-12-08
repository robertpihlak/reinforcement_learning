#include "sandbox/sandbox.h"

int main() {
    Sandbox sandbox;
    if (!sandbox.init())
        return 1;
    sandbox.run();
    return 0;
}

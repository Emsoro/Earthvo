// SPDX-License-Identifier: MIT
#include "MossSmokeTest.h"

#include <cstdio>

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    return earthvo::RunMossSmokeTest() ? 0 : 1;
}

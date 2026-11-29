// SPDX-License-Identifier: MIT
#include "MossSmokeTest.h"

#include <cstdio>

#include "ModelPaths.h"

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    earthvo::EnableModelDllSearch();
    return earthvo::RunMossSmokeTest() ? 0 : 1;
}

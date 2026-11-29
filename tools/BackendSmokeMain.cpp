// SPDX-License-Identifier: MIT
#include "BackendSmokeTest.h"
#include "ModelPaths.h"

int main() {
    earthvo::EnableModelDllSearch();
    return earthvo::RunBackendSmokeTest() ? 0 : 1;
}

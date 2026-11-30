// SPDX-License-Identifier: MIT
// Earthvo Studio - Werfs UI prototype.
#include "EarthvoVm.h"
#include "BackendSmokeTest.h"
#include "SampleHost.h"

#include "Diagnostics.h"
#include "FileDialog.h"
#include "Resources.h"
#include "Waml.h"

#include <windows.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>

namespace {

class LogBindingErrors final : public wui::IBindingDiagnostics {
public:
    void OnBindingError(std::string_view scope, std::string_view path,
                        std::string_view message) override {
        char buffer[512];
        std::snprintf(buffer, sizeof(buffer), "Earthvo binding error: scope=%.*s path=%.*s msg=%.*s\n",
                      static_cast<int>(scope.size()), scope.data(),
                      static_cast<int>(path.size()), path.data(),
                      static_cast<int>(message.size()), message.data());
        OutputDebugStringA(buffer);
    }
};

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    earthvo::EnableModelDllSearch();

    const bool selfTest = std::wstring(GetCommandLineW()).find(L"--selftest") != std::wstring::npos;

    auto vm = std::make_shared<app::EarthvoVm>();
    std::unique_ptr<wui::IFileDialogService> dialogs(wui::CreateWin32FileDialogService());
    wui::SetFileDialogService(dialogs.get());
    vm->SetDialogService(dialogs.get());

    sample::HostOptions options;
    options.resourceType = L"WAML_DOC";
    options.resourceId = 1;
    options.relativePath = "Earthvo.waml";
    options.title = L"Earthvo Studio 1.1.0 — 本地语音合成工作台";

    UINT dpiX = 96, dpiY = 96;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (monitor != nullptr &&
        SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) {
    }
    const float dpiScale = std::max(1.0f, static_cast<float>(std::max(dpiX, dpiY)) / 96.0f);
    const float screenW = static_cast<float>(GetSystemMetrics(SM_CXSCREEN));
    const float screenH = static_cast<float>(GetSystemMetrics(SM_CYSCREEN));
    const float maxW = std::max(720.0f, (screenW - 60.0f) / dpiScale);
    const float maxH = std::max(520.0f, (screenH - 60.0f) / dpiScale);
    options.widthDip = std::min(1180.0f, maxW);
    options.heightDip = std::min(760.0f, maxH);

    options.onFrame = [vm](float dt) { return vm->Tick(dt); };

    LogBindingErrors bindingErrors;
    wui::SetBindingDiagnostics(&bindingErrors);

    if (selfTest) {
        earthvo::RunBackendSmokeTest();
        auto loaded = wui::LoadWaml(L"WAML_DOC", 1, "Earthvo.waml");
        if (loaded.ok) {
            wui::ParseOptions parseOptions;
            parseOptions.fileName = loaded.FileName();
            wui::DiagnosticBag diagnostics;
            auto compiled = wui::CompileWaml(loaded.text, parseOptions, diagnostics);
            std::printf("Earthvo WAML compile: %s\n%s", compiled ? "OK" : "FAILED",
                        diagnostics.ToText().c_str());
        } else {
            std::printf("Earthvo WAML load failed: %s\n", loaded.error.c_str());
        }
    }

    const int code = sample::RunSample(instance, options,
                                       std::static_pointer_cast<wui::RefObject>(vm));
    wui::SetFileDialogService(nullptr);
    return code;
}

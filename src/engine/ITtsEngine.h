// SPDX-License-Identifier: MIT
#pragma once

#include "TtsTypes.h"

#include <string>

namespace earthvo {

class ITtsEngine {
public:
    virtual ~ITtsEngine() = default;

    virtual bool Initialize(std::string* error) = 0;
    virtual TtsResult Synthesize(const std::wstring& text, const std::string& voice,
                                 float speed, const ProgressCallback& progress,
                                 const CancelFlag& cancel, std::string* error) = 0;

    virtual int SampleRate() const = 0;
    virtual int Channels() const = 0;
};

} // namespace earthvo

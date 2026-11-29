// SPDX-License-Identifier: MIT
#pragma once

#include "ITtsEngine.h"
#include "TtsTypes.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace earthvo {

struct TtsEvent {
    enum class Type { Progress, Done, Error, AnalyzeProgress, AnalyzeDone, AnalyzeError };
    Type type = Type::Progress;
    int percent = 0;
    TtsResult result;
    VoiceprintProfile profile;
    std::string error;
};

// Owns the single inference worker. Events are queued under a lock and drained
// on the UI thread from onFrame; the worker never touches ViewModel state.
class TtsJobManager final {
public:
    ~TtsJobManager();

    void Start();
    void Shutdown();

    CancelFlag Generate(ITtsEngine& engine, const std::wstring& text,
                        const std::string& voice, float speed);
    CancelFlag AnalyzeVoiceprint(ITtsEngine& engine, const std::wstring& wavPath,
                                 const std::string& name, bool consent);
    void Cancel();
    bool IsBusy() const { return busy_.load(); }
    bool IsAnalyzing() const { return analyzing_.load(); }

    std::vector<TtsEvent> Drain();

private:
    struct Job {
        enum class Kind { Generate, Analyze } kind = Kind::Generate;
        ITtsEngine* engine = nullptr;
        std::wstring text;
        std::string voice;
        std::wstring wavPath;
        bool consent = false;
        float speed = 1.0f;
        CancelFlag cancel;
    };

    void Run();

    std::mutex queueMutex_;
    std::condition_variable queueCv_;
    std::deque<Job> jobs_;
    bool stopping_ = false;

    std::mutex eventMutex_;
    std::deque<TtsEvent> events_;

    std::atomic<bool> busy_{false};
    std::atomic<bool> analyzing_{false};
    std::thread worker_;
};

} // namespace earthvo

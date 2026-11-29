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
    enum class Type { Progress, Done, Error };
    Type type = Type::Progress;
    int percent = 0;
    TtsResult result;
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
    void Cancel();
    bool IsBusy() const { return busy_.load(); }

    std::vector<TtsEvent> Drain();

private:
    struct Job {
        ITtsEngine* engine = nullptr;
        std::wstring text;
        std::string voice;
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
    std::thread worker_;
};

} // namespace earthvo

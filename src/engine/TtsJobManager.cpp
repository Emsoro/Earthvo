// SPDX-License-Identifier: MIT
#include "TtsJobManager.h"

namespace earthvo {

TtsJobManager::~TtsJobManager() { Shutdown(); }

void TtsJobManager::Start() {
    if (worker_.joinable()) return;
    stopping_ = false;
    worker_ = std::thread([this] { Run(); });
}

void TtsJobManager::Shutdown() {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        stopping_ = true;
        for (auto& job : jobs_) {
            if (job.cancel) job.cancel->store(true);
        }
        jobs_.clear();
    }
    queueCv_.notify_all();
    if (worker_.joinable()) worker_.join();
    busy_.store(false);
    analyzing_.store(false);
}

CancelFlag TtsJobManager::Generate(ITtsEngine& engine, const std::wstring& text,
                                   const std::string& voice, float speed) {
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        Job job;
        job.kind = Job::Kind::Generate;
        job.engine = &engine;
        job.text = text;
        job.voice = voice;
        job.speed = speed;
        job.cancel = cancel;
        jobs_.push_back(std::move(job));
        busy_.store(true);
    }
    queueCv_.notify_one();
    return cancel;
}

CancelFlag TtsJobManager::AnalyzeVoiceprint(ITtsEngine& engine, const std::wstring& wavPath,
                                            const std::string& name, bool consent) {
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        Job job;
        job.kind = Job::Kind::Analyze;
        job.engine = &engine;
        job.wavPath = wavPath;
        job.voice = name;
        job.consent = consent;
        job.cancel = cancel;
        jobs_.push_back(std::move(job));
        analyzing_.store(true);
    }
    queueCv_.notify_one();
    return cancel;
}

void TtsJobManager::Cancel() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    for (auto& job : jobs_) {
        if (job.cancel) job.cancel->store(true);
    }
}

std::vector<TtsEvent> TtsJobManager::Drain() {
    std::deque<TtsEvent> drained;
    {
        std::lock_guard<std::mutex> lock(eventMutex_);
        drained.swap(events_);
    }
    return {drained.begin(), drained.end()};
}

void TtsJobManager::Run() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCv_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
            if (stopping_) break;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }

        std::string error;
        if (job.kind == Job::Kind::Analyze) {
            VoiceprintProfile profile;
            const bool ok = job.engine->AnalyzeVoiceprint(
                job.wavPath, job.voice, job.consent, profile,
                [this](int percent) {
                    TtsEvent event;
                    event.type = TtsEvent::Type::AnalyzeProgress;
                    event.percent = percent;
                    std::lock_guard<std::mutex> lock(eventMutex_);
                    events_.push_back(std::move(event));
                },
                job.cancel, &error);

            {
                std::lock_guard<std::mutex> lock(eventMutex_);
                TtsEvent event;
                if (ok && profile.promptFrameCount > 0) {
                    event.type = TtsEvent::Type::AnalyzeDone;
                    event.profile = std::move(profile);
                } else {
                    event.type = TtsEvent::Type::AnalyzeError;
                    if (job.cancel && job.cancel->load()) {
                        event.error = "已取消";
                    } else {
                        event.error = error.empty() ? "声纹分析失败" : error;
                    }
                }
                events_.push_back(std::move(event));
            }
            analyzing_.store(false);
            continue;
        }

        const TtsResult result = job.engine->Synthesize(
            job.text, job.voice, job.speed,
            [this](int percent) {
                TtsEvent event;
                event.type = TtsEvent::Type::Progress;
                event.percent = percent;
                std::lock_guard<std::mutex> lock(eventMutex_);
                events_.push_back(std::move(event));
            },
            job.cancel, &error);

        {
            std::lock_guard<std::mutex> lock(eventMutex_);
            TtsEvent event;
            if (job.cancel && job.cancel->load()) {
                event.type = TtsEvent::Type::Error;
                event.error = "已取消";
            } else if (result.ok) {
                event.type = TtsEvent::Type::Done;
                event.result = result;
            } else {
                event.type = TtsEvent::Type::Error;
                event.error = error.empty() ? "合成失败" : error;
            }
            events_.push_back(std::move(event));
        }
        busy_.store(false);
    }
}

} // namespace earthvo

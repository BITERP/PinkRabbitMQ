#pragma once

#include <amqpcpp.h>
#include <addin/biterp/Component.hpp>
#include <addin/biterp/Logger.hpp>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

class ChannelOpening {
public:
    explicit ChannelOpening(AMQP::Channel& channel) {
        channel.onReady([state = state] { state->complete({}); });
        channel.onError([state = state](const char* message) {
            state->complete(message);
            Biterp::Logging::error("Channel closed with reason: " + std::string(message));
        });
    }

    void wait(std::chrono::seconds timeout) const {
        std::unique_lock<std::mutex> lock(state->mutex);
        if (!state->changed.wait_for(lock, timeout, [this] { return state->result.has_value(); })) {
            throw Biterp::Error("AMQP channel open timeout");
        }
        if (!state->result->empty()) {
            throw Biterp::Error(*state->result);
        }
    }

private:
    struct State {
        void complete(std::string error) {
            std::lock_guard<std::mutex> lock(mutex);
            if (!result.has_value()) {
                result = std::move(error);
                changed.notify_one();
            }
        }

        std::mutex mutex;
        std::condition_variable changed;
        std::optional<std::string> result;
    };

    std::shared_ptr<State> state = std::make_shared<State>();
};

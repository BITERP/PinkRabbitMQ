#pragma once

#include <amqpcpp.h>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <memory>
#include "TCPHandler.h"

class ConnectionImpl{
public:
    ConnectionImpl(const AMQP::Address& address, std::chrono::seconds channelTimeout);
    virtual ~ConnectionImpl();
    void connect();
    void stop();
    AMQP::Channel* channel();
    AMQP::Channel* readChannel();

private:
    AMQP::Channel* getChannel(std::unique_ptr<AMQP::TcpChannel>& channel);

    static void loopThread(ConnectionImpl* thiz);

private:
    event_base* eventLoop;
    std::unique_ptr<TCPHandler> handler;
    std::unique_ptr<AMQP::TcpConnection> connection;

    std::unique_ptr<AMQP::TcpChannel> trChannel;
    std::unique_ptr<AMQP::TcpChannel> rcChannel;
    std::thread thread;
    std::mutex protocolMutex;
    std::atomic<bool> stopRequested{false};
    const std::chrono::seconds channelTimeout;
};

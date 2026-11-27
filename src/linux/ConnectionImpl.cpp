#include "ConnectionImpl.h"
#include "ChannelOpening.h"

ConnectionImpl::ConnectionImpl(const AMQP::Address& address, std::chrono::seconds channelTimeout) :
    channelTimeout(channelTimeout)
{
    static bool sslInited = false;
    if (!sslInited){
        SSL_library_init();
        sslInited = true;
    }
    eventLoop = event_base_new();
    handler.reset(new TCPHandler(eventLoop));
    connection.reset(new AMQP::TcpConnection(handler.get(), address));
    thread = std::thread(ConnectionImpl::loopThread, this);
}

ConnectionImpl::~ConnectionImpl() {
    stop();
    handler.reset();
    event_base_free(eventLoop);
}

void ConnectionImpl::stop() {
    if (!thread.joinable()) {
        return;
    }
    stopRequested = true;
    thread.join();
    connection->close(true);
    rcChannel.reset();
    trChannel.reset();
    connection.reset();
}

void ConnectionImpl::loopThread(ConnectionImpl* thiz) {
    event_base* loop = thiz->eventLoop;
    while (!thiz->stopRequested) {
        try {
            std::lock_guard<std::mutex> lock(thiz->protocolMutex);
            event_base_loop(loop, EVLOOP_NONBLOCK);
        }catch(std::exception& ex){
            Biterp::Logging::error("Channel loop error: " + std::string(ex.what()));
        }
    }
}


AMQP::Channel* ConnectionImpl::getChannel(std::unique_ptr<AMQP::TcpChannel>& channel) {
    std::unique_lock<std::mutex> lock(protocolMutex);
    if (!connection || !connection->usable() || handler->isLost()) {
        throw Biterp::Error("Connection lost " + handler->getError());
    }
    if (channel && channel->usable()) {
        return channel.get();
    }

    channel = std::make_unique<AMQP::TcpChannel>(connection.get());
    ChannelOpening opening(*channel);
    lock.unlock();
    try {
        opening.wait(channelTimeout);
    } catch (...) {
        stop();
        throw;
    }
    return channel.get();
}


void ConnectionImpl::connect() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    for (;;) {
        {
            std::lock_guard<std::mutex> lock(protocolMutex);
            if (connection->ready()) {
                return;
            }
            if (connection->closed() || std::chrono::steady_clock::now() >= deadline) {
                const auto& error = handler->getError();
                throw Biterp::Error(error.empty() ? "Connection timeout." : error);
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}


AMQP::Channel* ConnectionImpl::channel() {
    return getChannel(trChannel);
}


AMQP::Channel* ConnectionImpl::readChannel() {
    return getChannel(rcChannel);
}

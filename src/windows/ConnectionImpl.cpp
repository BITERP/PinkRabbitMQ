#include "ConnectionImpl.h"
#include "ChannelOpening.h"

ConnectionImpl::ConnectionImpl(const AMQP::Address& address, std::chrono::seconds channelTimeout) :
	handler(address.hostname(), address.port(), address.secure(), protocolMutex),
	channelTimeout(channelTimeout)
{
	connection.reset(new AMQP::Connection(&handler, address.login(), address.vhost()));
	handler.setConnection(connection.get());
	thread = std::thread(SimplePocoHandler::loopThread, &handler);
}

ConnectionImpl::~ConnectionImpl() {
	stop();
}

void ConnectionImpl::stop() {
	if (!thread.joinable()) {
		return;
	}
	handler.stopLoop();
	thread.join();
	rcChannel.reset();
	trChannel.reset();
	connection.reset();
}

AMQP::Channel* ConnectionImpl::getChannel(std::unique_ptr<AMQP::Channel>& channel) {
	std::unique_lock<std::mutex> lock(protocolMutex);
	if (!connection || !connection->usable() || handler.isClosed()) {
		throw Biterp::Error("Connection lost " + handler.getError());
	}
	if (channel && channel->usable()) {
		return channel.get();
	}

	channel = std::make_unique<AMQP::Channel>(connection.get());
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
			if (!connection->waiting() || std::chrono::steady_clock::now() >= deadline) {
				const auto& error = handler.getError();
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

#pragma once

#include <amqpcpp.h>
#include <chrono>
#include <mutex>
#include <thread>
#include "SimplePocoHandler.h"

class ConnectionImpl{
public:
	ConnectionImpl(const AMQP::Address& address, std::chrono::seconds channelTimeout);
	virtual ~ConnectionImpl();
	void connect();
	void stop();
	AMQP::Channel* channel();
	AMQP::Channel* readChannel();

private:
	AMQP::Channel* getChannel(std::unique_ptr<AMQP::Channel>& channel);

private:
	std::mutex protocolMutex;
	SimplePocoHandler handler;
	std::unique_ptr<AMQP::Connection> connection;
	std::unique_ptr<AMQP::Channel> trChannel;
	std::unique_ptr<AMQP::Channel> rcChannel;
	std::thread thread;
	const std::chrono::seconds channelTimeout;
};

// SPDX-License-Identifier: GPL-3.0-or-later

#include "../sys_channel.h"

// Nobody starts a page or is started by one, so there never is a channel

idSysChannel::~idSysChannel() = default;

bool idSysChannel::Send( std::string_view ) {
	return false;
}

channelEnd_t idSysChannel::Receive( std::string &, double ) {
	return CHANNEL_CLOSED;
}

void idSysChannel::Finish() {}

std::unique_ptr<idSysChannel> idSysChannel::ToParent() {
	return nullptr;
}

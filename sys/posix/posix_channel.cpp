// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../sys_channel.h"
#include "posix_channel.h"

idSysChannel::~idSysChannel() {
	close( descriptor );
}

/*
================
idSysChannel::Send
================
*/
bool idSysChannel::Send( std::string_view line ) {
	std::string text( line );
	text += '\n';

	for ( size_t sent = 0; sent < text.size(); ) {
		// a reader who is gone is an error, not a signal
		const ssize_t length = send(
			descriptor, text.data() + sent, text.size() - sent, MSG_NOSIGNAL );

		if ( length == -1 && errno == EINTR ) {
			continue;
		}
		if ( length <= 0 ) {
			return false;
		}
		sent += length;
	}
	return true;
}

/*
================
idSysChannel::Receive
================
*/
channelEnd_t idSysChannel::Receive( std::string &line, double timeout ) {
	using clock_t = std::chrono::steady_clock;

	const auto limit = std::chrono::duration_cast<clock_t::duration>(
		std::chrono::duration<double>( std::min( timeout, 1e6 ) ) );
	const auto deadline = clock_t::now() + limit;

	while ( true ) {
		if ( const size_t end = buffer.find( '\n' );
			end != std::string::npos ) {
			line = buffer.substr( 0, end );
			buffer.erase( 0, end + 1 );
			return CHANNEL_LINE;
		}

		int wait = -1;
		if ( timeout > 0.0 ) {
			const auto left = std::chrono::ceil<std::chrono::milliseconds>(
				deadline - clock_t::now() );
			wait = (int)std::clamp<int64_t>( left.count(), 0, INT_MAX );
		}

		pollfd    ready = { descriptor, POLLIN, 0 };
		const int count = poll( &ready, 1, wait );
		if ( count == -1 && errno == EINTR ) {
			continue;
		}
		if ( count == 0 ) {
			return CHANNEL_TIMED_OUT;
		}

		char          chunk[16384];
		const ssize_t length = recv( descriptor, chunk, sizeof( chunk ), 0 );
		if ( length == -1 && errno == EINTR ) {
			continue;
		}
		if ( length <= 0 ) {
			return CHANNEL_CLOSED;
		}
		buffer.append( chunk, length );
	}
}

void idSysChannel::Finish() {
	shutdown( descriptor, SHUT_WR );
}

/*
================
idSysChannel::ToParent
================
*/
std::unique_ptr<idSysChannel> idSysChannel::ToParent() {
	struct stat st;

	if ( fstat( CHANNEL_DESCRIPTOR, &st ) == -1 || !S_ISSOCK( st.st_mode ) ) {
		return nullptr;
	}

	// what this program starts has no part in it
	fcntl( CHANNEL_DESCRIPTOR, F_SETFD, FD_CLOEXEC );
	return std::make_unique<idSysChannel>( CHANNEL_DESCRIPTOR );
}

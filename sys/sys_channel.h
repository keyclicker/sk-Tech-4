// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <string>
#include <string_view>

/*
==============================================================================

    A line between two processes

    One program starts another and talks to it, a line of text at a time. The
    line has no name and no address: nobody but the two can reach it. It ends
    when one of them does.

==============================================================================
*/

enum channelEnd_t {
	CHANNEL_LINE,     // there is one
	CHANNEL_CLOSED,   // the other side is gone
	CHANNEL_TIMED_OUT // nothing came until now
};

class idSysChannel {
public:
	// takes a connected descriptor over and closes it at the end
	explicit idSysChannel( int descriptor ) : descriptor( descriptor ) {}
	~idSysChannel();

	idSysChannel( const idSysChannel & ) = delete;
	idSysChannel &operator=( const idSysChannel & ) = delete;

	// a line without its end, false if the other side is gone
	bool Send( std::string_view line );

	// wait for a line, so many seconds or for ever if it is 0
	channelEnd_t Receive( std::string &line, double timeout = 0.0 );

	// tell the other side that no more lines will come
	void Finish();

	// The one to the program that started this one, nullptr if it made none
	static std::unique_ptr<idSysChannel> ToParent();

private:
	int         descriptor;
	std::string buffer; // what came after the last line
};

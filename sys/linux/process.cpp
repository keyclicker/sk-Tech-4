// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <climits>
#include <csignal>
#include <string>

#include <fcntl.h>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../idlib/precompiled.h"

#include "../sys_process.h"

using processClock_t = std::chrono::steady_clock;

/*
================
ExecuteChild

In the new process. If there is no such program, errno goes to the parent
================
*/
[[noreturn]] static void ExecuteChild(
	char *const *arguments, int output, int error ) {
	// a game without a parent would run forever
	prctl( PR_SET_PDEATHSIG, SIGTERM );

	const int input = open( "/dev/null", O_RDONLY );
	dup2( input, STDIN_FILENO );
	dup2( output, STDOUT_FILENO );
	dup2( output, STDERR_FILENO );

	// ignored signals stay ignored in the new program
	signal( SIGPIPE, SIG_DFL );

	execv( arguments[0], arguments );

	const int                      reason = errno;
	[[maybe_unused]] const ssize_t written =
		write( error, &reason, sizeof( reason ) );
	_exit( EXIT_FAILURE );
}

/*
================
ReadLines

Hand over the output until there is no more, false if the time is up
================
*/
static bool ReadLines( int from, processClock_t::time_point deadline,
	const std::function<void( std::string_view )> &output ) {
	std::string buffer;
	bool        inTime = true;

	while ( true ) {
		int wait = -1;
		if ( deadline != processClock_t::time_point::max() ) {
			const auto left = std::chrono::ceil<std::chrono::milliseconds>(
				deadline - processClock_t::now() );
			wait = (int)std::clamp<int64_t>( left.count(), 0, INT_MAX );
		}

		pollfd    ready = { from, POLLIN, 0 };
		const int count = poll( &ready, 1, wait );
		if ( count == -1 && errno == EINTR ) {
			continue;
		}
		if ( count == 0 ) {
			inTime = false;
			break;
		}

		char          chunk[4096];
		const ssize_t length = read( from, chunk, sizeof( chunk ) );
		if ( length <= 0 ) {
			break;
		}
		buffer.append( chunk, length );

		size_t end;
		while ( ( end = buffer.find( '\n' ) ) != std::string::npos ) {
			output( std::string_view( buffer ).substr( 0, end ) );
			buffer.erase( 0, end + 1 );
		}
	}

	if ( !buffer.empty() ) {
		output( buffer );
	}
	return inTime;
}

/*
================
StopChild

The engine quits in order when it is asked to. Whatever doesn't is killed
================
*/
static void StopChild( pid_t child, int from,
	const std::function<void( std::string_view )> &output ) {
	kill( child, SIGTERM );

	const auto patience = processClock_t::now() + std::chrono::seconds( 5 );
	if ( !ReadLines( from, patience, output ) ) {
		kill( child, SIGKILL );
	}
}

/*
================
Sys_RunProcess
================
*/
sysProcessResult_t Sys_RunProcess( const std::vector<std::string> &command,
	double timeout, const std::function<void( std::string_view )> &output ) {
	std::vector<char *> arguments;
	arguments.reserve( command.size() + 1 );
	for ( const std::string &argument : command ) {
		arguments.push_back( const_cast<char *>( argument.c_str() ) );
	}
	arguments.push_back( nullptr );

	// both ends of a pipe close in the child once the program starts
	int text[2];
	int error[2];
	if ( pipe2( text, O_CLOEXEC ) == -1 ) {
		return { PROCESS_NOT_STARTED, 0, strerror( errno ) };
	}
	if ( pipe2( error, O_CLOEXEC ) == -1 ) {
		const int reason = errno;
		close( text[0] );
		close( text[1] );
		return { PROCESS_NOT_STARTED, 0, strerror( reason ) };
	}

	const pid_t child = fork();
	if ( child == 0 ) {
		ExecuteChild( arguments.data(), text[1], error[1] );
	}
	int reason = child == -1 ? errno : 0;

	close( text[1] );
	close( error[1] );

	// the end of this pipe means that the program has started
	if ( child != -1
		&& read( error[0], &reason, sizeof( reason ) ) != sizeof( reason ) ) {
		reason = 0;
	}
	close( error[0] );

	bool inTime = true;
	if ( !reason ) {
		const auto limit = std::chrono::duration_cast<processClock_t::duration>(
			std::chrono::duration<double>( Min( timeout, 1e6 ) ) );
		const auto deadline = timeout > 0.0 ? processClock_t::now() + limit
											: processClock_t::time_point::max();

		inTime = ReadLines( text[0], deadline, output );
		if ( !inTime ) {
			StopChild( child, text[0], output );
		}
	}
	close( text[0] );

	int status = 0;
	if ( child != -1 ) {
		while ( waitpid( child, &status, 0 ) == -1 && errno == EINTR ) {}
	}

	if ( reason ) {
		return { PROCESS_NOT_STARTED, 0, strerror( reason ) };
	}
	if ( !inTime ) {
		return { PROCESS_TIMED_OUT };
	}
	if ( WIFSIGNALED( status ) ) {
		return { PROCESS_CRASHED, WTERMSIG( status ),
			strsignal( WTERMSIG( status ) ) };
	}
	return { PROCESS_EXITED, WEXITSTATUS( status ) };
}

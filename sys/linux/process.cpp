// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <climits>
#include <csignal>
#include <string>

#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../idlib/precompiled.h"

#include "../posix/posix_channel.h"
#include "../sys_process.h"

using processClock_t = std::chrono::steady_clock;

/*
================
childSetup_t

What a new process gets. Everything is ready before the fork, a child of a
program with threads may not even allocate memory
================
*/
struct childSetup_t {
	char *const *arguments;
	char *const *environment;
	int          output;       // of what it prints
	int          channel = -1; // to us, if there is one
	int          deathSignal;  // what it gets when we die
};

/*
================
ExecuteChild

In the new process. If there is no such program, errno goes to the parent
================
*/
[[noreturn]] static void ExecuteChild( const childSetup_t &setup, int error ) {
	// a game without a parent would run forever
	prctl( PR_SET_PDEATHSIG, setup.deathSignal );

	const int input = open( "/dev/null", O_RDONLY );
	dup2( input, STDIN_FILENO );
	dup2( setup.output, STDOUT_FILENO );
	dup2( setup.output, STDERR_FILENO );

	if ( setup.channel != -1 ) {
		// out of the way first, one of them may have the number
		constexpr int free = CHANNEL_DESCRIPTOR + 1;

		error = fcntl( error, F_DUPFD_CLOEXEC, free );
		dup2(
			fcntl( setup.channel, F_DUPFD_CLOEXEC, free ), CHANNEL_DESCRIPTOR );
	}

	// ignored signals stay ignored in the new program
	signal( SIGPIPE, SIG_DFL );

	execve( setup.arguments[0], setup.arguments, setup.environment );

	const int                      reason = errno;
	[[maybe_unused]] const ssize_t written =
		write( error, &reason, sizeof( reason ) );
	_exit( EXIT_FAILURE );
}

/*
================
StartChild

Fails with an errno
================
*/
static std::expected<pid_t, int> StartChild( const childSetup_t &setup ) {
	// it closes in the child once the program starts
	int error[2];
	if ( pipe2( error, O_CLOEXEC ) == -1 ) {
		return std::unexpected( errno );
	}

	const pid_t child = fork();
	if ( child == 0 ) {
		ExecuteChild( setup, error[1] );
	}
	int reason = child == -1 ? errno : 0;
	close( error[1] );

	// the end of this pipe means that the program has started
	if ( child != -1
		&& read( error[0], &reason, sizeof( reason ) ) == sizeof( reason ) ) {
		waitpid( child, nullptr, 0 );
	}
	close( error[0] );

	if ( reason ) {
		return std::unexpected( reason );
	}
	return child;
}

// a list as execve() wants it, good as long as the strings are
static std::vector<char *> ToPointers(
	const std::vector<std::string> &strings ) {
	std::vector<char *> pointers;

	pointers.reserve( strings.size() + 1 );
	for ( const std::string &string : strings ) {
		pointers.push_back( const_cast<char *>( string.c_str() ) );
	}
	pointers.push_back( nullptr );
	return pointers;
}

static sysProcessResult_t ToResult( int status ) {
	if ( WIFSIGNALED( status ) ) {
		return { PROCESS_CRASHED, WTERMSIG( status ),
			strsignal( WTERMSIG( status ) ) };
	}
	return { PROCESS_EXITED, WEXITSTATUS( status ) };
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
	int text[2];
	if ( pipe2( text, O_CLOEXEC ) == -1 ) {
		return { PROCESS_NOT_STARTED, 0, strerror( errno ) };
	}

	const auto child = StartChild( {
		.arguments = ToPointers( command ).data(),
		.environment = environ,
		.output = text[1],
		.deathSignal = SIGTERM,
	} );
	close( text[1] );
	if ( !child ) {
		close( text[0] );
		return { PROCESS_NOT_STARTED, 0, strerror( child.error() ) };
	}

	const auto limit = std::chrono::duration_cast<processClock_t::duration>(
		std::chrono::duration<double>( Min( timeout, 1e6 ) ) );
	const auto deadline = timeout > 0.0 ? processClock_t::now() + limit
										: processClock_t::time_point::max();

	const bool inTime = ReadLines( text[0], deadline, output );
	if ( !inTime ) {
		StopChild( *child, text[0], output );
	}
	close( text[0] );

	int status = 0;
	while ( waitpid( *child, &status, 0 ) == -1 && errno == EINTR ) {}

	return inTime ? ToResult( status )
				  : sysProcessResult_t{ PROCESS_TIMED_OUT };
}

/*
==============================================================================

    idSysProcess

==============================================================================
*/

/*
================
idSysProcess::Start
================
*/
std::expected<std::unique_ptr<idSysProcess>, std::string> idSysProcess::Start(
	const sysProcessSetup_t &setup ) {
	const int log = open( setup.log.c_str(),
		O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0666 );
	if ( log == -1 ) {
		return std::unexpected( setup.log + ": " + strerror( errno ) );
	}

	int ends[2];
	if ( socketpair( AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends ) == -1 ) {
		const int reason = errno;
		close( log );
		return std::unexpected( strerror( reason ) );
	}

	// those of the setup come first and count
	std::vector<std::string> environment = setup.environment;
	for ( char **variable = environ; *variable; variable++ ) {
		environment.emplace_back( *variable );
	}

	const auto child = StartChild( {
		.arguments = ToPointers( setup.command ).data(),
		.environment = ToPointers( environment ).data(),
		.output = log,
		.channel = ends[1],
		.deathSignal = SIGKILL,
	} );
	close( log );
	close( ends[1] );
	if ( !child ) {
		close( ends[0] );
		return std::unexpected( strerror( child.error() ) );
	}
	return std::unique_ptr<idSysProcess>( new idSysProcess( *child, ends[0] ) );
}

idSysProcess::~idSysProcess() {
	if ( !result ) {
		Kill();
		Wait( 60.0 );
	}
}

/*
================
idSysProcess::Wait
================
*/
std::optional<sysProcessResult_t> idSysProcess::Wait( double timeout ) {
	if ( result ) {
		return result;
	}

	// it can be read once the process has ended
	const int  watch = (int)syscall( SYS_pidfd_open, id, 0 );
	pollfd     ready = { watch, POLLIN, 0 };
	const auto limit = std::chrono::duration<double>( Min( timeout, 1e6 ) );
	const auto deadline = processClock_t::now()
		+ std::chrono::duration_cast<processClock_t::duration>( limit );

	int count;
	do {
		const auto left = std::chrono::ceil<std::chrono::milliseconds>(
			deadline - processClock_t::now() );
		count = poll(
			&ready, 1, (int)std::clamp<int64_t>( left.count(), 0, INT_MAX ) );
	} while ( count == -1 && errno == EINTR );
	close( watch );

	if ( count == 0 ) {
		return std::nullopt;
	}

	int status = 0;
	while ( waitpid( id, &status, 0 ) == -1 && errno == EINTR ) {}
	result = ToResult( status );
	return result;
}

// once it was waited for, the number may belong to somebody else
void idSysProcess::Abort() {
	if ( !result ) {
		kill( id, SIGABRT );
	}
}

void idSysProcess::Kill() {
	if ( !result ) {
		kill( id, SIGKILL );
	}
}

/*
==============================================================================

    idSysLock

==============================================================================
*/

std::unique_ptr<idSysLock> idSysLock::Take( const std::string &path ) {
	const int file = open( path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0666 );
	if ( file == -1 ) {
		return nullptr;
	}
	if ( flock( file, LOCK_EX | LOCK_NB ) == -1 ) {
		close( file );
		return nullptr;
	}
	return std::unique_ptr<idSysLock>( new idSysLock( file ) );
}

idSysLock::~idSysLock() {
	close( file );
}

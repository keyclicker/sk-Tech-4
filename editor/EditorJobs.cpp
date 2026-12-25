// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <fstream>

#include "EditorJobs.h"

bool idEditorJobs::Start( editorJob_t newJob ) {
	Stop();
	job = std::move( newJob );
	error.clear();

	std::error_code failed;
	std::filesystem::create_directories( logs, failed );

	sysProcessSetup_t setup = { .log = LogFile().string() };
	setup.command.push_back( ( programs / "sk4" ).string() );
	setup.command.append_range( job.arguments );

	auto started = idSysProcess::Start( setup );
	if ( !started ) {
		error = "can't start sk4: " + started.error();
		return false;
	}
	process = std::move( *started );
	return true;
}

void idEditorJobs::Stop() {
	process.reset();
}

/*
================
idEditorJobs::LastLine

The end of a log may be enough. The answer of sk4 is one line, and the last
================
*/
std::string idEditorJobs::LastLine( std::streamoff most ) const {
	std::ifstream file( LogFile(), std::ios::binary | std::ios::ate );
	const auto    size = static_cast<std::streamoff>( file.tellg() );
	if ( size <= 0 ) {
		return {};
	}
	file.seekg( std::max<std::streamoff>( 0, size - most ) );

	std::string line;
	std::string last;
	while ( std::getline( file, line ) ) {
		if ( !line.empty() ) {
			last = std::move( line );
		}
	}
	return last;
}

std::string idEditorJobs::Progress() const {
	constexpr std::streamoff ENOUGH = 4096;
	constexpr size_t         LONGEST = 100;

	const std::string line = LastLine( ENOUGH );
	return line.starts_with( '{' ) ? std::string() : line.substr( 0, LONGEST );
}

std::optional<idEditorJobs::end_t> idEditorJobs::Poll() {
	if ( !process || !process->Wait( 0.0 ) ) {
		return std::nullopt;
	}
	process.reset();

	constexpr std::streamoff LARGEST = 16 << 20; // of an answer
	const auto               answer = idJson::Parse( LastLine( LARGEST ) );
	return end_t{ job, answer ? *answer : idJson() };
}

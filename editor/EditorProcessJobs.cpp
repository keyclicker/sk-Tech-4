// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <filesystem>
#include <fstream>

#include "../edit/EditProject.h"
#include "../sys/sys_process.h"
#include "EditorJobs.h"

/*
==============================================================================

    Jobs on a desktop

    By sk4 in a process of its own. What it prints goes into a file.

==============================================================================
*/

class idEditorProcessJobs : public idEditorJobs {
public:
	explicit idEditorProcessJobs( const editSettings_t &settings )
		: settings( settings ) {}

	bool Start( editorJob_t newJob ) override;
	void Stop() override { process.reset(); }

	bool IsRunning() const override { return process != nullptr; }
	std::string Progress() const override;

	std::optional<end_t> Poll() override;

private:
	const editSettings_t         &settings;
	std::unique_ptr<idSysProcess> process;

	std::filesystem::path LogFolder() const {
		return settings.project / idEditProject::LOCAL_FOLDER;
	}
	std::filesystem::path LogFile() const {
		return LogFolder() / "editor-job.log";
	}
	std::string LastLine( std::streamoff most ) const;
};

std::unique_ptr<idEditorJobs> idEditorJobs::Make( idEditSession &session ) {
	return std::make_unique<idEditorProcessJobs>( session.GetSettings() );
}

bool idEditorProcessJobs::Start( editorJob_t newJob ) {
	Stop();
	job = std::move( newJob );
	error.clear();

	std::error_code failed;
	std::filesystem::create_directories( LogFolder(), failed );

	sysProcessSetup_t setup = { .log = LogFile().string() };
	setup.command.push_back( ( settings.programs / "sk4" ).string() );
	switch ( job.kind ) {
		case editorJobKind_t::COMPILE:
			setup.command.append_range(
				std::vector<std::string>{ "map", "compile", job.map } );
			break;
		case editorJobKind_t::PLAY:
			setup.command.append_range( std::vector<std::string>{
				"project", "run", "--map", job.map } );
			break;
	}
	setup.command.append_range( std::vector<std::string>{ "--project",
		settings.project.string(), "--data", settings.data.string() } );

	auto started = idSysProcess::Start( setup );
	if ( !started ) {
		error = "can't start sk4: " + started.error();
		return false;
	}
	process = std::move( *started );
	return true;
}

/*
================
idEditorProcessJobs::LastLine

The end of a log may be enough. The answer of sk4 is one line, and the last
================
*/
std::string idEditorProcessJobs::LastLine( std::streamoff most ) const {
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

std::string idEditorProcessJobs::Progress() const {
	constexpr std::streamoff ENOUGH = 4096;

	return ProgressOf( LastLine( ENOUGH ) );
}

std::optional<idEditorJobs::end_t> idEditorProcessJobs::Poll() {
	if ( !process || !process->Wait( 0.0 ) ) {
		return std::nullopt;
	}
	process.reset();

	constexpr std::streamoff LARGEST = 16 << 20; // of an answer
	const auto               answer = idJson::Parse( LastLine( LARGEST ) );
	return end_t{ job, answer ? *answer : idJson() };
}

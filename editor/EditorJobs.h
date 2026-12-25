// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../idlib/Json.h"
#include "../sys/sys_process.h"

/*
==============================================================================

    What takes long

    An operation that somebody else does while the window goes on: `sk4`, in a
    process of its own with files as the only thing in common. One at a time.

==============================================================================
*/

struct editorJob_t {
	std::string              name;      // for the user, `Compile`
	std::vector<std::string> arguments; // of sk4
};

class idEditorJobs {
public:
	// The folder of sk4, and one for what it prints
	idEditorJobs( std::filesystem::path programs, std::filesystem::path logs )
		: programs( std::move( programs ) ), logs( std::move( logs ) ) {}

	// False if it can't be started, Error says why
	bool Start( editorJob_t newJob );
	void Stop();

	bool IsRunning() const { return process != nullptr; }
	const editorJob_t &Job() const { return job; }
	const std::string &Error() const { return error; }
	// the last thing that it has printed
	std::string Progress() const;

	// What sk4 has answered, once and when it is over. Null if it was no answer
	struct end_t {
		editorJob_t job;
		idJson      answer;
	};
	std::optional<end_t> Poll();

private:
	std::filesystem::path         programs;
	std::filesystem::path         logs;
	editorJob_t                   job;
	std::unique_ptr<idSysProcess> process;
	std::string                   error;

	std::filesystem::path LogFile() const { return logs / "editor-job.log"; }
	std::string LastLine( std::streamoff most ) const;
};

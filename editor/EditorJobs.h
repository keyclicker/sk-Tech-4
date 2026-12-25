// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "../edit/EditSession.h"

/*
==============================================================================

    What takes long

    Something that another program does while the window goes on, with files as
    the only thing in common. One at a time.

    `sk4` does it on a desktop. In a page the server starts it, and the game is
    another page.

==============================================================================
*/

enum class editorJobKind_t {
	COMPILE,
	PLAY
};

struct editorJob_t {
	std::string     name; // for the user, `Compiling`
	editorJobKind_t kind = editorJobKind_t::COMPILE;
	std::string     map;
};

class idEditorJobs {
public:
	static std::unique_ptr<idEditorJobs> Make( idEditSession &session );

	virtual ~idEditorJobs() = default;

	// False if it can't be started, Error says why
	virtual bool Start( editorJob_t newJob ) = 0;
	virtual void Stop() = 0;

	virtual bool IsRunning() const = 0;
	// the last thing that it has printed
	virtual std::string Progress() const = 0;

	// What the job has answered, as sk4 does, once and when it is over. Null if
	// it was no answer
	struct end_t {
		editorJob_t job;
		idJson      answer;
	};
	virtual std::optional<end_t> Poll() = 0;

	const editorJob_t &Job() const { return job; }
	const std::string &Error() const { return error; }

protected:
	editorJob_t job;
	std::string error;

	// of a line of the output, the answer of sk4 is none
	static std::string ProgressOf( std::string_view line );
};

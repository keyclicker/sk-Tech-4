// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "EditHelper.h"
#include "EditIngredients.h"
#include "EditProject.h"

/*
==============================================================================

    The program that draws assets

    sktech4-preview has a GPU and the renderer, which nothing in edit/ has. It
    stays for more pictures, as only the first one takes long. But it reads
    a file once, so there has to be a new one after a change of what it has
    read. See preview/main.cpp for what it can be asked.

==============================================================================
*/

class idEditPreviewer {
public:
	// It has all decls from the beginning, so it has to know their files
	static editResult_t<std::unique_ptr<idEditPreviewer>> Start(
		const std::filesystem::path &programs, const editVariables_t &variables,
		const std::filesystem::path &folder, editStates_t declFiles );

	static std::filesystem::path Program(
		const std::filesystem::path &programs ) {
		return programs / "sktech4-preview";
	}

	~idEditPreviewer();

	idEditPreviewer( const idEditPreviewer & ) = delete;
	idEditPreviewer &operator=( const idEditPreviewer & ) = delete;

	// Whether it would draw what is in the files now
	bool IsCurrent(
		const editStates_t &ingredients, const editStates_t &declFiles ) const;

	editResult_t<idJson> Ask( const idJson &request,
		const editStates_t &ingredients, std::vector<std::string> &warnings );

	bool IsRunning() const { return helper->IsRunning(); }

private:
	std::unique_ptr<idEditHelper> helper;
	editStates_t                  declFiles;
	editStates_t                  known; // of all that was asked for

	idEditPreviewer() = default;
};

editStates_t EditPreviewer_DeclFiles( const idEditDecls &decls );

// Something for the name of a file that nobody else makes
std::string EditPreviewer_UniqueName();

// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// before idlib, which redefines functions of the C library as macros
#include <optional>
#include <string>
#include <vector>

#include "../../toolkit/Kit.h"
#include "../../toolkit/KitRobot.h"
#include "../../toolkit/KitWidgetParts.h"

#include "../../idlib/precompiled.h"

#include "../Test.h"

// A platform without a window, which remembers what it was asked for
class idFakePlatform final : public idKitPlatform {
public:
	double Time() override { return time; }
	void SetCursor( kitCursor_t wanted ) override { cursor = wanted; }
	void SetTextInput( const kitRect_t *caret ) override {
		textInput = caret ? std::optional( *caret ) : std::nullopt;
	}
	void SetClipboard( std::string_view text ) override { clipboard = text; }
	void RequestPaste() override {
		if ( ui ) {
			ui->Event( { .type = kitEventType_t::PASTE, .text = clipboard } );
		}
	}

	idKit                   *ui = nullptr; // gets what is pasted
	double                   time = 0.0;
	kitCursor_t              cursor = kitCursor_t::ARROW;
	std::optional<kitRect_t> textInput;
	std::string              clipboard;
};

// Every character is 8 pixels wide, so that a test can count them
class idFakeText final : public idKitTextSource {
public:
	float Width( std::string_view text, kitTextStyle_t style ) override {
		return Carets( text, style ).back();
	}
	float LineHeight( kitTextStyle_t ) override { return 16.0f; }

	std::span<const float> Carets(
		std::string_view text, kitTextStyle_t ) override {
		carets.assign( 1, 0.0f );
		for ( size_t at = 0; at < text.size(); ) {
			const size_t next = KitUtf8_Next( text, at );
			const float  x = carets.back();

			carets.resize( next, x );
			carets.push_back( x + 8.0f );
			at = next;
		}
		return carets;
	}

private:
	std::vector<float> carets;
};

// An interface of 400 x 300, and a user for it
struct uiTest_t {
	explicit uiTest_t( idKit::program_t described, float scale = 1.0f )
		: program( std::move( described ) ) {
		platform.ui = &ui;
		ui.SetView( 400.0f, 300.0f, scale );
		ui.Frame( program );
	}

	void Frame() { ui.Frame( program ); }

	// a command of the robot, which has to work
	void Do( const char *line ) {
		const idKitRobot::result_t result = robot.Do( line );
		if ( !result ) {
			idTest::Fail( line, 0, result.error().c_str() );
		}
	}

	// the node, or an empty one after a failure
	kitNode_t Node( const char *path ) {
		const kitNode_t *node = robot.Find( path );
		if ( !node ) {
			idTest::Fail( path, 0, "not there" );
		}
		return node ? *node : kitNode_t{};
	}
	bool Has( const char *path ) { return robot.Find( path ) != nullptr; }
	std::string FocusLabel() {
		const int node = ui.Tree().Find( ui.Focus() );
		return node != KIT_NO_NODE ? std::string( ui.Tree()[node].label ) : "";
	}

	idFakePlatform   platform;
	idFakeText       text;
	idKit::program_t program;
	idKit            ui{ platform, text };
	idKitRobot       robot{ ui, program };
};

#define CHECK_RECT( node, left, top, width, height ) \
	do {                                             \
		const kitRect_t checked = ( node ).rect;     \
		CHECK_EQ( checked.x, left );                 \
		CHECK_EQ( checked.y, top );                  \
		CHECK_EQ( checked.w, width );                \
		CHECK_EQ( checked.h, height );               \
	} while ( 0 )

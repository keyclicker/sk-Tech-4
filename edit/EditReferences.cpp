// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include "precompiled.h"

#include "EditReferences.h"

// looked up in game/
static constexpr std::string_view gameKeys[] = {
	"bind",         // idEntity::InitBind
	"cameraTarget", // idEntity::Event_UpdateCameraTarget
	"camShot",      // idObjective::Event_CamShot
	"ent1",         // idSpring::Event_LinkSpring
	"ent2",
	"entityname",   // idTrigger_EntityName
	"innerDoor",    // idElevator
	"owner",        // idMoveable, idItem
	"switchToView", // idTarget_SetInfluence
	"syncLock",     // idDoor
	"visualView",   // idPlayerStart::TeleportPlayer
	"attachedTo",   // idCameraView::Event_SetAttachments
	"attachedView",
};

// followed by anything: target, target1, targetname
static constexpr std::string_view gamePrefixes[] = {
	"target",         // idGameLocal::GetTargets
	"guiTarget",      // idMover
	"buddy",          // idMover_Binary, idDoor
	"floorDoor_",     // idElevator
	"statusGui",      // idElevator
	"triggerBlocked", // idDoor
	"triggerClosed",
	"triggerOpened",
};

// looked up by scripts, with getEntityKey or sys.getEntity
static constexpr std::string_view scriptKeys[] = {
	"alt_path1",
	"alt_path2",
	"alt_path3",
	"enemy",
	"focus",
	"spawn_target",
	"trigger",
};

static constexpr std::string_view scriptPrefixes[] = {
	"attack_target",
	"wakeup_target",
};

// idStr::Icmp for text without a zero at the end, which knows only ASCII
bool EditText_Equal( std::string_view a, std::string_view b ) {
	const auto lower = []( char c ) {
		return c >= 'A' && c <= 'Z' ? static_cast<char>( c + 'a' - 'A' ) : c;
	};
	return std::ranges::equal( a, b, {}, lower, lower );
}

bool EditKey_IsReference( std::string_view key ) {
	const auto isKey = [&]( std::string_view known ) {
		return EditText_Equal( key, known );
	};
	const auto hasPrefix = [&]( std::string_view known ) {
		return EditText_Equal( key.substr( 0, known.size() ), known );
	};

	return std::ranges::any_of( gameKeys, isKey )
		|| std::ranges::any_of( scriptKeys, isKey )
		|| std::ranges::any_of( gamePrefixes, hasPrefix )
		|| std::ranges::any_of( scriptPrefixes, hasPrefix );
}

bool EditKey_IsModel( std::string_view key ) {
	return EditText_Equal( key, "model" ) || EditText_Equal( key, "clipmodel" );
}

// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>

#include "../edit/Operations.h"
#include "../host/HostEngine.h"
#include "EditorInspector.h"
#include "EditorLevel.h"
#include "EditorOutliner.h"
#include "EditorViewport.h"

/*
==============================================================================

    The editor

    What the window shows and what the user does with it. The level is changed
    by operations of the session and by nothing else, see docs/editor.md.

==============================================================================
*/

class idEditor {
public:
	idEditor(
		const idKitDevice &device, editSettings_t settings, bool isVerbose );

	// What an area can show. The numbers are in the text of a layout
	enum content_t : int {
		CAMERA,
		TOP,
		FRONT,
		SIDE,
		OUTLINER,
		INSPECTOR,
		NUM_CONTENTS
	};

	// Start the engine, then open a map. An empty one asks the user for it
	void Start( std::string map );
	void Open( std::string map );

	void Describe( idKit &ui );

	// Something that takes long waits until the picture tells of it
	bool HasWork() const { return static_cast<bool>( work ); }
	void DoWork();

	// Draw the viewports whose picture is another one now
	struct picture_t {
		kitImage_t          image;
		const idKitPicture *picture;
	};
	void DrawViewports(
		const idKit &ui, const std::function<void( picture_t )> &setImage );

	// time passes for the user, not only for events
	bool IsMoving() const;

	const kitTheme_t &Theme() const {
		return isLight ? KitTheme_Light() : KitTheme_Dark();
	}
	bool WantsToQuit() const { return quit; }

	idEditorLevel &Level() { return *level; }
	idEditorViewport *Viewport( editorViewKind_t kind );
	const idEditorSelection &Selection() const { return selection; }
	const std::string &Status() const { return status; }
	bool HasFailed() const { return hasFailed; }

	void SetAreas( idKitAreas newAreas ) { areas = std::move( newAreas ); }
	void ResetAreas();
	void SetTheme( bool light ) { isLight = light; }

private:
	const idKitDevice         &device;
	const idEditOperationTable table = EditOperations_All();
	idHostEngine               engine;
	idEditSession              session;

	// from the start of the engine on
	std::unique_ptr<idEditorDrawing> drawing;
	std::unique_ptr<idEditorOverlay> overlay;
	std::unique_ptr<idEditorLevel>   level;

	idKitAreas                                     areas;
	std::map<idKitAreas::area_t, idEditorViewport> viewports;
	editorGrid_t                                   grid;

	idEditorSelection selection;
	idEditorOutliner  outliner;
	idEditorInspector inspector;

	// a rectangle that the user draws in a viewport, pixels of it
	struct box_t {
		idKitAreas::area_t area = -1;
		kitVec_t           from;
		kitVec_t           to;
	};
	box_t    box;
	kitVec_t lastClick;

	// Until all widgets have heard of the event that asked for it: a field
	// that loses the keyboard still has something to say
	std::vector<std::function<void()>> soon;

	std::string           status;
	bool                  hasFailed = false; // status is an error
	std::string           workText;
	std::function<void()> work;
	bool                  isWorkShown = false;

	// the list of maps, when it is there instead of the areas
	bool                     isChoosing = false;
	std::vector<std::string> maps;
	std::vector<std::string> foundMaps;
	std::string              search;

	bool   isLight = false;
	bool   isAnimated = false;
	bool   hasMarks = true; // of entities without a model
	double startTime = 0.0;
	int    milliseconds = 0;
	bool   quit = false;

	void Later( std::string text, std::function<void()> function );
	void Say( std::string text ) {
		status = std::move( text );
		hasFailed = false;
	}
	void Fail( const editError_t &error );

	// One step of the history. True if it was done
	bool Do( const std::string &step, const std::vector<editCall_t> &calls );
	void Undo( bool isRedo );
	void Save();
	void Select( std::vector<editorItem_t> items );
	void LookAtSelection();
	editResult_t<void> StartEngine();
	void FindMaps();
	void ChooseMap();

	void DescribeMenus( idKit &ui );
	void DescribeKeys( idKit &ui );
	void DescribeMaps( idKit &ui );
	void DescribeArea( idKit &ui, idKitAreas::area_t area, idKitItem &item );
	void DescribeViewport( idKit &ui, idKitAreas::area_t area );
	void DescribeOutliner( idKit &ui );
	void DescribeInspector( idKit &ui );
	void Point( idKit &ui, idKitAreas::area_t area, const kitSignal_t &signal );
	void DescribeBox( idKit &ui, const kitRect_t &rect ) const;
	void DescribeStatus( idKit &ui );
	void DescribeMessage( idKit &ui, std::string_view text );
};

// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>

#include "../edit/EditRecovery.h"
#include "../edit/Operations.h"
#include "../host/HostEngine.h"
#include "EditorAssets.h"
#include "EditorCarry.h"
#include "EditorInspector.h"
#include "EditorJobs.h"
#include "EditorLevel.h"
#include "EditorOutliner.h"
#include "EditorProblems.h"
#include "EditorTool.h"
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
		PROBLEMS,
		HISTORY,
		ASSETS,
		NUM_CONTENTS
	};

	// Start the engine, then open a map. An empty one asks the user for it
	void Start( std::string map );
	void Open( std::string map );

	void Describe( idKit &ui );

	// Something that takes long waits until the picture tells of it
	bool HasWork() const { return static_cast<bool>( work ); }
	void DoWork();

	// What has to be done now and then, by the time. True if it has made
	// something new to see
	bool Rest( double now );
	double NextRest() const; // when it wants to be called
	bool HasJob() const { return jobs.IsRunning(); }

	// Draw the viewports whose picture is another one now
	struct picture_t {
		kitImage_t          image;
		const idKitPicture *picture;
	};
	// Do what a drag has asked for since the last time. True if something is
	// to be described again
	bool FollowTool();
	void DrawViewports(
		const idKit &ui, const std::function<void( picture_t )> &setImage );
	// The pictures of the asset browser, unless a view needs the time. True if
	// something is to be described again
	bool WorkOnAssets(
		const idKit &ui, const std::function<void( picture_t )> &setImage );
	bool HasAssetWork() const { return assets && assets->HasWork(); }

	// time passes for the user, not only for events
	bool IsMoving() const;

	const kitTheme_t &Theme() const {
		return isLight ? KitTheme_Light() : KitTheme_Dark();
	}
	// Asks before if something isn't saved
	void Quit();
	bool WantsToQuit() const { return quit; }
	bool HasUnsaved();
	// Copy what isn't saved now, and not when it is time for it. False if it
	// can't
	bool KeepCopy();
	std::string MapPath() const; // of the level that is open, or empty

	idEditorLevel &Level() { return *level; }
	idEditorViewport *Viewport( editorViewKind_t kind );
	const idEditorSelection &Selection() const { return selection; }
	void Select( std::vector<editorItem_t> items ); // before the next frame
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
	std::unique_ptr<idEditorAssets>  assets;

	idKitAreas                                     areas;
	std::map<idKitAreas::area_t, idEditorViewport> viewports;
	editorGrid_t                                   grid;

	std::unique_ptr<idEditRecovery> recovery;

	idEditorSelection selection;
	idEditorOutliner  outliner;
	idEditorInspector inspector;
	idEditorTexture   texture;
	idEditorPatch     patch;
	idEditorProblems  problems;
	idEditorJobs      jobs;

	int                followedSelection = -1;
	idEditorTool       tool;
	idKitAreas::area_t lastArea = -1; // the viewport that was used last
	idKitAreas::area_t pressedArea = -1;
	bool               isDragging = false; // and not only pressed
	bool               isGivenUp = false;  // the rest of a drag means nothing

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

	struct answer_t {
		std::string           label;
		std::function<void()> function;
	};
	struct question_t {
		std::string           title;
		std::string           text;
		std::vector<answer_t> answers;
	};
	std::optional<question_t> question;

	bool   hasUnsaved = false; // to show, see FollowUnsaved
	int    unsavedRevision = -1;
	int    savedSteps = 0;     // the first of the history, when it was saved
	bool   isConflict = false; // somebody else has written the file, and we
	bool   runsAfter = false;  // the game, when the compiler is done
	double nextCopy = 0.0;
	double nextLook = 0.0;
	double nextPoll = 0.0;

	std::string           status;
	bool                  hasFailed = false; // status is an error
	std::string           workText;
	std::function<void()> work;
	bool                  isWorkShown = false;

	// a list to choose from, when it is there instead of the areas
	struct chooser_t {
		std::string                                title;
		std::vector<std::string>                   names;
		std::vector<std::string>                   found;
		std::string                                search;
		std::string                                now;
		std::function<void( const std::string & )> choose;

		void Find();
	};
	std::optional<chooser_t> chooser;
	std::optional<idVec3>    menuPlace; // of the menu in a viewport

	// an asset that the mouse takes from the browser into a view
	std::unique_ptr<idEditorCarry> carry;
	bool                           isCarried = false; // the button is held

	// where everything was before the asset browser took some of the room
	struct behindAssets_t {
		idKitAreas       areas;
		std::vector<int> contents; // of the window with the browser
	};
	std::optional<behindAssets_t> behindAssets;

	bool  isLight = false;
	bool  isAnimated = false;
	bool  isShowingKeys = false;
	bool  hasMarks = true; // of entities without a model
	float scale = 1.0f;    // pixels of a unit of the interface
	int   milliseconds = 0;
	bool  quit = false;

	void Later( std::string text, std::function<void()> function );
	void Say( std::string text ) {
		status = std::move( text );
		hasFailed = false;
	}
	void Fail( const editError_t &error );

	editResult_t<void> StartEngine();
	void ChooseMap();
	void ChooseClass(
		std::string title, std::function<void( const std::string & )> choose );

	editorDo_t StepMaker();
	// One step of the history. The results of the operations if it was done
	std::optional<idJson> Do(
		const std::string &step, const std::vector<editCall_t> &calls );
	void Undo( bool isRedo );
	void GoTo( int step ); // so that it is the last one
	void Save();

	void SelectNew( const idJson &results ); // what they have made
	void SelectMore( const idJson &results );
	void FollowSelection();
	void LookAtSelection();
	void ShowSelection(); // in flat views that don't have it

	void AskForWhole();
	void Delete();
	void Duplicate();
	void Nudge( int right, int up, int deep );
	std::vector<editCall_t> PaintCalls(
		const idEditorSelection &painted, const std::string &material ) const;
	void SetMaterial( const std::string &material );
	void MovePoints( const idVec3 &by );
	void MoveTexture( int right, int up );
	void SelectFaces( bool wantsFaces );
	void AlignToFace( const idEditorViewport &viewport, kitVec_t pixel );
	void DescribeFaceMenu( idKit &ui );
	void DescribeFaceKeys( idKit &ui );
	void MakeRoom();
	float SnapStep( bool isFree = false ) const;
	idVec3 PlaceIn(
		const idEditorViewport &viewport, kitVec_t pixel, float step ) const;
	void AddEntity( const std::string &className );
	void MakeEntity( const std::string &className );
	void GiveToWorld();

	// a step of the history is not finished
	bool IsChanging() const { return tool.IsBusy() || carry; }
	void FollowUnsaved();
	bool LookAtFiles();
	void TakeTheirs();
	void OfferUnsaved();
	void Ask(
		std::string title, std::string text, std::vector<answer_t> answers );
	void DescribeConflict( idKit &ui );
	void DescribeQuestion( idKit &ui );

	bool StartJob(
		const std::string &name, std::vector<std::string> arguments );
	bool FollowJob();
	void Compile( bool andRun );
	void RunGame();
	void CheckLevel();
	void DescribeJob( idKit &ui );
	void DescribeProblems( idKit &ui );

	void DescribeMenus( idKit &ui );
	void DescribeKeys( idKit &ui );
	void DescribeSelectionMenu( idKit &ui );
	void DescribeAddMenu( idKit &ui );
	void DescribeTools( idKit &ui );
	void DescribeHistory( idKit &ui );
	void DescribeToolKeys( idKit &ui );
	void DescribeKeyList( idKit &ui );
	void ShowContent( content_t content );
	std::vector<int> ShownContents() const;
	void ToggleAssets();
	void DescribeAssets( idKit &ui );
	void ShowInAssets();
	void UseAsset( const editorAsset_t &asset );
	idVec3 PlaceOn( const idEditorViewport &viewport, kitVec_t pixel,
		const editorAsset_t &asset, float step ) const;
	std::vector<editCall_t> CallsFor( const editorAsset_t &asset,
		const idEditorViewport &viewport, kitVec_t pixel, float step ) const;
	void Carry( const idKit &ui, const editorAsset_t &asset, bool isFree );
	void FinishCarry();
	bool FollowCarry();
	void DescribeCarried( idKit &ui );
	void DescribeChooser( idKit &ui );
	void DescribeArea( idKit &ui, idKitAreas::area_t area, idKitItem &item );
	void DescribeViewport( idKit &ui, idKitAreas::area_t area );
	void DescribeOutliner( idKit &ui );
	void DescribeInspector( idKit &ui );
	idEditorTool::view_t ToolView( const idEditorViewport &viewport ) const;
	void BeginByKey( idKit &ui, editorTool_t what );
	void FinishTool();
	bool SayToolError();
	// true if the tool wants it
	bool PointTool( idKitAreas::area_t area, const kitSignal_t &signal );
	void Point( idKit &ui, idKitAreas::area_t area, const kitSignal_t &signal );
	void PointMenu( const idEditorViewport &viewport, kitVec_t pixel );
	// whether the tool is for faces there, and what it would select
	bool HasFacesIn( const idEditorViewport &viewport ) const;
	std::vector<editorItem_t> HitsAt(
		const idEditorViewport &viewport, kitVec_t pixel ) const;
	void DescribeBox( idKit &ui, const kitRect_t &rect ) const;
	void DescribeStatus( idKit &ui );
	void DescribeMessage( idKit &ui, std::string_view text );
};

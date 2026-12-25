// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <map>
#include <set>

#include "precompiled.h"

#include "EditAssets.h"
#include "EditGame.h"
#include "EditMapCheck.h"
#include "EditMapCompile.h"
#include "EditMapQuery.h"
#include "EditReferences.h"
#include "MapParms.h"
#include "Operations.h"

/*
==============================================================================

    A map as a whole

==============================================================================
*/

static editResult_t<idJson> MapCreate(
	idEditSession &session, const idEditParms &parms ) {
	return MapPath( parms )
		.and_then( [&]( const std::string &path ) {
			return session.Documents().Create(
				path, idEditMap::New()->Text().Bytes() );
		} )
		.transform( []( const idEditDocument *document ) {
			return idJson::Object( { { "map", document->Name() } } );
		} );
}

/*
================
CountsToJson
================
*/
static idJson CountsToJson( const std::map<std::string, int> &counts ) {
	idJson json = idJson::Object();

	for ( const auto &[name, count] : counts ) {
		json.Set( idJson( name ).GetUTF8(), count );
	}
	return json;
}

/*
================
MapInfo
================
*/
static editResult_t<idJson> MapInfo(
	idEditSession &session, const idEditParms &parms ) {
	return OpenMap( session, parms ).transform( []( const idEditMap *map ) {
		std::map<std::string, int> classes;
		std::map<std::string, int> materials;
		int                        numBrushes = 0;
		int                        numPatches = 0;
		idBounds                   bounds;
		bounds.Clear();

		for ( int i = 0; i < map->NumEntities(); i++ ) {
			classes[std::string( map->ClassName( i ) )]++;

			for ( int j = 0; j < map->NumPrimitives( i ); j++ ) {
				( map->IsPatch( i, j ) ? numPatches : numBrushes )++;
				bounds.AddBounds( EditMap_PrimitiveBounds( *map, i, j ) );

				for ( const std::string &material :
					EditMap_Materials( *map, i, j ) ) {
					materials[material]++;
				}
			}
		}

		return idJson::Object( {
			{ "map", map->Name() },
			{ "version", map->Version() },
			{ "entities", map->NumEntities() },
			{ "brushes", numBrushes },
			{ "patches", numPatches },
			{ "bounds", ToJson( bounds ) },
			{ "classes", CountsToJson( classes ) },
			{ "materials", CountsToJson( materials ) },
		} );
	} );
}

/*
================
FindingToJson
================
*/
static idJson FindingToJson(
	const idEditMap &map, const editFinding_t &finding ) {
	idJson json = idJson::Object( {
		{ "severity", EditFinding_IsError( finding ) ? "error" : "warning" },
		{ "code", finding.code },
		{ "message", finding.message },
	} );

	if ( finding.entity != -1 ) {
		json.Set( "entity", map.Address( finding.entity ) );
		json.Set( "line", finding.line );
	}
	if ( finding.primitive != -1 ) {
		json.Set( "brush", finding.primitive );
	}
	if ( finding.side != -1 ) {
		json.Set( "side", finding.side );
	}
	return json;
}

/*
================
FindMissingAssets

What the engine replaces without an error: a model by a box, an image by
black. One finding for each material, or name in a key
================
*/
static std::vector<editFinding_t> FindMissingAssets( const idEditMap &map,
	const idEditDecls &decls, const idEditAssets &assets ) {
	const editReferences_t uses =
		EditAssets_InFile( map.Name(), map.Text().Bytes() );
	std::vector<editFinding_t> findings;
	std::set<std::string>      known;

	// the owner of a reference is the entity
	const auto add = [&]( int entity, std::string message ) {
		findings.push_back( { .code = "missing-asset",
			.message = std::move( message ),
			.entity = entity,
			.line = map.PlaceOf( entity ).line } );
	};

	for ( const editReference_t &missing : assets.MissingOf( uses ) ) {
		// EditMap_Check tells of these, and brushes are a model by the name of
		// their entity
		const bool isKnown = missing.key == "material"
			|| EditText_Equal( missing.key, "classname" )
			|| ( missing.asset.type == "model"
				&& !map.Find( missing.asset.name ).empty() );

		if ( !isKnown && known.insert( missing.asset.name ).second ) {
			add( missing.owner,
				"there is no " + std::string( missing.asset.type ) + " \""
					+ missing.asset.name + "\", which \"" + missing.key
					+ "\" names" );
		}
	}

	for ( const editReference_t &use : uses.list ) {
		const editDeclPlace_t *material = use.asset.type == "material"
			? decls.FindCanonical( DECL_MATERIAL, use.asset.name )
			: nullptr;
		if ( !material || !known.insert( use.asset.name ).second ) {
			continue;
		}

		std::string names;
		for ( const editReference_t &missing :
			assets.MissingOf( EditAssets_InDecl(
				*material->source->file, *material->decl ) ) ) {
			names +=
				( names.empty() ? "\"" : ", \"" ) + missing.asset.name + "\"";
		}
		if ( !names.empty() ) {
			add( use.owner,
				"the material \"" + use.asset.name
					+ "\" uses files that are not there: " + names );
		}
	}
	return findings;
}

/*
================
MapCheck
================
*/
static editResult_t<idJson> MapCheck(
	idEditSession &session, const idEditParms &parms ) {
	const auto isClass = MakeClassTest( session );
	if ( !isClass ) {
		return std::unexpected( isClass.error() );
	}

	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}
	const idEditAssets assets( session.Documents(), **decls );
	const auto         isMaterial = [&]( const std::string &name ) {
        return assets.Exists(
            assets.Resolve( EditAsset_Make( "material", name ) ) );
	};

	return OpenMap( session, parms ).transform( [&]( const idEditMap *map ) {
		std::vector<editFinding_t> findings =
			EditMap_Check( *map, *isClass, isMaterial );
		std::ranges::move( FindMissingAssets( *map, **decls, assets ),
			std::back_inserter( findings ) );

		const auto numErrors =
			std::ranges::count_if( findings, EditFinding_IsError );

		// what matters first
		std::ranges::stable_partition( findings, EditFinding_IsError );

		idJson list = idJson::Array();
		for ( const editFinding_t &finding : findings ) {
			list.Append( FindingToJson( *map, finding ) );
		}
		return idJson::Object( {
			{ "errors", numErrors },
			{ "warnings", findings.size() - numErrors },
			{ "findings", list },
		} );
	} );
}

/*
==============================================================================

    Compiling

==============================================================================
*/

// the files of a map that the compilers write, and when they were written
using compiledFiles_t =
	std::map<std::filesystem::path, std::filesystem::file_time_type>;

/*
================
FindCompiled
================
*/
static compiledFiles_t FindCompiled( const std::filesystem::path &mapFile ) {
	compiledFiles_t files;
	std::error_code error;

	for ( const auto &entry :
		std::filesystem::directory_iterator( mapFile.parent_path(), error ) ) {
		const std::string extension = entry.path().extension().string();
		const bool isCompiled = extension == ".proc" || extension == ".cm"
			|| extension.starts_with( ".aas" );

		if ( isCompiled && entry.path().stem() == mapFile.stem() ) {
			files.emplace( entry.path(), entry.last_write_time( error ) );
		}
	}
	return files;
}

/*
================
TakeLeak

The .lin file is in the answer, and no file of the project
================
*/
static std::vector<idVec3> TakeLeak( std::filesystem::path mapFile ) {
	const std::filesystem::path file = mapFile.replace_extension( ".lin" );
	std::vector<idVec3>         leak;

	if ( std::ifstream in{ file, std::ios::binary } ) {
		leak = EditCompiler_ReadLeak(
			std::string( std::istreambuf_iterator<char>( in ), {} ) );
	}

	std::error_code error;
	std::filesystem::remove( file, error );
	return leak;
}

/*
================
AddLeak

`leaksTo` and `leak`, the points on the way there
================
*/
static void AddLeak(
	idJson &json, const idEditMap &map, const std::vector<idVec3> &leak ) {
	if ( const int entity = EditCompiler_LeakEnd( map, leak ); entity != -1 ) {
		json.Set( "leaksTo", map.Address( entity ) );
		json.Set( "line", map.PlaceOf( entity ).line );
	}

	idJson points = idJson::Array();
	for ( const idVec3 &point : leak ) {
		points.Append( point );
	}
	json.Set( "leak", std::move( points ) );
}

static idJson ProblemToJson(
	const idEditMap &map, const editCompilerProblem_t &problem ) {
	idJson json = idJson::Object( { { "message", problem.message } } );

	if ( problem.entity != -1 ) {
		json.Set( "entity", map.Address( problem.entity ) );
		json.Set(
			"line", map.PlaceOf( problem.entity, problem.primitive ).line );
	}
	if ( problem.primitive != -1 ) {
		json.Set( "brush", problem.primitive );
	}
	return json;
}

/*
================
CompileFailed

An error of the compiler, with the place in the map
================
*/
static editError_t CompileFailed( const idEditMap &map,
	const idEditCompilerLog &log, editError_t error, idJson problems ) {
	if ( error.code != EDIT_GAME_FAILED ) {
		return error;
	}

	const editCompilerProblem_t place = log.Locate( error.message );
	if ( place.entity != -1 ) {
		error.file = map.Name();
		error.line = map.PlaceOf( place.entity, place.primitive ).line;
		error.details.Set( "entity", map.Address( place.entity ) );
	}
	error.details.Set( "problems", std::move( problems ) );
	return error;
}

/*
================
CompileCommand
================
*/
static editResult_t<std::vector<std::string>> CompileCommand(
	idEditSession &session, const idEditParms &parms,
	const std::string &path ) {
	auto command = EditGame_Command( session, "sktech4-headless" );

	if ( command ) {
		command->emplace_back( "+dmap" );
		if ( parms.GetBool( "noAAS" ) ) {
			command->emplace_back( "noAAS" );
		}
		if ( parms.GetBool( "noFlood" ) ) {
			command->emplace_back( "noFlood" );
		}
		command->insert( command->end(), { path, "+quit" } );
	}
	return command;
}

/*
================
MapCompile

The compilers read files and end with common->Error, so they have a process of
their own. What they write goes into the project, wherever the map is
================
*/
static editResult_t<idJson> MapCompile(
	idEditSession &session, const idEditParms &parms ) {
	const auto project = session.GetProject();
	if ( !project ) {
		return std::unexpected( project.error() );
	}
	const auto opened = OpenMap( session, parms );
	if ( !opened ) {
		return std::unexpected( opened.error() );
	}
	const idEditMap            &map = **opened;
	const std::string           path = map.Name();
	const std::filesystem::path mapFile =
		( *project )->folder / ( *project )->content / path;

	const auto addFile = [&]( const std::filesystem::path &file, bool isNew ) {
		const std::filesystem::path name =
			std::filesystem::path( path ).replace_filename( file.filename() );
		session.AddFile( { name.generic_string(), file, isNew, {} } );
	};

	const compiledFiles_t before = FindCompiled( mapFile );
	if ( session.IsDryRun() ) {
		for ( const char *extension : { ".proc", ".cm" } ) {
			const auto file =
				std::filesystem::path( mapFile ).replace_extension( extension );
			addFile( file, !before.contains( file ) );
		}
		return idJson::Object( { { "map", path } } );
	}
	if ( session.Documents().FindChanged( path ) ) {
		return EditFail( EDIT_NOT_SUPPORTED,
			"the map has changes that are not saved, and the compiler reads "
			"the file",
			path );
	}

	const auto command = CompileCommand( session, parms, path );
	if ( !command ) {
		return std::unexpected( command.error() );
	}

	idEditCompilerLog log( map );
	const auto        start = std::chrono::steady_clock::now();
	const auto        run =
		EditGame_Run( session, *command, parms.GetNumber( "timeout" ),
			[&]( std::string_view line ) { return log.Read( line ); } );
	const std::chrono::duration<double> time =
		std::chrono::steady_clock::now() - start;

	const std::vector<idVec3> leak = TakeLeak( mapFile );
	idJson                    problems = idJson::Array();
	for ( const editCompilerProblem_t &problem : log.Problems() ) {
		problems.Append( ProblemToJson( map, problem ) );
	}

	if ( !run ) {
		return std::unexpected(
			CompileFailed( map, log, run.error(), std::move( problems ) ) );
	}

	if ( log.HasLeaked() ) {
		editError_t error = { .code = EDIT_MAP_LEAKS,
			.message = "the map leaks, so nothing was compiled",
			.file = path,
			.hint = "`leak` in `details` is a way from the outside to an "
					"entity, the hole is on it",
			.details = idJson::Object() };

		AddLeak( error.details, map, leak );
		if ( const idJson *line = error.details.Find( "line" ) ) {
			error.line = (int)line->GetNumber();
		}
		error.details.Set( "problems", std::move( problems ) );
		return std::unexpected( error );
	}

	if ( log.HasLeakedForAAS() ) {
		idJson problem = ProblemToJson( map,
			{ "monsters can get out of the map, so a file for them is "
			  "missing" } );
		AddLeak( problem, map, leak );
		problems.Append( std::move( problem ) );
	}

	const compiledFiles_t after = FindCompiled( mapFile );
	for ( const auto &[file, written] : after ) {
		const auto old = before.find( file );
		if ( old == before.end() || old->second != written ) {
			addFile( file, old == before.end() );
		}
	}

	return idJson::Object( {
		{ "map", path },
		{ "seconds", std::round( time.count() * 100 ) / 100 },
		{ "problems", std::move( problems ) },
	} );
}

/*
================
Map_AddOperations
================
*/
void Map_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "map.create",
		.help = "Make a map with nothing in it but the world, the entity #0.",
		.parms = { MapParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = MapCreate,
	} );

	table.Add( {
		.name = "map.info",
		.help = "Count what is in a map: entities by class, brushes and "
				"patches, those that use a material. `bounds` is where they "
				"are.",
		.parms = { MapParm() },
		.needs = EDIT_NEEDS_FILES,
		.function = MapInfo,
	} );

	table.Add( {
		.name = "map.check",
		.help = "Look for mistakes in a map. An error is what the compiler or "
				"the game can't cope with, a warning can be meant so: a key "
				"that names a missing entity is one, and maps that shipped "
				"have dozens. Finding some is no failure. Leaks are "
				"for the compiler to find.",
		.parms = { MapParm() },
		.needs = EDIT_NEEDS_FILES,
		.function = MapCheck,
	} );

	table.Add( {
		.name = "map.compile",
		.help = "Compile a map for the game: the surfaces and shadows of the "
				"level (.proc), what things collide with (.cm, unless the one "
				"that is there fits), and where monsters can walk (.aas*). "
				"All of it goes into the project, for a map of the game as "
				"well. A leak is the error `map-leaks`, with the way through "
				"the hole. A dry run doesn't know the files for monsters.",
		.parms = {
			MapParm(),
			{ .name = "noAAS",
				.help = "nothing for monsters",
				.type = EDIT_BOOL,
				.defaultValue = false },
			{ .name = "noFlood",
				.help = "compile it with a leak, and with all that is "
						"outside",
				.type = EDIT_BOOL,
				.defaultValue = false },
			{ .name = "timeout",
				.help = "give up after so many seconds, 0 is never",
				.type = EDIT_NUMBER,
				.defaultValue = 0 },
		},
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.writesFiles = true,
		.function = MapCompile,
	} );
}

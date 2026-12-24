#pragma once

#include <memory>
#include <string>
#include <vector>

class idEditMap;

// a map from text that is known to be fine
std::unique_ptr<idEditMap> MakeMap( std::string bytes );

// Hold a document against what idMapFile, which the game and the compilers
// use, reads from the same bytes: entities, keys, planes, points
void CheckSameAsMapFile( const idEditMap &map );

// Hold it against a document that reads the same bytes from the start. What
// parses only a part of the text again has to end up with the same
void CheckSameAsFresh( const idEditMap &map );

// a file of tests/data/base
std::string ReadTestData( const char *name );

// the maps of the demo, none without SKTECH4_DATA
std::vector<std::string> ReadDemoMaps();

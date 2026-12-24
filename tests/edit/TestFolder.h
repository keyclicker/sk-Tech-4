// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// a folder that goes away with the test
class idTestFolder {
public:
	explicit idTestFolder( const char *name )
		: path( std::filesystem::temp_directory_path()
			  / ( std::string( "sktech4-edit-" ) + name ) ) {
		std::filesystem::remove_all( path );
		std::filesystem::create_directories( path );
	}
	~idTestFolder() { std::filesystem::remove_all( path ); }

	idTestFolder( const idTestFolder & ) = delete;
	idTestFolder &operator=( const idTestFolder & ) = delete;

	void Write( const std::filesystem::path &name, const char *text ) const {
		std::filesystem::create_directories( ( path / name ).parent_path() );
		std::ofstream( path / name ) << text;
	}

	// empty if there is no such file
	std::string Read( const std::filesystem::path &name ) const {
		std::ifstream file( path / name, std::ios::binary );
		return { std::istreambuf_iterator<char>( file ), {} };
	}

	std::string File( const char *name ) const {
		return ( path / name ).string();
	}
	int NumFiles() const {
		return static_cast<int>(
			std::distance( std::filesystem::directory_iterator( path ), {} ) );
	}

	const std::filesystem::path path;
};

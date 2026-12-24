/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#pragma once

#include <memory>

/*
==============================================================

  File Streams.

==============================================================
*/

// mode parm for Seek
enum fsOrigin_t {
	FS_SEEK_CUR,
	FS_SEEK_END,
	FS_SEEK_SET
};

class idFileSystemLocal;
class idZipStream;

// A stream of bytes. All values are little endian in the file. Returned
// counts are bytes, a value that the file does not have any more reads as 0.
class idFile {
public:
	virtual ~idFile() = default;
	// Get the name of the file.
	virtual const char *GetName();
	// Get the full file path.
	virtual const char *GetFullPath();
	// Read data from the file to the buffer.
	virtual int Read( void *buffer, int len );
	// Write data from the buffer to the file.
	virtual int Write( const void *buffer, int len );
	// Returns the length of the file.
	virtual int Length();
	// Return a time value for reload operations.
	virtual ID_TIME_T Timestamp();
	// Returns offset in file.
	virtual int Tell();
	// Forces flush on files being writting to.
	virtual void ForceFlush();
	// Causes any buffered data to be written to the file.
	virtual void Flush();
	// Seek on a file. From the end, the offset counts backwards.
	virtual int Seek( long offset, fsOrigin_t origin );
	// Go back to the beginning of the file.
	virtual void Rewind();
	// Like fprintf.
	virtual int Printf( const char *fmt, ... )
		id_attribute( ( format( printf, 2, 3 ) ) );
	// Like fprintf but with argument pointer
	virtual int VPrintf( const char *fmt, va_list arg );
	// Write a string with high precision floating point numbers to the file.
	virtual int WriteFloatString( const char *fmt, ... )
		id_attribute( ( format( printf, 2, 3 ) ) );

	// Endian portable alternatives to Read(...)
	virtual int ReadInt( int &value );
	virtual int ReadUnsignedInt( unsigned int &value );
	virtual int ReadShort( short &value );
	virtual int ReadUnsignedShort( unsigned short &value );
	virtual int ReadChar( char &value );
	virtual int ReadUnsignedChar( unsigned char &value );
	virtual int ReadFloat( float &value );
	virtual int ReadBool( bool &value );
	virtual int ReadString( idStr &string );
	virtual int ReadVec2( idVec2 &vec );
	virtual int ReadVec3( idVec3 &vec );
	virtual int ReadVec4( idVec4 &vec );
	virtual int ReadVec6( idVec6 &vec );
	virtual int ReadMat3( idMat3 &mat );

	// Endian portable alternatives to Write(...)
	virtual int WriteInt( const int value );
	virtual int WriteUnsignedInt( const unsigned int value );
	virtual int WriteShort( const short value );
	virtual int WriteUnsignedShort( unsigned short value );
	virtual int WriteChar( const char value );
	virtual int WriteUnsignedChar( const unsigned char value );
	virtual int WriteFloat( const float value );
	virtual int WriteBool( const bool value );
	virtual int WriteString( const char *string );
	virtual int WriteVec2( const idVec2 &vec );
	virtual int WriteVec3( const idVec3 &vec );
	virtual int WriteVec4( const idVec4 &vec );
	virtual int WriteVec6( const idVec6 &vec );
	virtual int WriteMat3( const idMat3 &mat );
};

// A file in memory: one that grows, or a buffer of the caller.
class idFile_Memory : public idFile {
	friend class idFileSystemLocal;

public:
	// file for writing without name
	idFile_Memory();

	// file for writing
	idFile_Memory( const char *name );

	// file for writing
	idFile_Memory( const char *name, char *data, int length );

	// file for reading
	idFile_Memory( const char *name, const char *data, int length );
	~idFile_Memory() override;

	const char *GetName() override { return name.c_str(); }
	const char *GetFullPath() override { return name.c_str(); }
	int Read( void *buffer, int len ) override;
	int Write( const void *buffer, int len ) override;
	int Length() override;
	ID_TIME_T Timestamp() override;
	int Tell() override;
	void ForceFlush() override;
	void Flush() override;
	int Seek( long offset, fsOrigin_t origin ) override;

	// changes memory file to read only
	virtual void MakeReadOnly();
	// clear the file
	virtual void Clear( bool freeMemory = true );
	// set data for reading
	void SetData( const char *data, int length );
	// returns const pointer to the memory buffer
	const char *GetDataPtr() const { return filePtr; }
	// set the file granularity
	void SetGranularity( int g ) {
		assert( g > 0 );
		granularity = g;
	}

private:
	idStr name;        // name of the file
	int   mode;        // open mode
	int   maxSize;     // maximum size of file
	int   fileSize;    // size of the file
	int   allocated;   // allocated size
	int   granularity; // file granularity
	char *filePtr;     // buffer holding the file data
	char *curPtr;      // current read/write pointer
};

// A network message as a file.
class idFile_BitMsg : public idFile {
	friend class idFileSystemLocal;

public:
	idFile_BitMsg( idBitMsg &msg );
	idFile_BitMsg( const idBitMsg &msg );
	~idFile_BitMsg() override;

	const char *GetName() override { return name.c_str(); }
	const char *GetFullPath() override { return name.c_str(); }
	int Read( void *buffer, int len ) override;
	int Write( const void *buffer, int len ) override;
	int Length() override;
	ID_TIME_T Timestamp() override;
	int Tell() override;
	void ForceFlush() override;
	void Flush() override;
	int Seek( long offset, fsOrigin_t origin ) override;

private:
	idStr     name; // name of the file
	int       mode; // open mode
	idBitMsg *msg;
};

// A file on disk.
class idFile_Permanent : public idFile {
	friend class idFileSystemLocal;

public:
	idFile_Permanent();
	~idFile_Permanent() override;

	const char *GetName() override { return name.c_str(); }
	const char *GetFullPath() override { return fullPath.c_str(); }
	int Read( void *buffer, int len ) override;
	int Write( const void *buffer, int len ) override;
	int Length() override;
	ID_TIME_T Timestamp() override;
	int Tell() override;
	void ForceFlush() override;
	void Flush() override;
	int Seek( long offset, fsOrigin_t origin ) override;

	// returns file pointer
	FILE *GetFilePtr() { return o; }

private:
	idStr name;       // relative path of the file - relative path
	idStr fullPath;   // full file path - OS path
	int   mode;       // open mode
	int   fileSize;   // size of the file
	FILE *o;          // file handle
	bool  handleSync; // true if written data is immediately flushed
};

// A file in a pk4, it is unpacked while it is read. Going back means
// unpacking it again from the start.
class idFile_InZip : public idFile {
public:
	idFile_InZip( const char *name, const char *fullPath, int fileSize,
		std::unique_ptr<idZipStream> stream );
	~idFile_InZip() override;

	const char *GetName() override { return name.c_str(); }
	const char *GetFullPath() override { return fullPath.c_str(); }
	int Read( void *buffer, int len ) override;
	int Write( const void *buffer, int len ) override;
	int Length() override;
	ID_TIME_T Timestamp() override;
	int Tell() override;
	void ForceFlush() override;
	void Flush() override;
	int Seek( long offset, fsOrigin_t origin ) override;

private:
	idStr name;     // name of the file in the pak
	idStr fullPath; // full file path including pak file name
	int   fileSize; // size of the file

	std::unique_ptr<idZipStream> stream;
};

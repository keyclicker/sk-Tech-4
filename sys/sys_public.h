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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#pragma once

/*
==============================================================================

    The platform: everything the engine asks of the system it runs on.

    A port implements the Sys_ functions, idPort and idAudioHardware
    (sound/snd_local.h), the window functions (renderer/tr_local.h) and
    main. What Linux and the web do:

    sys/posix   signals, threads, sockets, files and the terminal
    sys/linux   main, paths, processes and call stacks
    sys/web     the same for a page, which has no threads and no network
    sys/sdl     window, input, clipboard and sound, for both of them
    sys/null    nothing at all, for the dedicated server and for tests

    main calls common->Init once and then common->Frame for ever. Besides
    that, something has to call common->Async every 16 msec: a thread, or
    the main loop where the platform has none (SYS_CAN_WAIT).

    Text is Latin-1 and the platform translates it. Paths are what the
    system uses, and '/' has to work in them. Unless it says otherwise, a
    function is called by the main thread only, and a returned string is
    valid until the next call.

    idSys hands some of this to the game modules.

==============================================================================
*/

// Linux, and the web, whose C library is musl
#if defined( __linux__ ) || defined( __EMSCRIPTEN__ )

#include <alloca.h>
#include <stdint.h>

#if defined( __x86_64__ )
#define BUILD_STRING "linux-x86_64"
#elif defined( __aarch64__ )
#define BUILD_STRING "linux-aarch64"
#elif defined( __wasm32__ )
#define BUILD_STRING "web-wasm32"
#else
#error unsupported CPU
#endif

// larger blocks go on the heap, see Mem_MallocA
#define ID_MAX_ALLOCA_SIZE ( 1 << 20 )

#define _alloca alloca
#define _alloca16( x ) \
	( (void *)( ( ( (uintptr_t)alloca( ( x ) + 15 ) ) + 15 ) & ~15 ) )

#define ALIGN16( x ) alignas( 16 ) x
#define PACKED       __attribute__( ( packed ) )

// For a class that looks at the memory of another type: the first three
// numbers of an idVec4 as an idVec3. The compiler must not take it for
// granted that writes through one don't change the other
#define ID_MAY_ALIAS __attribute__( ( may_alias ) )

#define PATHSEPERATOR_STR  "/"
#define PATHSEPERATOR_CHAR '/'

#define ID_INLINE inline

#define THREAD_RETURN_TYPE void *

#endif

// the game modules are built with hidden visibility, this marks what the engine
// looks up
#ifdef GAME_DLL
#define ID_GAME_API __attribute__( ( visibility( "default" ) ) )
#else
#define ID_GAME_API
#endif

#define id_attribute( x ) __attribute__( x )

enum cpuid_t {
	CPUID_NONE = 0x00000,
	CPUID_UNSUPPORTED = 0x00001, // unsupported (386/486)
	CPUID_GENERIC = 0x00002,     // unrecognized processor
	CPUID_INTEL = 0x00004,       // Intel
	CPUID_AMD = 0x00008,         // AMD
	CPUID_MMX = 0x00010,         // Multi Media Extensions
	CPUID_3DNOW = 0x00020,       // 3DNow!
	CPUID_SSE = 0x00040,         // Streaming SIMD Extensions
	CPUID_SSE2 = 0x00080,        // Streaming SIMD Extensions 2

	// Streaming SIMD Extentions 3 aka Prescott's New Instructions
	CPUID_SSE3 = 0x00100,
	CPUID_ALTIVEC = 0x00200, // AltiVec
	CPUID_HTT = 0x01000,     // Hyper-Threading Technology

	// Conditional Move (CMOV) and fast floating point comparison (FCOMI)
	// instructions
	CPUID_CMOV = 0x02000,

	// Flush-To-Zero mode (denormal results are flushed to zero)
	CPUID_FTZ = 0x04000,

	// Denormals-Are-Zero mode (denormal source operands are set to zero)
	CPUID_DAZ = 0x08000
};

enum joystickAxis_t {
	AXIS_SIDE,
	AXIS_FORWARD,
	AXIS_UP,
	AXIS_ROLL,
	AXIS_YAW,
	AXIS_PITCH,
	MAX_JOYSTICK_AXIS
};

enum sysEventType_t {
	SE_NONE,  // evTime is still valid
	SE_KEY,   // evValue is a key code, evValue2 is the down flag
	SE_CHAR,  // evValue is a Latin-1 character
	SE_MOUSE, // evValue and evValue2 are reletive signed x / y moves

	// evValue is an axis number and evValue2 is the current state (-127 to 127)
	SE_JOYSTICK_AXIS,

	SE_CONSOLE // evPtr is a char*, from typing something at a non-game console
};

enum sys_mEvents {
	M_ACTION1,
	M_ACTION2,
	M_ACTION3,
	M_ACTION4,
	M_ACTION5,
	M_ACTION6,
	M_ACTION7,
	M_ACTION8,
	M_DELTAX,
	M_DELTAY,
	M_DELTAZ
};

struct sysEvent_t {
	sysEventType_t evType;
	int            evValue;
	int            evValue2;
	int   evPtrLength; // bytes of data pointed to by evPtr, for journaling
	void *evPtr;       // this must be manually freed if not NULL
};

using address_t = void *;

// for Sys_ListFiles
template<class type>
class idList;

/*
==============================================================

    The process

==============================================================
*/

// Leave the process, Sys_Error with a message. Nothing is shut down here.
[[noreturn]] void Sys_Error( const char *error, ... );
[[noreturn]] void Sys_Quit();

// know early if we are performing a fatal error shutdown so the error message
// doesn't get lost
void Sys_SetFatalError( const char *error );

// Print to the terminal or its like. Any thread may do it.
void Sys_Printf( const char *msg, ... )
	id_attribute( ( format( printf, 1, 2 ) ) );
void Sys_DebugPrintf( const char *fmt, ... )
	id_attribute( ( format( printf, 1, 2 ) ) );
void Sys_DebugVPrintf( const char *fmt, va_list arg );

// for crash and leak reports, empty where the C library has no backtrace
void Sys_GetCallStack( address_t *callStack, const int callStackSize );
const char *Sys_GetCallStackStr(
	const address_t *callStack, const int callStackSize );
const char *Sys_GetCallStackCurStr( int depth );

// DLL loading, the path should be a fully qualified OS path to the DLL file to
// be loaded
uintptr_t Sys_DLL_Load( const char *dllName );
void *Sys_DLL_GetProcAddress( uintptr_t dllHandle, const char *procName );
void Sys_DLL_Unload( uintptr_t dllHandle );

/*
==============================================================

    Time and the machine

==============================================================
*/

// false where the caller's thread belongs to the browser: time only passes
// between frames, so Sys_Sleep, Sys_WaitForEvent and loops on the clock are
// bugs
#ifdef __EMSCRIPTEN__
constexpr bool SYS_CAN_WAIT = false;
#else
constexpr bool SYS_CAN_WAIT = true;
#endif

// gives the CPU to others for that long
void Sys_Sleep( int msec );

// Of a clock that never jumps, from any thread. Only for profiling: any game
// related timing information should come from event timestamps.
int Sys_Milliseconds();

// for accurate performance testing
double Sys_GetClockTicks();
double Sys_ClockTicksPerSecond();

// returns a selection of the CPUID_* flags
cpuid_t Sys_GetProcessorId();
const char *Sys_GetProcessorString();

// in megabytes, the presets of com_machineSpec depend on them
int Sys_GetSystemRam();
int Sys_GetVideoRam();

/*
==============================================================

    Files

==============================================================
*/

// creates one directory, it may exist
void Sys_Mkdir( const char *path );

// The names in a directory. The extension has a dot, "/" lists directories
// and "" files with any. Returns how many, -1 if there is no such directory.
int Sys_ListFiles(
	const char *directory, const char *extension, idList<class idStr> &list );

ID_TIME_T Sys_FileTimeStamp( FILE *fp );
const char *Sys_TimeStampToStr( ID_TIME_T timeStamp );

// in megabytes, what a user may still write there
int Sys_GetDriveFreeSpace( const char *path );

// what fs_basepath and fs_savepath are if nobody sets them
const char *Sys_DefaultBasePath();
const char *Sys_DefaultSavePath();
const char *Sys_EXEPath();

/*
==============================================================

    Input

==============================================================
*/

// Queues what happened since the last call, and lines typed in the terminal.
// The queue feeds the console, the menus and the binds.
void Sys_GenerateEvents();
sysEvent_t Sys_GetEvent();
void Sys_ClearEvents();

// input is tied to windows, so it needs to be started up and shut down whenever
// the main window is recreated
void Sys_InitInput();
void Sys_ShutdownInput();

unsigned char Sys_GetConsoleKey( bool shifted );
// map a scancode key to a char
unsigned char Sys_MapCharForKey( int key );

// The same for the player's usercmd, which counts presses instead of reading
// events. Poll returns how many there are, Return the n-th, End forgets them.
// The mouse is polled first. With com_asyncInput the async thread does it.
int Sys_PollKeyboardInputEvents();
int Sys_ReturnKeyboardInputEvent( const int n, int &ch, bool &state );
void Sys_EndKeyboardInputEvents();

int Sys_PollMouseInputEvents();
int Sys_ReturnMouseInputEvent( const int n, int &action, int &value );
void Sys_EndMouseInputEvents();

// when the console is down, or the game is about to perform a lengthy
// operation like map loading, the system can release the mouse cursor
// when in windowed mode
void Sys_GrabMouseCursor( bool grabIt );

// Where the cursor of the system is in the window, from 0 to 1, down to the
// lower right corner. False if it is somewhere else, or captured
bool Sys_GetMousePosition( float &x, float &y );

// The caller frees what it gets with Mem_Free, NULL if there is no text
char *Sys_GetClipboardData();
void Sys_SetClipboardData( const char *string );

/*
==============================================================

    Networking

==============================================================
*/

enum netadrtype_t {
	NA_BAD, // an address lookup failed
	NA_LOOPBACK,
	NA_BROADCAST,
	NA_IP
};

struct netadr_t {
	netadrtype_t   type;
	unsigned char  ip[4];
	unsigned short port;
};

#define PORT_ANY -1

// A UDP socket. Sending never waits for the network, and an error is only
// printed: the protocol expects packets to get lost.
class idPort {
public:
	idPort(); // this just zeros netSocket and port
	~idPort();

	idPort( const idPort & ) = delete;
	idPort &operator=( const idPort & ) = delete;

	// if the InitForPort fails, the idPort.port field will remain 0
	bool InitForPort( int portNumber );
	int GetPort() const { return bound_to.port; }
	netadr_t GetAdr() const { return bound_to; }
	void Close();

	// false if none is there, or none came within timeout milliseconds
	bool GetPacket( netadr_t &from, void *data, int &size, int maxSize );
	bool GetPacketBlocking(
		netadr_t &from, void *data, int &size, int maxSize, int timeout );
	void SendPacket( const netadr_t to, const void *data, int size );

private:
	netadr_t bound_to;  // interface and port
	int      netSocket; // OS specific socket
};

// Takes host or host:port, false leaves a bad address.
// can also do DNS resolve if you ask for it.
// NOTE: DNS resolve is a slow/blocking call, think before you use
// ( could be exploited for server DoS )
bool Sys_StringToNetAdr( const char *s, netadr_t *a, bool doDNSResolve );
const char *Sys_NetAdrToString( const netadr_t a );
bool Sys_IsLANAddress( const netadr_t a );
bool Sys_CompareNetAdrBase( const netadr_t a, const netadr_t b );

// finds the networks that Sys_IsLANAddress goes by
void Sys_InitNetworking();

/*
==============================================================

    Multi-threading

==============================================================
*/

using xthread_t = THREAD_RETURN_TYPE ( * )( void * );

struct xthreadInfo {
	const char *name;
	intptr_t    threadHandle; // 0 if there is none
};

// The thread runs until its function returns, or the process ends
void Sys_CreateThread(
	xthread_t function, void *parms, xthreadInfo &info, const char *name );

// Locks, the caller must not have the same one already. Zero is for
// everybody, the sound decoder has One.
const int MAX_CRITICAL_SECTIONS = 4;

enum {
	CRITICAL_SECTION_ZERO = 0,
	CRITICAL_SECTION_ONE,
	CRITICAL_SECTION_TWO,
	CRITICAL_SECTION_THREE
};

void Sys_EnterCriticalSection( int index = CRITICAL_SECTION_ZERO );
void Sys_LeaveCriticalSection( int index = CRITICAL_SECTION_ZERO );

const int MAX_TRIGGER_EVENTS = 4;

enum {
	TRIGGER_EVENT_ZERO = 0,
	TRIGGER_EVENT_ONE,
	TRIGGER_EVENT_TWO,
	TRIGGER_EVENT_THREE
};

// An event stays raised until somebody waited for it. One thread may wait.
void Sys_WaitForEvent( int index = TRIGGER_EVENT_ZERO );
void Sys_TriggerEvent( int index = TRIGGER_EVENT_ZERO );

/*
==============================================================

    idSys

    What the game modules and idlib get of the system: they can't link with
    the Sys_ functions, which the engine calls itself.

==============================================================
*/

class idSys {
public:
	virtual void DebugPrintf( const char *fmt, ... )
		id_attribute( ( format( printf, 2, 3 ) ) ) = 0;
	virtual void DebugVPrintf( const char *fmt, va_list arg ) = 0;

	virtual double GetClockTicks() = 0;
	virtual double ClockTicksPerSecond() = 0;
	virtual cpuid_t GetProcessorId() = 0;
	virtual const char *GetProcessorString() = 0;
	virtual const char *FPU_GetState() = 0;
	virtual bool FPU_StackIsEmpty() = 0;
	virtual void FPU_SetFTZ( bool enable ) = 0;
	virtual void FPU_SetDAZ( bool enable ) = 0;

	virtual void FPU_EnableExceptions( int exceptions ) = 0;

	virtual bool LockMemory( void *ptr, int bytes ) = 0;
	virtual bool UnlockMemory( void *ptr, int bytes ) = 0;

	virtual void GetCallStack(
		address_t *callStack, const int callStackSize ) = 0;
	virtual const char *GetCallStackStr(
		const address_t *callStack, const int callStackSize ) = 0;
	virtual const char *GetCallStackCurStr( int depth ) = 0;
	virtual void ShutdownSymbols() = 0;

	virtual uintptr_t DLL_Load( const char *dllName ) = 0;
	virtual void *DLL_GetProcAddress(
		uintptr_t dllHandle, const char *procName ) = 0;
	virtual void DLL_Unload( uintptr_t dllHandle ) = 0;
	virtual void DLL_GetFileName(
		const char *baseName, char *dllName, int maxLength ) = 0;

	virtual sysEvent_t GenerateMouseButtonEvent( int button, bool down ) = 0;
	virtual sysEvent_t GenerateMouseMoveEvent( int deltax, int deltay ) = 0;
	virtual bool GetMousePosition( float &x, float &y ) = 0;

	virtual void OpenURL( const char *url, bool quit ) = 0;
	virtual void StartProcess( const char *exePath, bool quit ) = 0;
};

extern idSys *sys;

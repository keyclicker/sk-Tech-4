#include "../../idlib/precompiled.h"

#include "Golden.h"

/*
==============================================================================

    Packets that no engine sends

    Anybody can send to the port of a server or a client. A remote host of
    our own says hello as it should, and then sends nonsense. The engine has
    to survive it, the sanitizers of linux-asan look for the damage.

==============================================================================
*/

/*
================
idRemoteHost

The other end of a connection, on a port of this machine
================
*/
class idRemoteHost {
public:
	explicit idRemoteHost( int enginePort );

	// begin a packet outside of a connection
	idBitMsg &Begin( const char *command );

	// send what was written since Begin(), or what a test wrote on its own
	void Send();
	void SendTo( const netadr_t &to );

	// run the engine until it sends this command
	bool WaitFor( const char *command );

	// take what the engine sent through the connection, that acknowledges
	// what was sent to it
	void ReceiveInChannel();

	// append noise to the packet
	void WriteNoise( int maxBytes );

	netadr_t Address() const;

	idPort       port;
	netadr_t     engine;
	idBitMsg     out;
	idBitMsg     in;
	idMsgChannel channel;
	idRandom     random;

private:
	byte outBuffer[MAX_MESSAGE_SIZE];
	byte inBuffer[MAX_MESSAGE_SIZE];
};

idRemoteHost::idRemoteHost( int enginePort ) : engine(), random( 1 ) {
	engine.type = NA_LOOPBACK;
	engine.ip[0] = 127;
	engine.ip[3] = 1;
	engine.port = enginePort;

	CHECK( port.InitForPort( PORT_ANY ) );
}

idBitMsg &idRemoteHost::Begin( const char *command ) {
	out.Init( outBuffer, sizeof( outBuffer ) );
	out.BeginWriting();
	out.WriteShort( CONNECTIONLESS_MESSAGE_ID );
	out.WriteString( command );
	return out;
}

void idRemoteHost::Send() {
	SendTo( engine );
}

void idRemoteHost::SendTo( const netadr_t &to ) {
	port.SendPacket( to, out.GetData(), out.GetSize() );
}

bool idRemoteHost::WaitFor( const char *command ) {
	for ( int i = 0; i < 100; i++ ) {
		int size;

		while ( port.GetPacket( engine, inBuffer, size, sizeof( inBuffer ) ) ) {
			char text[MAX_STRING_CHARS];

			in.Init( inBuffer, sizeof( inBuffer ) );
			in.SetSize( size );
			in.BeginReading();
			if ( in.ReadShort() != CONNECTIONLESS_MESSAGE_ID ) {
				continue;
			}
			in.ReadString( text, sizeof( text ) );
			if ( !idStr::Icmp( text, command ) ) {
				return true;
			}
		}
		idGolden::Frames( 1 );
	}
	return false;
}

void idRemoteHost::ReceiveInChannel() {
	int size;

	while ( port.GetPacket( engine, inBuffer, size, sizeof( inBuffer ) ) ) {
		int sequence;

		in.Init( inBuffer, sizeof( inBuffer ) );
		in.SetSize( size );
		in.BeginReading();
		if ( in.ReadShort() != CONNECTIONLESS_MESSAGE_ID ) {
			channel.Process( engine, 0, in, sequence );
		}
	}
}

void idRemoteHost::WriteNoise( int maxBytes ) {
	for ( int i = random.RandomInt( maxBytes ); i > 0; i-- ) {
		// zeros and -1 are the interesting values
		const int kind = random.RandomInt( 4 );
		out.WriteByte( kind == 0 ? 0
				: kind == 1      ? 255
								 : random.RandomInt( 256 ) );
	}
}

netadr_t idRemoteHost::Address() const {
	netadr_t address = engine;

	address.port = port.GetPort();
	return address;
}

/*
==============================================================================

    A server and its clients

==============================================================================
*/

/*
================
SpawnServer
================
*/
static void SpawnServer() {
	idGolden::CompileMap( "rooms" );
	idGolden::Command( "set net_LANServer 1\n" );
	idGolden::Command( "set si_pure 0\n" );
	idGolden::Command( "set si_gameType deathmatch\n" );
	idGolden::ChangeMap( "spawnServer rooms\n" );
	CHECK( idAsyncNetwork::server.IsActive() );
}

/*
================
Connect

Become a client of the server, the way the engine does
================
*/
static bool Connect( idRemoteHost &client ) {
	constexpr int CLIENT_ID = 1234;

	client.Begin( "challenge" ).WriteLong( CLIENT_ID );
	client.Send();
	if ( !client.WaitFor( "challengeResponse" ) ) {
		return false;
	}
	const int challenge = client.in.ReadLong();

	idBitMsg &connect = client.Begin( "connect" );
	connect.WriteLong( ASYNC_PROTOCOL_VERSION );
	connect.WriteLong( declManager->GetChecksum() );
	connect.WriteLong( challenge );
	connect.WriteShort( CLIENT_ID );
	connect.WriteLong( 16000 );
	connect.WriteString( "" ); // guid
	connect.WriteString( "" ); // password
	connect.WriteShort( 0 );
	client.Send();
	if ( !client.WaitFor( "connectResponse" ) ) {
		return false;
	}

	client.channel.Init( client.engine, CLIENT_ID );
	client.channel.SetMaxOutgoingRate( 0 );
	return true;
}

/*
================
SendInChannel

Send the message through the connection, all of its fragments
================
*/
static void SendInChannel( idRemoteHost &host ) {
	host.channel.SendMessage( host.port, 0, host.out );
	while ( host.channel.UnsentFragmentsLeft() ) {
		host.channel.SendNextFragment( host.port, 0 );
	}
}

/*
================
AnswersGetInfo
================
*/
static bool AnswersGetInfo( idRemoteHost &client ) {
	constexpr int CHALLENGE = 77;

	client.Begin( "getInfo" ).WriteLong( CHALLENGE );
	client.Send();

	// the answers to earlier packets come first
	while ( client.WaitFor( "infoResponse" ) ) {
		if ( client.in.ReadLong() == CHALLENGE ) {
			return true;
		}
	}
	return false;
}

/*
================
gameMessage_t

Ids of game/Game_local.h, which is not for the engine
================
*/
enum gameMessage_t {
	GAME_MESSAGE_REMAP_DECL = 1,
	GAME_MESSAGE_SPAWN_PLAYER = 2,
	GAME_MESSAGE_CHAT = 4,
	GAME_MESSAGE_TCHAT = 5,
	GAME_MESSAGE_SOUND_EVENT = 6,
	GAME_MESSAGE_DB = 8,
	GAME_MESSAGE_CALLVOTE = 14,
	GAME_MESSAGE_STARTVOTE = 16,
	GAME_MESSAGE_PORTALSTATES = 18,
	GAME_MESSAGE_STARTSTATE = 21,
	GAME_MESSAGE_EVENT = 24,
	GAME_MESSAGE_COUNT
};

/*
================
WriteEvent

An event of an entity, with params that are not there
================
*/
static void WriteEvent( idBitMsg &msg, int spawnId, int event, int size ) {
	msg.WriteByte( GAME_MESSAGE_EVENT );
	msg.WriteLong( spawnId );
	msg.WriteByte( event );
	msg.WriteLong( 0 );
	msg.WriteBits( size, 8 );
}

TEST( network, serverConnectionless ) {
	SpawnServer();
	idRemoteHost client( idAsyncNetwork::server.GetPort() );

	for ( const char *command : { "getInfo", "rcon", "challenge", "connect",
			  "pureClient", "downloadRequest", "auth", "", "nonsense" } ) {
		for ( int i = 0; i < 50; i++ ) {
			client.Begin( command );
			client.WriteNoise( 200 );
			client.Send();
		}
		idGolden::Frames( 1 );
	}
	CHECK( AnswersGetInfo( client ) );

	idGolden::Command( "disconnect\n" );
}

TEST( network, serverClient ) {
	SpawnServer();
	idRemoteHost client( idAsyncNetwork::server.GetPort() );

	CHECK( Connect( client ) );
	const int clientNum = client.in.ReadLong();
	const int gameInitId = client.in.ReadLong();

	CHECK( idAsyncNetwork::server.GetNumClients() == 2 );

	// into the game
	const auto begin = [&]() -> idBitMsg & {
		client.Begin( "" );
		client.out.BeginWriting();
		client.out.WriteLong( 0 );
		client.out.WriteLong( gameInitId );
		client.out.WriteLong( 0 );
		return client.out;
	};
	begin().WriteByte( CLIENT_UNRELIABLE_MESSAGE_EMPTY );
	SendInChannel( client );
	idGolden::Frames( 2 );
	CHECK( idAsyncNetwork::server.IsClientInGame( clientNum ) );

	// user commands up to the end of the numbers
	begin().WriteByte( CLIENT_UNRELIABLE_MESSAGE_USERCMD );
	client.out.WriteShort( 0 );
	client.out.WriteLong( INT_MAX );
	client.out.WriteByte( 5 );
	SendInChannel( client );
	idGolden::Frames( 2 );

	// unreliable messages
	for ( int i = 0; i < 300; i++ ) {
		begin().WriteByte( client.random.RandomInt( 4 ) );
		client.WriteNoise( 100 );
		SendInChannel( client );
		if ( i % 30 == 0 ) {
			idGolden::Frames( 1 );
		}
	}

	// packets that are not even messages
	for ( int i = 0; i < 300; i++ ) {
		client.Begin( "" );
		client.out.BeginWriting();
		client.out.WriteShort( 1234 );
		client.WriteNoise( 1300 );
		client.Send();
	}
	idGolden::Frames( 2 );
	CHECK( AnswersGetInfo( client ) );

	idGolden::Command( "disconnect\n" );
}

TEST( network, serverGameMessages ) {
	SpawnServer();
	idRemoteHost client( idAsyncNetwork::server.GetPort() );

	CHECK( Connect( client ) );
	const int clientNum = client.in.ReadLong();
	const int gameInitId = client.in.ReadLong();

	const auto queue = [&]( auto write ) {
		byte     buffer[MAX_MESSAGE_SIZE];
		idBitMsg msg;

		msg.Init( buffer, sizeof( buffer ) );
		msg.WriteByte( CLIENT_RELIABLE_MESSAGE_GAME );
		write( msg );
		client.channel.SendReliableMessage( msg );
	};
	const auto sendQueued = [&] {
		client.Begin( "" );
		client.out.BeginWriting();
		client.out.WriteLong( 0 );
		client.out.WriteLong( gameInitId );
		client.out.WriteLong( 0 );
		client.out.WriteByte( CLIENT_UNRELIABLE_MESSAGE_EMPTY );
		SendInChannel( client );
		idGolden::Frames( 1 );
		client.ReceiveInChannel();
	};
	const auto send = [&]( auto write ) {
		queue( write );
		sendQueued();
	};

	// into the game, only then the game gets messages
	send( []( idBitMsg &msg ) { msg.WriteByte( GAME_MESSAGE_COUNT ); } );
	idGolden::Frames( 2 );
	CHECK( idAsyncNetwork::server.IsClientInGame( clientNum ) );

	// events of an entity that does not exist, and with too many params
	for ( const int spawnId : { -1, 0, -4096, 1 << 12 | 3000 } ) {
		for ( const int size : { 0, 100, 255 } ) {
			send(
				[&]( idBitMsg &msg ) { WriteEvent( msg, spawnId, 0, size ); } );
		}
	}

	// the longest line of chat there is
	idStr text;
	text.Fill( 'x', 500 );
	for ( const int message : { GAME_MESSAGE_CHAT, GAME_MESSAGE_TCHAT } ) {
		send( [&]( idBitMsg &msg ) {
			msg.WriteByte( message );
			msg.WriteString( text );
			msg.WriteString( text );
		} );
	}

	// votes for what does not exist
	for ( int vote = 0; vote < 10; vote++ ) {
		for ( const char *value : { "-1", "100000", "" } ) {
			send( [&]( idBitMsg &msg ) {
				msg.WriteByte( GAME_MESSAGE_CALLVOTE );
				msg.WriteByte( vote );
				msg.WriteString( value );
			} );
		}
	}

	// noise in every message, some at a time: a server waits for every tic
	for ( int i = 0; i < 20 * GAME_MESSAGE_COUNT; i++ ) {
		queue( [&]( idBitMsg &msg ) {
			msg.WriteByte( i % ( GAME_MESSAGE_COUNT + 1 ) );
			for ( int j = client.random.RandomInt( 60 ); j > 0; j-- ) {
				msg.WriteByte( client.random.RandomInt( 256 ) );
			}
		} );
		if ( i % 20 == 19 ) {
			sendQueued();
		}
	}
	CHECK( AnswersGetInfo( client ) );

	idGolden::Command( "disconnect\n" );
}

// Each message adds to what the server knows about the client, and the server
// sends all of it to the others. It must drop the client before that is too
// long for a message, which is a fatal error
TEST( network, serverUserInfo ) {
	SpawnServer();
	idRemoteHost client( idAsyncNetwork::server.GetPort() );

	CHECK( Connect( client ) );
	const int gameInitId = [&] {
		client.in.ReadLong();
		return client.in.ReadLong();
	}();

	for ( int i = 0; i < 40; i++ ) {
		byte     buffer[MAX_MESSAGE_SIZE];
		idBitMsg info;
		idStr    value;

		value.Fill( 'x', 900 );
		info.Init( buffer, sizeof( buffer ) );
		info.WriteByte( CLIENT_RELIABLE_MESSAGE_CLIENTINFO );
		info.WriteString( va( "key%d", i ) );
		info.WriteString( value );
		info.WriteString( "" );
		info.WriteString( "" );

		client.channel.SendReliableMessage( info );
		client.Begin( "" );
		client.out.BeginWriting();
		client.out.WriteLong( 0 );
		client.out.WriteLong( gameInitId );
		client.out.WriteLong( 0 );
		client.out.WriteByte( CLIENT_UNRELIABLE_MESSAGE_EMPTY );
		SendInChannel( client );
		idGolden::Frames( 1 );
		client.ReceiveInChannel();
	}
	CHECK( AnswersGetInfo( client ) );
	CHECK( idAsyncNetwork::server.GetNumClients() == 1 );

	idGolden::Command( "disconnect\n" );
}

/*
==============================================================================

    A client and its server

==============================================================================
*/

/*
================
FindClient

The client opens its port by itself, a server learns it from a packet
================
*/
static bool FindClient( idRemoteHost &server ) {
	idGolden::Command(
		va( "serverInfo 127.0.0.1:%d\n", server.port.GetPort() ) );
	return server.WaitFor( "getInfo" );
}

/*
================
WriteInfo

What a server says about itself, up to the list of its players
================
*/
static idBitMsg &WriteInfo( idRemoteHost &server, int challenge ) {
	idDict    info;
	idBitMsg &msg = server.Begin( "infoResponse" );

	info.Set( "si_name", "a server" );
	msg.WriteLong( challenge );
	msg.WriteLong( ASYNC_PROTOCOL_VERSION );
	msg.WriteDeltaDict( info, nullptr );
	return msg;
}

TEST( network, clientInfoResponse ) {
	idRemoteHost server( 0 );

	CHECK( FindClient( server ) );

	// the list does not end
	WriteInfo( server, 0 );
	server.Send();

	// more players than there can be
	WriteInfo( server, 0 );
	for ( int i = 0; i < 1000; i++ ) {
		server.out.WriteByte( i & 7 );
		server.out.WriteShort( 50 );
		server.out.WriteLong( 16000 );
		server.out.WriteString( "player" );
	}
	server.Send();

	idGolden::Frames( 2 );
	CHECK( FindClient( server ) );
}

/*
================
AcceptClient

Let the client connect, and give it this number
================
*/
static bool AcceptClient( idRemoteHost &server, int clientNum ) {
	constexpr int SERVER_ID = 4321;

	idGolden::Command( va( "connect 127.0.0.1:%d\n", server.port.GetPort() ) );
	if ( !server.WaitFor( "challenge" ) ) {
		return false;
	}

	idBitMsg &challenge = server.Begin( "challengeResponse" );
	challenge.WriteLong( 1 );
	challenge.WriteShort( SERVER_ID );
	challenge.WriteString( cvarSystem->GetCVarString( "fs_game_base" ) );
	challenge.WriteString( cvarSystem->GetCVarString( "fs_game" ) );
	server.Send();
	if ( !server.WaitFor( "connect" ) ) {
		return false;
	}

	idDict info;
	info.Set( "si_map", "rooms" );
	info.Set( "si_gameType", "deathmatch" );
	info.Set( "si_pure", "0" );

	idBitMsg &connect = server.Begin( "connectResponse" );
	connect.WriteLong( clientNum );
	connect.WriteLong( 1 ); // game init id
	connect.WriteLong( 0 ); // game frame
	connect.WriteLong( 0 ); // game time
	connect.WriteDeltaDict( info, nullptr );
	server.Send();
	idGolden::Frames( 3 );

	server.channel.Init( server.engine, SERVER_ID );
	server.channel.SetMaxOutgoingRate( 0 );
	return true;
}

TEST( network, clientNumber ) {
	idRemoteHost server( 0 );

	// connected clients know their prediction
	CHECK( AcceptClient( server, 1000000 ) );
	CHECK( idAsyncNetwork::client.GetPrediction() == -1 );

	idGolden::Command( "disconnect\n" );
}

TEST( network, clientModDirectory ) {
	idRemoteHost server( 0 );

	idGolden::Command( va( "connect 127.0.0.1:%d\n", server.port.GetPort() ) );
	CHECK( server.WaitFor( "challenge" ) );

	idBitMsg &challenge = server.Begin( "challengeResponse" );
	challenge.WriteLong( 1 );
	challenge.WriteShort( 4321 );
	challenge.WriteString( "" );
	challenge.WriteString( "../../elsewhere" );
	server.Send();
	idGolden::Frames( 3 );

	CHECK( !idAsyncNetwork::client.IsActive() );
	CHECK( !strstr( cvarSystem->GetCVarString( "fs_game" ), "elsewhere" ) );
}

TEST( network, clientInGame ) {
	idGolden::CompileMap( "rooms" );
	idRemoteHost server( 0 );

	const auto connect = [&] {
		CHECK( AcceptClient( server, 1 ) );
		CHECK( idAsyncNetwork::client.GetPrediction() >= 0 );
	};
	const auto begin = [&]( int type ) -> idBitMsg & {
		server.Begin( "" );
		server.out.BeginWriting();
		server.out.WriteLong( 1 ); // game init id
		server.out.WriteByte( type );
		return server.out;
	};
	const auto sendReliable = [&]( auto write ) {
		byte     buffer[MAX_MESSAGE_SIZE];
		idBitMsg msg;

		msg.Init( buffer, sizeof( buffer ) );
		write( msg );
		CHECK( server.channel.SendReliableMessage( msg ) );
		begin( SERVER_UNRELIABLE_MESSAGE_EMPTY );
		SendInChannel( server );
		server.channel.ClearReliableMessages();
		idGolden::Frames( 1 );
	};
	connect();

	// a snapshot without an end
	begin( SERVER_UNRELIABLE_MESSAGE_SNAPSHOT );
	SendInChannel( server );
	idGolden::Frames( 2 );
	idGolden::Command( "disconnect\n" );

	// clients that do not exist
	connect();
	sendReliable( []( idBitMsg &msg ) {
		msg.WriteByte( SERVER_RELIABLE_MESSAGE_CLIENTINFO );
		msg.WriteByte( 200 );
	} );
	idGolden::Command( "disconnect\n" );

	connect();
	sendReliable( []( idBitMsg &msg ) {
		msg.WriteByte( SERVER_RELIABLE_MESSAGE_DISCONNECT );
		msg.WriteLong( -5000 );
		msg.WriteString( "gone" );
	} );
	CHECK( idAsyncNetwork::client.IsActive() );
	idGolden::Command( "disconnect\n" );

	// a server decides about its own cvars only
	connect();
	sendReliable( []( idBitMsg &msg ) {
		idDict info;
		info.Set( "fs_savepath", "/elsewhere" );
		info.Set( "net_allowCheats", "1" );
		msg.WriteByte( SERVER_RELIABLE_MESSAGE_SYNCEDCVARS );
		msg.WriteDeltaDict( info, nullptr );
	} );
	CHECK(
		idStr::Cmp( cvarSystem->GetCVarString( "fs_savepath" ), "/elsewhere" )
		!= 0 );
	CHECK( cvarSystem->GetCVarBool( "net_allowCheats" ) );
	idGolden::Command( "disconnect\n" );
}

TEST( network, clientGameMessages ) {
	idGolden::CompileMap( "rooms" );
	idRemoteHost server( 0 );
	int          numConnections = 0;

	// more than three errors with less than 100 ms in between are a fatal one
	const auto connect = [&]() {
		if ( numConnections++ % 3 == 0 ) {
			Sys_Sleep( 100 );
		}
		CHECK( AcceptClient( server, 1 ) );
	};

	// each message gets a new connection, as it may end the old one
	const auto send = [&]( auto write ) {
		byte     buffer[MAX_MESSAGE_SIZE];
		idBitMsg msg;

		connect();
		msg.Init( buffer, sizeof( buffer ) );
		msg.WriteByte( SERVER_RELIABLE_MESSAGE_GAME );
		write( msg );
		CHECK( server.channel.SendReliableMessage( msg ) );

		server.Begin( "" );
		server.out.BeginWriting();
		server.out.WriteLong( 1 ); // game init id
		server.out.WriteByte( SERVER_UNRELIABLE_MESSAGE_EMPTY );
		SendInChannel( server );
		server.channel.ClearReliableMessages();
		idGolden::Frames( 2 );
		idGolden::Command( "disconnect\n" );
	};

	for ( const int type : { 1, 200 } ) {
		for ( const int index : { -5, 1 << 30 } ) {
			send( [&]( idBitMsg &msg ) {
				msg.WriteByte( GAME_MESSAGE_REMAP_DECL );
				msg.WriteByte( type );
				msg.WriteLong( index );
				msg.WriteString( "_default" );
			} );
		}
	}

	// clients, sounds, states and portals that do not exist
	for ( const int message : { GAME_MESSAGE_SPAWN_PLAYER,
			  GAME_MESSAGE_SOUND_EVENT, GAME_MESSAGE_STARTVOTE,
			  GAME_MESSAGE_STARTSTATE, GAME_MESSAGE_PORTALSTATES } ) {
		send( [&]( idBitMsg &msg ) {
			msg.WriteByte( message );
			msg.WriteLong( 0x7fffffff );
		} );
	}

	// the names of players that do not exist
	for ( int event = 0; event < 20; event++ ) {
		send( [&]( idBitMsg &msg ) {
			msg.WriteByte( GAME_MESSAGE_DB );
			msg.WriteByte( event );
			msg.WriteByte( 200 );
			msg.WriteByte( 200 );
		} );
	}

	send( []( idBitMsg &msg ) { WriteEvent( msg, -1, 0, 255 ); } );

	// noise in a snapshot
	for ( int i = 0; i < 12; i++ ) {
		connect();

		server.Begin( "" );
		server.out.BeginWriting();
		server.out.WriteLong( 1 ); // game init id
		server.out.WriteByte( SERVER_UNRELIABLE_MESSAGE_SNAPSHOT );
		server.out.WriteLong( 1 );     // sequence
		server.out.WriteLong( 1 );     // game frame
		server.out.WriteLong( 16 );    // game time
		server.out.WriteByte( 0 );     // duplicated user commands
		server.out.WriteShort( 0 );    // ahead of the server
		server.out.WriteBits( i, 12 ); // entity number
		server.WriteNoise( 1000 );
		SendInChannel( server );
		idGolden::Frames( 2 );
		idGolden::Command( "disconnect\n" );
	}

	// it still connects
	CHECK( AcceptClient( server, 1 ) );
	CHECK( idAsyncNetwork::client.IsActive() );
	idGolden::Command( "disconnect\n" );
}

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

#include <arpa/inet.h>
#include <bit>
#include <cerrno>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

#include "../../idlib/precompiled.h"

idCVar net_ip( "net_ip", "localhost", CVAR_SYSTEM, "local IP address" );
idCVar net_port(
	"net_port", "", CVAR_SYSTEM | CVAR_INTEGER, "local IP port number" );

// what this machine can reach without a router, in host byte order
struct netInterface_t {
	uint32_t ip;
	uint32_t mask;
};

static std::vector<netInterface_t> interfaces;

/*
==============================================================================

    Addresses

==============================================================================
*/

/*
=============
HostAddress

in host byte order
=============
*/
static uint32_t HostAddress( const netadr_t &a ) {
	return a.ip[0] << 24 | a.ip[1] << 16 | a.ip[2] << 8 | a.ip[3];
}

/*
=============
NetadrToSockaddr
=============
*/
static sockaddr_in NetadrToSockaddr( const netadr_t &a ) {
	sockaddr_in s = {};

	s.sin_family = AF_INET;
	s.sin_port = htons( a.port );
	s.sin_addr.s_addr =
		htonl( a.type == NA_BROADCAST ? INADDR_BROADCAST : HostAddress( a ) );
	return s;
}

/*
=============
SockaddrToNetadr
=============
*/
static netadr_t SockaddrToNetadr( const sockaddr_in &s ) {
	const uint32_t ip = ntohl( s.sin_addr.s_addr );
	netadr_t       a;

	a.type = ip == INADDR_LOOPBACK ? NA_LOOPBACK : NA_IP;
	a.ip[0] = ip >> 24;
	a.ip[1] = ip >> 16;
	a.ip[2] = ip >> 8;
	a.ip[3] = ip;
	a.port = ntohs( s.sin_port );
	return a;
}

/*
=============
ResolveHost
=============
*/
static bool ResolveHost( const char *host, in_addr &address ) {
	addrinfo hints = {};
	hints.ai_family = AF_INET;

	addrinfo *found;
	if ( getaddrinfo( host, nullptr, &hints, &found ) != 0 ) {
		return false;
	}

	sockaddr_in first;
	memcpy( &first, found->ai_addr, sizeof( first ) );
	address = first.sin_addr;

	freeaddrinfo( found );
	return true;
}

/*
=============
Sys_StringToNetAdr
=============
*/
bool Sys_StringToNetAdr( const char *s, netadr_t *a, bool doDNSResolve ) {
	*a = {};

	std::string host = s;
	int         port = 0;

	// host:port
	if ( const size_t colon = host.find( ':' ); colon != std::string::npos ) {
		port = atoi( host.c_str() + colon + 1 );
		if ( port < 0 || port > 65535 ) {
			return false;
		}
		host.resize( colon );
	}

	sockaddr_in address = {};
	if ( inet_pton( AF_INET, host.c_str(), &address.sin_addr ) != 1
		&& !(
			doDNSResolve && ResolveHost( host.c_str(), address.sin_addr ) ) ) {
		return false;
	}
	address.sin_port = htons( port );

	*a = SockaddrToNetadr( address );
	return true;
}

/*
=============
Sys_NetAdrToString
=============
*/
const char *Sys_NetAdrToString( const netadr_t a ) {
	static char s[64];

	switch ( a.type ) {
		case NA_LOOPBACK:
			if ( a.port ) {
				idStr::snPrintf( s, sizeof( s ), "localhost:%i", a.port );
			} else {
				idStr::Copynz( s, "localhost", sizeof( s ) );
			}
			break;

		case NA_IP:
			idStr::snPrintf( s, sizeof( s ), "%i.%i.%i.%i:%i", a.ip[0], a.ip[1],
				a.ip[2], a.ip[3], a.port );
			break;

		case NA_BROADCAST:
			idStr::snPrintf( s, sizeof( s ), "broadcast:%i", a.port );
			break;

		case NA_BAD: idStr::Copynz( s, "bad address", sizeof( s ) ); break;
	}
	return s;
}

/*
==================
Sys_IsLANAddress
==================
*/
bool Sys_IsLANAddress( const netadr_t adr ) {
	if ( adr.type == NA_LOOPBACK ) {
		return true;
	}
	if ( adr.type != NA_IP ) {
		return false;
	}

	const uint32_t ip = HostAddress( adr );
	for ( const netInterface_t &net : interfaces ) {
		if ( ( net.ip & net.mask ) == ( ip & net.mask ) ) {
			return true;
		}
	}
	return false;
}

/*
===================
Sys_CompareNetAdrBase

Compares without the port
===================
*/
bool Sys_CompareNetAdrBase( const netadr_t a, const netadr_t b ) {
	if ( a.type != b.type ) {
		return false;
	}
	if ( a.type == NA_LOOPBACK ) {
		return true;
	}
	if ( a.type == NA_IP ) {
		return HostAddress( a ) == HostAddress( b );
	}

	common->Printf( "Sys_CompareNetAdrBase: bad address type\n" );
	return false;
}

/*
====================
Sys_InitNetworking
====================
*/
void Sys_InitNetworking() {
	interfaces.clear();

	ifaddrs *list;
	if ( getifaddrs( &list ) == -1 ) {
		common->Warning( "can't list the network interfaces: %s\n"
						 "no address counts as one on the LAN",
			strerror( errno ) );
		return;
	}

	for ( const ifaddrs *i = list; i; i = i->ifa_next ) {
		if ( !i->ifa_addr || !i->ifa_netmask
			|| i->ifa_addr->sa_family != AF_INET ) {
			continue;
		}

		sockaddr_in address, mask;
		memcpy( &address, i->ifa_addr, sizeof( address ) );
		memcpy( &mask, i->ifa_netmask, sizeof( mask ) );

		interfaces.push_back( { ntohl( address.sin_addr.s_addr ),
			ntohl( mask.sin_addr.s_addr ) } );

		const netadr_t a = SockaddrToNetadr( address );
		common->Printf( "found interface %s - %i.%i.%i.%i/%i\n", i->ifa_name,
			a.ip[0], a.ip[1], a.ip[2], a.ip[3],
			std::popcount( interfaces.back().mask ) );
	}

	freeifaddrs( list );
}

/*
==============================================================================

    idPort

==============================================================================
*/

/*
====================
OpenSocket

A UDP socket that never blocks and may broadcast, 0 without one
====================
*/
static int OpenSocket( const char *host, int port, netadr_t &boundTo ) {
	const bool anyAddress = !host[0] || !idStr::Icmp( host, "localhost" );

	common->Printf(
		"Opening IP socket: %s:%i\n", anyAddress ? "localhost" : host, port );

	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_port = htons( port == PORT_ANY ? 0 : port );
	address.sin_addr.s_addr = htonl( INADDR_ANY );

	if ( !anyAddress && inet_pton( AF_INET, host, &address.sin_addr ) != 1
		&& !ResolveHost( host, address.sin_addr ) ) {
		common->Printf( "ERROR: OpenSocket: net_ip %s is unknown\n", host );
		return 0;
	}

	const int fd = socket( PF_INET, SOCK_DGRAM, IPPROTO_UDP );
	if ( fd == -1 ) {
		common->Printf( "ERROR: OpenSocket: socket: %s\n", strerror( errno ) );
		return 0;
	}

	int         on = 1;
	socklen_t   length = sizeof( address );
	const char *failed = nullptr;

	if ( ioctl( fd, FIONBIO, &on ) == -1 ) {
		failed = "ioctl FIONBIO";
	} else if ( setsockopt( fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof( on ) )
		== -1 ) {
		failed = "setsockopt SO_BROADCAST";
	} else if ( bind( fd, (const sockaddr *)&address, sizeof( address ) )
		== -1 ) {
		failed = "bind";
	} else if ( getsockname( fd, (sockaddr *)&address, &length ) == -1 ) {
		failed = "getsockname";
	}

	if ( failed ) {
		common->Printf(
			"ERROR: OpenSocket: %s: %s\n", failed, strerror( errno ) );
		close( fd );
		return 0;
	}

	boundTo = SockaddrToNetadr( address );
	return fd;
}

/*
==================
idPort::idPort
==================
*/
idPort::idPort() {
	netSocket = 0;
	bound_to = {};
}

/*
==================
idPort::~idPort
==================
*/
idPort::~idPort() {
	Close();
}

/*
==================
idPort::InitForPort
==================
*/
bool idPort::InitForPort( int portNumber ) {
	Close();
	netSocket = OpenSocket( net_ip.GetString(), portNumber, bound_to );
	return netSocket != 0;
}

/*
==================
idPort::Close
==================
*/
void idPort::Close() {
	if ( netSocket ) {
		close( netSocket );
		netSocket = 0;
		bound_to = {};
	}
}

/*
==================
idPort::GetPacket
==================
*/
bool idPort::GetPacket(
	netadr_t &net_from, void *data, int &size, int maxSize ) {
	if ( !netSocket ) {
		return false;
	}

	sockaddr_in   from;
	socklen_t     fromLength = sizeof( from );
	const ssize_t received =
		recvfrom( netSocket, data, maxSize, 0, (sockaddr *)&from, &fromLength );

	if ( received == -1 ) {
		// those commonly happen, don't verbose
		if ( errno != EWOULDBLOCK && errno != ECONNREFUSED ) {
			common->DPrintf(
				"idPort::GetPacket recvfrom(): %s\n", strerror( errno ) );
		}
		return false;
	}

	net_from = SockaddrToNetadr( from );
	size = received;
	return true;
}

/*
==================
idPort::GetPacketBlocking
==================
*/
bool idPort::GetPacketBlocking(
	netadr_t &net_from, void *data, int &size, int maxSize, int timeout ) {
	if ( !netSocket ) {
		return false;
	}

	if ( timeout > 0 ) {
		pollfd socket = { netSocket, POLLIN, 0 };

		if ( poll( &socket, 1, timeout ) == -1 && errno != EINTR ) {
			common->Error( "idPort::GetPacketBlocking: poll failed: %s\n",
				strerror( errno ) );
		}
	}

	return GetPacket( net_from, data, size, maxSize );
}

/*
==================
idPort::SendPacket
==================
*/
void idPort::SendPacket( const netadr_t to, const void *data, int size ) {
	if ( to.type == NA_BAD ) {
		common->Warning(
			"idPort::SendPacket: bad address type NA_BAD - ignored" );
		return;
	}

	if ( !netSocket ) {
		return;
	}

	const sockaddr_in address = NetadrToSockaddr( to );
	if ( sendto( netSocket, data, size, 0, (const sockaddr *)&address,
			 sizeof( address ) )
		== -1 ) {
		common->Printf( "idPort::SendPacket ERROR: to %s: %s\n",
			Sys_NetAdrToString( to ), strerror( errno ) );
	}
}

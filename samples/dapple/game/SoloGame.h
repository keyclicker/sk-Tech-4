// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/*
==============================================================================

    A game for one player on one machine

    The engine wants to know much of any game: who joins, what goes over the
    network, how a client guesses ahead. Here are the answers of a game that
    has none of it.

==============================================================================
*/

class idSoloGame : public idGame {
public:
	void SetLocalClient( int ) override {}
	const idDict *SetUserInfo(
		int, const idDict &userInfo, bool, bool ) override {
		playerSettings = userInfo;
		return nullptr;
	}
	const idDict *GetUserInfo( int ) override { return &playerSettings; }
	void ThrottleUserInfo() override {}
	void SetServerInfo( const idDict & ) override {}
	const idDict &GetPersistentPlayerInfo( int ) override { return nothing; }
	void SetPersistentPlayerInfo( int, const idDict & ) override {}
	void SpawnPlayer( int ) override {}

	bool InitFromSaveGame(
		const char *, idRenderWorld *, idSoundWorld *, idFile * ) override {
		return false;
	}
	void SaveGame( idFile * ) override {}

	idUserInterface *StartMenu() override { return nullptr; }
	const char *HandleGuiCommands( const char * ) override { return nullptr; }
	void HandleMainMenuCommands( const char *, idUserInterface * ) override {}

	// a server
	allowReply_t ServerAllowClient( int, const char *, const char *,
		const char *, char[MAX_STRING_CHARS] ) override {
		return ALLOW_NO;
	}
	void ServerClientConnect( int, const char * ) override {}
	void ServerClientBegin( int ) override {}
	void ServerClientDisconnect( int ) override {}
	void ServerWriteInitialReliableMessages( int ) override {}
	void ServerWriteSnapshot( int, int, idBitMsg &, byte *, int ) override {}
	bool ServerApplySnapshot( int, int ) override { return false; }
	void ServerProcessReliableMessage( int, const idBitMsg & ) override {}
	bool DownloadRequest( const char *, const char *, const char *,
		char[MAX_STRING_CHARS] ) override {
		return false;
	}

	// a client
	void ClientReadSnapshot( int, int, const int, const int, const int,
		const int, const idBitMsg & ) override {}
	bool ClientApplySnapshot( int, int ) override { return false; }
	void ClientProcessReliableMessage( int, const idBitMsg & ) override {}
	gameReturn_t ClientPrediction( int, const usercmd_t *, bool ) override {
		return {};
	}

	void GetBestGameType(
		const char *, const char *, char type[MAX_STRING_CHARS] ) override {
		type[0] = '\0';
	}
	void GetClientStats( int, char *stats, const int size ) override {
		idStr::Copynz( stats, "", size );
	}
	void SwitchTeam( int, int ) override {}

	// guis/map/<map>.gui, or loading.gui if there is none
	void GetMapLoadingGUI( char[MAX_STRING_CHARS] ) override {}

	// there is one time, and nobody slows it down
	void SelectTimeGroup( int ) override {}

private:
	idDict playerSettings;
	idDict nothing;
};

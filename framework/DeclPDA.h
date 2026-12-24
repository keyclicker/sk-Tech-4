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

/*
==============================================================================

    What the player reads, sees and hears on the PDA

==============================================================================
*/

// An email. A PDA names those it has.
class idDeclEmail : public idDecl {
public:
	idDeclEmail() = default;

	size_t Size() const override;
	const char *DefaultDefinition() const override;
	bool Parse( const char *text, const int textLength ) override;
	void FreeData() override;
	void Print() const override;
	void List() const override;

	const char *GetFrom() const { return from; }
	const char *GetBody() const { return text; }
	const char *GetSubject() const { return subject; }
	const char *GetDate() const { return date; }
	const char *GetTo() const { return to; }
	const char *GetImage() const { return image; }

private:
	idStr text;
	idStr subject;
	idStr date;
	idStr to;
	idStr from;
	idStr image;
};

// A video disk that can be picked up, played on the PDA.
class idDeclVideo : public idDecl {
public:
	idDeclVideo() = default;

	size_t Size() const override;
	const char *DefaultDefinition() const override;
	bool Parse( const char *text, const int textLength ) override;
	void FreeData() override;
	void Print() const override;
	void List() const override;

	const char *GetRoq() const { return video; }
	const char *GetWave() const { return audio; }
	const char *GetVideoName() const { return videoName; }
	const char *GetInfo() const { return info; }
	const char *GetPreview() const { return preview; }

private:
	idStr preview;
	idStr video;
	idStr videoName;
	idStr info;
	idStr audio;
};

// An audio log of a PDA.
class idDeclAudio : public idDecl {
public:
	idDeclAudio() = default;

	size_t Size() const override;
	const char *DefaultDefinition() const override;
	bool Parse( const char *text, const int textLength ) override;
	void FreeData() override;
	void Print() const override;
	void List() const override;

	const char *GetAudioName() const { return audioName; }
	const char *GetWave() const { return audio; }
	const char *GetInfo() const { return info; }
	const char *GetPreview() const { return preview; }

private:
	idStr audio;
	idStr audioName;
	idStr info;
	idStr preview;
};

// The PDA of one person, with its emails and logs. The game adds emails and
// videos and changes the security while it runs, although it has only a const
// pointer. A decl lives longer than a game, so each new one starts with
// RemoveAddedEmailsAndVideos.
class idDeclPDA : public idDecl {
public:
	idDeclPDA() { originalEmails = originalVideos = 0; };

	size_t Size() const override;
	const char *DefaultDefinition() const override;
	bool Parse( const char *text, const int textLength ) override;
	void FreeData() override;
	void Print() const override;
	void List() const override;

	virtual void AddVideo( const char *name, bool unique = true ) const;
	virtual void AddAudio( const char *name, bool unique = true ) const;
	virtual void AddEmail( const char *name, bool unique = true ) const;
	virtual void RemoveAddedEmailsAndVideos() const;

	virtual int GetNumVideos() const;
	virtual int GetNumAudios() const;
	virtual int GetNumEmails() const;
	virtual const idDeclVideo *GetVideoByIndex( int index ) const;
	virtual const idDeclAudio *GetAudioByIndex( int index ) const;
	virtual const idDeclEmail *GetEmailByIndex( int index ) const;

	virtual void SetSecurity( const char *sec ) const;

	const char *GetPdaName() const { return pdaName; }
	const char *GetSecurity() const { return security; }
	const char *GetFullName() const { return fullName; }
	const char *GetIcon() const { return icon; }
	const char *GetPost() const { return post; }
	const char *GetID() const { return id; }
	const char *GetTitle() const { return title; }

private:
	mutable idStrList videos;
	mutable idStrList audios;
	mutable idStrList emails;
	idStr             pdaName;
	idStr             fullName;
	idStr             icon;
	idStr             id;
	idStr             post;
	idStr             title;
	mutable idStr     security;
	mutable int       originalEmails;
	mutable int       originalVideos;
};

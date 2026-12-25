// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "../framework/DeclManager.h"
#include "HostMaterials.h"

const idMaterial *HostMaterial_Make(
	const char *name, const std::string &body ) {
	if ( !declManager->FindType( DECL_MATERIAL, name, false ) ) {
		const std::string text =
			std::string( "material " ) + name + " {\n" + body + "}\n";

		idDecl *decl = declManager->CreateNewDecl(
			DECL_MATERIAL, name, "materials/_host" );
		decl->SetText( text.c_str() );
		decl->Invalidate();
	}
	return declManager->FindMaterial( name );
}

const idMaterial *HostMaterial_Light( const char *name, bool isAmbient ) {
	return HostMaterial_Make( name,
		std::string( isAmbient ? "\tambientLight\n" : "" )
			+ "\tnoShadows\n\tlightFalloffImage _noFalloff\n"
			  "\t{\n\t\tforceHighQuality\n\t\tmap _white\n\t\tcolored\n\t}\n" );
}

#include "cg_local.h"
#include "cg_mapentities.h"
#include "../qcommon/collision_model.h"

void MapEntities::eachKey( const std::function<bool( int entity, std::string_view key, const char* value )>& told )
{
	const char* text = CollisionModel::entityString();
	for( int entity = 0; text && COM_Parse( &text )[0] == '{'; ++entity )
	{
		while( true )
		{
			char key[MAX_TOKEN_CHARS];
			Q_strncpyz( key, COM_Parse( &text ), sizeof(key) );
			if( key[0] == '}' )
				break;
			if( !key[0] || !text )
				return;
			if( !told( entity, key, COM_Parse( &text ) ) )
				return;
		}
	}
}

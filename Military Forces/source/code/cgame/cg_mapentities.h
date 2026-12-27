#ifndef __CG_MAPENTITIES_H__
#define __CG_MAPENTITIES_H__

#include <functional>
#include <string_view>

// Reads the entity text of the loaded map
class MapEntities
{
public:
	// calls told for each key of each entity, entity 0 is the world. told returns false to stop
	static void eachKey( const std::function<bool( int entity, std::string_view key, const char* value )>& told );
};

#endif

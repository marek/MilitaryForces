
#include "cg_local.h"
#include "cg_struck.h"
#include "../client/snd_distance.h"

namespace
{
	constexpr int flybyApproach = 5000;		// msec from the start of the test flight to its nearest point, and from there to the end

	struct Flyby
	{
		Vec3	nearest;
		Vec3	velocity;
		int		start;
		bool	on;
	};
	Flyby flyby;

	bool cheats( const char* usage, int arguments )
	{
		if( CvarSystem::variableIntegerValue( "sv_cheats" ) && CommandSystem::argc() >= arguments )
			return true;
		Common::printf( "%s needs cheats (devmap)\n", usage );
		return false;
	}

	float argument( int number )
	{
		return static_cast<float>( atof( CGame::argv( number ) ) );
	}
}

void CGame::devBlast_f()
{
	if( !cheats( "dev_blast <metres>", 2 ) )
		return;
	Vec3 origin, up( 0, 0, 1 );
	VectorMA( cg.refdef.vieworg, argument( 1 ) * UNITS_PER_METRE, cg.refdef.viewaxis[0], origin );
	Common::printf( "DEVBLAST %s m, time %d\n", CGame::argv( 1 ), cg.time );
	CGame::missileHitWall( WI_MK82, 0, origin, up, IMPACTSOUND_DEFAULT, {} );
}

void CGame::devFlyby_f()
{
	if( !cheats( "dev_flyby <metres ahead> <metres above> <units a second>", 4 ) )
		return;
	VectorMA( cg.refdef.vieworg, argument( 1 ) * UNITS_PER_METRE, cg.refdef.viewaxis[0], flyby.nearest );
	flyby.nearest[2] += argument( 2 ) * UNITS_PER_METRE;
	VectorScale( cg.refdef.viewaxis[1], -argument( 3 ), flyby.velocity );
	flyby.start = cg.time;
	flyby.on = true;
	Common::printf( "DEVFLYBY nearest at time %d\n", cg.time + flybyApproach );
}

void CGame::addDevFlyby()
{
	if( !flyby.on )
		return;
	const int along = cg.time - flyby.start - flybyApproach;
	if( along > flybyApproach || along < -flybyApproach )
	{
		flyby.on = false;
		return;
	}
	Vec3 origin;
	VectorMA( flyby.nearest, along * 0.001f, flyby.velocity, origin );
	SoundSystem::addEngineSound( ENTITYNUM_WORLD, origin, flyby.velocity, cgs.media.engineJetAB );
}

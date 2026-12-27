#include "rocketaim.h"
#include "envelope.h"
#include "../team/team.h"
#include <algorithm>

namespace
{
	// share of the blast radius, smaller above as those rockets fly past
	constexpr float BESIDE = 0.5f, OVER = 0.2f;

	Vec3 aimPoint( const GameEntity* ent, int weapon, const GameEntity* target )
	{
		const Vec3 middle = lockPoint( target ), apart = middle - Vec3( ent->r.currentOrigin );
		Vec3 nose;
		AngleVectors( ent->client_->ps_.vehicleAngles, nose, nullptr, nullptr );
		const float carried = DotProduct( ent->client_->ps_.velocity, nose );
		const float seconds = MissileFlight::launched( weapon, carried ).timeToMeet( apart, target->client_->ps_.velocity, availableWeapons[weapon].fuelrange );
		return seconds < MissileFlight::NEVER ? middle + Vec3( target->client_->ps_.velocity ) * seconds : middle;
	}
}

bool RocketAim::ready( const Bots::Mind& c )
{
	const int weapon = c.veh.weapons[c.ps.weaponNum];
	if( !weapon || availableWeapons[weapon].type != WT_ROCKET || c.ps.ammo[c.ps.weaponNum] <= 0 || !c.sense.enemy || !c.sense.enemyVisible )
		return false;
	// wait for the others
	const BotTeam::Assignment& job = BotTeam::of( c.ent->s.number );
	if( job.flank && theLevel.time_ < job.goTime )
		return false;
	return Envelope::of( weapon ).reaches( Distance( c.ent->r.currentOrigin, c.sense.enemy->r.currentOrigin ), c.sense.enemyAir );
}

Vec3 RocketAim::anglesFor( const GameEntity* ent, int weapon, const GameEntity* target )
{
	const Vec3 way = aimPoint( ent, weapon, target ) - Vec3( ent->r.currentOrigin );
	Vec3 angles;
	vectoangles( way, angles );
	angles[PITCH] = AngleSubtract( angles[PITCH], 0 );
	return angles;
}

bool RocketAim::onTarget( const GameEntity* ent, int weapon, const GameEntity* target, float sloppy )
{
	const Vec3 way = aimPoint( ent, weapon, target ) - Vec3( ent->r.currentOrigin );
	Vec3 nose;
	AngleVectors( ent->client_->ps_.vehicleAngles, nose, nullptr, nullptr );
	const float along = DotProduct( way, nose );
	if( along <= 0.0f )
		return false;
	const Vec3 off = nose * along - way;
	const float blast = static_cast<float>( availableWeapons[weapon].damageRadius );
	const float halfWidth = std::min( target->r.maxs[0] - target->r.mins[0], target->r.maxs[1] - target->r.mins[1] ) * 0.5f;
	const float halfHeight = ( target->r.maxs[2] - target->r.mins[2] ) * 0.5f;
	return sqrtf( off[0] * off[0] + off[1] * off[1] ) <= ( halfWidth + blast * BESIDE ) * sloppy && fabsf( off[2] ) <= ( halfHeight + blast * OVER ) * sloppy;
}

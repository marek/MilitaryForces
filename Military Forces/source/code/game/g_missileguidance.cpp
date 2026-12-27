#include "g_missileguidance.h"
#include "g_level.h"
#include <algorithm>
#include <cmath>

namespace
{
	constexpr float TRACK_DELAY = 0.8f;		// seconds for the guidance to pick up most of a change of the target's course
	constexpr float CONE_MARGIN = 0.05f;	// margin to the edge of the seeker's cone, as a cosine

	std::optional<Vec3> toMeeting( const MissileFlight::State& missile, const Vec3& apart, const Vec3& velocity, int guidance )
	{
		const float seconds = missile.timeToMeet( apart, velocity, guidance );
		if( seconds >= MissileFlight::NEVER )
			return {};
		return apart + velocity * seconds;
	}
}

bool MissileGuidance::leads( int weapon )
{
	return ( availableWeapons[weapon].flags & WF_LEADS_TARGET ) != 0;
}

Vec3 MissileGuidance::velocityOf( const GameEntity* target )
{
	Vec3 velocity;
	if( target->client_ )
		VectorCopy( target->client_->ps_.velocity, velocity );
	else
		GameShared::evaluateTrajectoryDelta( &target->s.pos, theLevel.time_, velocity );
	return velocity;
}

std::optional<Vec3> MissileGuidance::launchDirection( const GameEntity* launcher, const Vec3& start, int weapon, const GameEntity* target )
{
	const completeWeaponData_t& data = availableWeapons[weapon];
	Vec3 sight = lockPoint( target ) - start;
	const std::optional<Vec3> meeting = toMeeting( MissileFlight::launched( weapon, 0.0f ), sight, velocityOf( target ), data.fuelrange );
	if( !meeting )
		return {};
	trace_t tr;
	GameHost::trace( &tr, start, nullptr, nullptr, start + *meeting, launcher->s.number, MASK_SOLID, false );
	if( tr.fraction < 1.0f )
		return {};
	Vec3 way = *meeting;
	VectorNormalize( way );
	VectorNormalize( sight );
	if( DotProduct( way, sight ) < data.followcone + CONE_MARGIN )
		return {};
	return way;
}

std::optional<Vec3> MissileGuidance::nearestPass( const Vec3& apart, const Vec3& moved )
{
	// 0 or less = the missile is still closing in
	const float flown = DotProduct( moved, moved ), ago = flown > 0.0f ? -DotProduct( apart, moved ) / flown : 0.0f;
	if( ago <= 0.0f )
		return {};
	return moved * -std::min( ago, 1.0f );
}

Vec3 MissileGuidance::courseTo( GameEntity* missile )
{
	const float seconds = ( theLevel.time_ - missile->s.pos.trTime ) * 0.001f, known = 1.0f - expf( -seconds / TRACK_DELAY );
	missile->trackedVelocity_ = missile->trackedVelocity_ + ( velocityOf( missile->tracktarget_ ) - missile->trackedVelocity_ ) * known;
	const Vec3 apart = lockPoint( missile->tracktarget_ ) - Vec3( missile->r.currentOrigin );
	Vec3 way = toMeeting( MissileFlight::stateOf( missile->s.pos, theLevel.time_ ), apart, missile->trackedVelocity_,
		static_cast<int>( missile->wait_ ) - theLevel.time_ ).value_or( apart );
	VectorNormalize( way );
	return way;
}

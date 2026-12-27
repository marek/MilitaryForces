#include "cg_casings.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	constexpr float unitsPerMetre = 4.35f;
	constexpr float gravity = 9.81f * unitsPerMetre;		// units per second squared (the game's own gravity is too strong for casings)
	constexpr float throwSide = 2.0f * unitsPerMetre;		// speed away from the side of the gun, in units per second
	constexpr float throwUp = 1.2f * unitsPerMetre;			// upward speed, in units per second
	constexpr float throwBack = 0.6f * unitsPerMetre;		// backward speed, in units per second

	constexpr float airDrag = 0.035f / unitsPerMetre;		// air drag: fraction of its speed a casing loses per unit of travel

	constexpr float drawnLarger = 1.25f;					// casings are drawn this much larger than real size, which is too small to see

	// Where a casing appears: outside the gun and outside the hull of every vehicle with a gun
	constexpr float onFootBehind = 12.0f;					// LQM: distance from the muzzle back to the breech, in real casing lengths
	constexpr float onFootAside = 0.04f * unitsPerMetre;	// LQM: distance sideways from the barrel, in units
	constexpr float vehicleBehind = 0.8f * unitsPerMetre;	// vehicle: distance back from the muzzle, in units
	constexpr float coaxialBehind = 0.2f * unitsPerMetre;	// machine gun beside a tank's main gun: farther back is inside the armour
	constexpr float planeAhead = 0.2f * unitsPerMetre;		// plane: distance ahead of the muzzle, because the gun sits inside the nose or wing
	constexpr float vehicleAside = 0.35f * unitsPerMetre;	// vehicle and plane: distance sideways from the muzzle, in units

	constexpr float keptAlong = 0.35f;						// fraction of the speed along the surface that is left after a bounce
	constexpr float keptOutLeast = 0.25f, keptOutMore = 0.15f;	// fraction of the speed off the surface left after a bounce: least / random extra
	constexpr float highestHop = 3.0f * unitsPerMetre;		// top speed after a bounce, in units per second
	constexpr float leastHop = 0.6f * unitsPerMetre;		// a casing that bounces slower than this comes to rest, in units per second
	constexpr float flattest = 0.5f;						// a surface with a normal z above this counts as ground, others as walls
	constexpr float tumbleLeast = 500.0f, tumbleMore = 900.0f, twist = 300.0f;	// spin in degrees per second: least / random extra / most around the other axes
	constexpr float topple = 0.05f;							// seconds a casing takes to tip over from standing to lying flat
	constexpr float flatEnough = 0.004f;					// sine of the tilt below which it counts as lying flat
	constexpr float shortOf = 0.125f;						// a trace stops this many units before the surface it hits
	constexpr float sunk = 2.4f;							// how deep a casing sinks into the ground before it is removed, in casing radii
	constexpr float farthest = 2500.0f;						// view distance beyond which no casing is made, in casing lengths

	struct Model
	{
		const char*	name;
		qhandle_t	handle = 0;
		float		length = 1.0f, radius = 0.0f;			// size of the model file, in units
	};
	Model models[] = { { "models/weapons/casing/rifle.md3" }, { "models/weapons/casing/cannon.md3" } };

	struct Shot
	{
		int		weapon = 0;									// weapon index, 0 = no shot in this frame
		bool	main = false;								// fired by the main gun
		bool	thrown = false;								// its casing is already made
	};
	std::array<Shot, MAX_CLIENTS> shots;
	bool anyShot = false;

	const Model& modelOf( int weapon )
	{
		return models[availableWeapons[weapon].caseShape == SpentCase::Cannon ? 1 : 0];
	}

	float realLength( int weapon )
	{
		return availableWeapons[weapon].caseLength * 0.001f * unitsPerMetre;
	}

	bool onFoot( int vehicle )
	{
		return availableVehicles[vehicle].cat & CAT_LQM;
	}

	bool besideMainGun( int vehicle, int weapon )
	{
		if( availableWeapons[weapon].caseShape != SpentCase::Rifle )
			return false;
		return std::any_of( std::begin( availableVehicles[vehicle].weapons ), std::end( availableVehicles[vehicle].weapons ),
			[]( int other ) { return availableWeapons[other].type == WT_BALLISTICGUN; } );
	}

	float reach( const LocalEntity& one, const Vec3& direction )
	{
		const float lean = std::min( fabsf( Vec3( one.refEntity.axis[0] ).normalized().dot( direction ) ), 1.0f );
		return lean * one.halfLength + sqrtf( 1.0f - lean * lean ) * one.radius;
	}

	float speedLeft( const Vec3& start, float seconds ) { return 1.0f / ( 1.0f + airDrag * start.length() * seconds ); }
	float wayLeft( const Vec3& start, float seconds )
	{
		const float held = airDrag * start.length() * seconds;
		return held > 0.0001f ? logf( 1.0f + held ) / held : 1.0f;
	}

	float spin()
	{
		const float speed = tumbleLeast + random() * tumbleMore;
		return crandom() < 0 ? -speed : speed;
	}

	void setAxis( LocalEntity& one )
	{
		Vec3 angles;
		GameShared::evaluateTrajectory( &one.angles, cg.time, angles );
		AnglesToAxis( angles, one.refEntity.axis );
		for( vec3_t& axis : one.refEntity.axis )
			VectorScale( axis, one.scale, axis );
	}

	void launch( const Vec3& origin, const Vec3& carried, const Vec3& forward, const Vec3& side, const Vec3& up, int weapon )
	{
		const Model& model = modelOf( weapon );
		const float length = realLength( weapon ) * drawnLarger;
		if( length <= 0.0f || !model.handle || Distance( origin, cg.refdef.vieworg ) > farthest * length )
			return;
		LocalEntity* le = CGame::allocLocalEntity();
		le->leType = LE_CASING;
		le->leFlags = LEF_TUMBLE;
		le->startTime = cg.time;
		le->endTime = cg.time + cg_casingTime.integer * 1000;
		le->scale = length / model.length;
		le->halfLength = length * 0.5f;
		le->radius = model.radius * le->scale;
		le->pos.trType = TR_GRAVITY;
		le->pos.trTime = cg.time;
		VectorCopy( origin, le->pos.trBase );
		const Vec3 velocity = carried + side * ( throwSide * ( 0.7f + random() * 0.6f ) ) + up * ( throwUp * ( 0.5f + random() ) )
			- forward * ( throwBack * ( random() + random() - 0.5f ) );
		VectorCopy( velocity, le->pos.trDelta );
		vectoangles( forward, le->angles.trBase );
		le->angles.trType = TR_LINEAR;
		le->angles.trTime = cg.time;
		VectorSet( le->angles.trDelta, crandom() * twist, spin(), crandom() * twist );

		refEntity_t& re = le->refEntity;
		re.hModel = model.handle;
		re.nonNormalizedAxes = true;
		re.renderfx = RF_NOSHADOW;				// a casing is too small for a visible shadow
		VectorCopy( origin, re.origin );
		setAxis( *le );
	}

	bool throws( int weapon )
	{
		return cg_casingTime.integer > 0 && weapon > 0 && weapon < bg_numberOfWeapons && availableWeapons[weapon].caseShape != SpentCase::None;
	}

	void lie( LocalEntity& one )
	{
		refEntity_t& re = one.refEntity;
		const float halfLength = one.halfLength;
		Vec3 along = Vec3( re.axis[0] ).normalized();
		float lean = along.dot( one.ground );
		if( any( one.leFlags & LEF_TUMBLE ) )
		{
			Vec3 flat = ( along - one.ground * lean ).normalized();
			if( flat.lengthSquared() < 0.5f )
				flat = Vec3( re.axis[1] ).normalized();
			lean *= expf( -cg.frametime * 0.001f / topple );
			if( fabsf( lean ) < flatEnough )
			{
				lean = 0.0f;
				one.leFlags = leFlag_t{};
			}
			along = flat * sqrtf( 1.0f - lean * lean ) + one.ground * lean;
			const Vec3 left = one.ground.cross( flat ), up = along.cross( left );
			VectorScale( along, one.scale, re.axis[0] );
			VectorScale( left, one.scale, re.axis[1] );
			VectorScale( up, one.scale, re.axis[2] );
		}
		const float height = fabsf( lean ) * halfLength + sqrtf( 1.0f - lean * lean ) * one.radius;
		const Vec3 lies = Vec3( one.pos.trBase ) + one.ground * height;
		VectorCopy( lies, re.origin );
		const int left = one.endTime - cg.time;
		if( left < SINK_TIME )
		{
			// take the light above the ground, because the sinking casing itself is below it
			VectorCopy( lies, re.lightingOrigin );
			re.renderfx |= RF_LIGHTING_ORIGIN;
			VectorMA( re.origin, -sunk * one.radius * ( 1.0f - static_cast<float>( left ) / SINK_TIME ), one.ground, re.origin );
		}
		refExport.AddRefEntityToScene( &re );
	}

	void bounce( LocalEntity& one, const trace_t& hit, const Vec3& velocity )
	{
		const Vec3 normal( hit.plane.normal );
		const float into = velocity.dot( normal );
		const float out = std::min( -into * ( keptOutLeast + random() * keptOutMore ), highestHop );
		one.pos.trTime = cg.time;
		if( normal[2] > flattest && out < leastHop )
		{
			one.pos.trType = TR_STATIONARY;
			one.ground = normal;
			VectorMA( hit.endpos, -shortOf, normal, one.pos.trBase );		// the trace stops short of the surface, so move onto it
			return;
		}
		const Vec3 from = normal[2] > flattest ? Vec3( hit.endpos ) + Vec3( 0.0f, 0.0f, reach( one, Vec3( 0.0f, 0.0f, 1.0f ) ) ) : Vec3( one.refEntity.origin );
		Vec3 along = ( velocity - normal * into ) * keptAlong;
		const float speed = along.length();
		if( speed > highestHop )
			along *= highestHop / speed;
		const Vec3 on = along + normal * out;
		VectorCopy( from, one.pos.trBase );
		VectorCopy( on, one.pos.trDelta );
		VectorCopy( from, one.refEntity.origin );
		GameShared::evaluateTrajectory( &one.angles, cg.time, one.angles.trBase );
		one.angles.trTime = cg.time;
		VectorSet( one.angles.trDelta, spin() * 0.4f, spin() * 0.6f, crandom() * twist );
	}
}

void Casings::registerMedia()
{
	for( Model& model : models )
	{
		model.handle = refExport.RegisterModel( model.name );
		Vec3 mins, maxs;
		refExport.ModelBounds( model.handle, mins, maxs );
		model.length = std::max( maxs[0] - mins[0], 0.01f );
		model.radius = maxs[2];
	}
}

void Casings::clear()
{
	shots = {};
	anyShot = false;
}

void Casings::fired( const ClientEntity& shooter, bool main, int weapon )
{
	const int client = shooter.currentState.clientNum;
	if( !throws( weapon ) || client < 0 || client >= MAX_CLIENTS )
		return;
	const int vehicle = cgs.clientinfo[client].vehicle;
	if( vehicle < 0 || vehicle >= bg_numberOfVehicles )
		return;
	if( main || !( availableVehicles[vehicle].flags & VF_GUNSTATIONS ) )
	{
		shots[client] = { weapon, main, false };
		anyShot = true;
		return;
	}
	Vec3 forward, right, up;
	AngleVectors( shooter.lerpAngles, forward, right, up );
	const unsigned bearing = static_cast<unsigned>( shooter.stationsFired );
	unsigned bit = 1;
	for( const GunStation& station : VehicleData::gunStations( vehicle ) )
	{
		if( bearing & bit )
		{
			const Vec3 side = crandom() > 0 ? right : -right;
			launch( shooter.lerpOrigin + forward * station.forward + right * station.right + up * station.up + side * vehicleAside,
				Vec3( shooter.currentState.pos.trDelta ), forward, side, up, weapon );
		}
		bit <<= 1;
	}
}

void Casings::atMuzzle( int entity, int weapon, const refEntity_t* flashes, int count )
{
	if( !anyShot || entity < 0 || entity >= MAX_CLIENTS || count < 1 || shots[entity].weapon != weapon )
		return;
	Shot& shot = shots[entity];
	shot.thrown = true;
	const int vehicle = cgs.clientinfo[entity].vehicle;
	const ClientEntity& shooter = entity == cg.snap->ps.clientNum ? cg.predictedPlayerEntity : cg_entities[entity];
	const Vec3 carried( shooter.currentState.pos.trDelta );
	if( availableVehicles[vehicle].cat & CAT_PLANE )
	{
		const refEntity_t& flash = flashes[std::min( static_cast<int>( random() * count ), count - 1 )];
		const Vec3 forward = Vec3( flash.axis[0] ).normalized(), up = Vec3( flash.axis[2] ).normalized();
		Vec3 side = Vec3( flash.origin ) - shooter.lerpOrigin;
		side = ( side - forward * side.dot( forward ) ).normalized();
		if( side.lengthSquared() < 0.5f )
			side = -up;
		launch( Vec3( flash.origin ) + forward * planeAhead + side * vehicleAside, carried, forward, side, up, weapon );
		return;
	}
	const Vec3 right = -Vec3( flashes[0].axis[1] ).normalized();
	const refEntity_t& flash = *std::max_element( flashes, flashes + count, [&right]( const refEntity_t& a, const refEntity_t& b )
		{ return right.dot( Vec3( a.origin ) ) < right.dot( Vec3( b.origin ) ); } );
	const Vec3 forward = Vec3( flash.axis[0] ).normalized(), up = Vec3( flash.axis[2] ).normalized();
	const float behind = onFoot( vehicle ) ? onFootBehind * realLength( weapon ) : besideMainGun( vehicle, weapon ) ? coaxialBehind : vehicleBehind;
	launch( Vec3( flash.origin ) - forward * behind + right * ( onFoot( vehicle ) ? onFootAside : vehicleAside ), carried, forward, right, up, weapon );
}

void Casings::fromUnseen()
{
	if( !anyShot )
		return;
	for( int client = 0; client < MAX_CLIENTS; client++ )
	{
		const Shot shot = shots[client];
		shots[client] = {};
		if( !shot.weapon || shot.thrown )
			continue;
		const ClientEntity& shooter = client == cg.snap->ps.clientNum ? cg.predictedPlayerEntity : cg_entities[client];
		const int vehicle = cgs.clientinfo[client].vehicle;
		const completeVehicleData_t& veh = availableVehicles[vehicle];
		Vec3 forward, right, up;
		AngleVectors( shooter.lerpAngles, forward, right, up );
		const Vec3 carried( shooter.currentState.pos.trDelta );
		if( shot.main && ( veh.flags & VF_DOORGUNS ) )
		{
			float aim = shooter.lerpAngles2[ROLL];
			if( aim > 180 )
				aim -= 360;
			for( const bool leftGun : { false, true } )
			{
				const Vec3 side = leftGun ? -right : right;
				if( doorGunBears( leftGun, aim ) )
					launch( shooter.lerpOrigin + forward * DOORGUN_FORWARD + side * ( DOORGUN_SIDE + vehicleAside ) + up * DOORGUN_UP, carried, forward, side, up, shot.weapon );
			}
			continue;
		}
		const Vec3 side = veh.gunoffset[1] < 0 ? -right : right;
		launch( shooter.lerpOrigin + forward * veh.gunoffset[0] + right * veh.gunoffset[1] + up * veh.gunoffset[2] + side * ( onFoot( vehicle ) ? onFootAside : vehicleAside ),
			carried, forward, side, up, shot.weapon );
	}
	anyShot = false;
}

void Casings::move( LocalEntity& one )
{
	if( cg.drawingMFD )
		return;
	if( one.pos.trType == TR_STATIONARY )
	{
		lie( one );
		return;
	}
	const float seconds = ( cg.time - one.pos.trTime ) * 0.001f;
	const Vec3 start( one.pos.trDelta );
	Vec3 to = Vec3( one.pos.trBase ) + start * ( seconds * wayLeft( start, seconds ) );
	to[2] -= 0.5f * gravity * seconds * seconds;

	const Vec3 flies = start * speedLeft( start, seconds );
	const float falling = flies[2] - gravity * seconds;
	Vec3 end = to;
	if( falling < 0.0f )
		end[2] -= reach( one, Vec3( 0.0f, 0.0f, 1.0f ) );
	trace_t hit;
	CGame::trace( &hit, one.refEntity.origin, nullptr, nullptr, end, -1, CONTENTS_SOLID );
	if( hit.startsolid )
	{
		one.freeLocalEntity();
		return;
	}
	if( hit.fraction < 1.0f )
	{
		if( CollisionModel::pointContents( hit.endpos, 0 ) & CONTENTS_NODROP )
		{
			one.freeLocalEntity();
			return;
		}
		bounce( one, hit, Vec3( flies[0], flies[1], falling ) );
	}
	else
		VectorCopy( to, one.refEntity.origin );
	if( one.pos.trType == TR_STATIONARY )
	{
		lie( one );
		return;
	}
	setAxis( one );
	refExport.AddRefEntityToScene( &one.refEntity );
}

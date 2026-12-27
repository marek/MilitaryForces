#include "cg_local.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace
{
	enum class Drive { Road, Turbine, Propeller, Jet, Rotor };

	struct EngineProfile
	{
		Drive		drive;
		float		idle;			// engine speed at rest, as a fraction of its highest
		float		idleAt, runAt, loadAt;	// engine speeds at which the idle, run and load loops were made
		float		full;			// engine speed at full throttle, Drive::Road only
		float		spinUp, runDown;		// time constants in seconds for engine speed going up / down
		float		level;			// volume of the whole engine sound, 1 = a tank
		float		bend;			// limits how far the pitch of the loops is shifted, 0 = no limit
		float		held = 1.40f;	// loudness while full throttle holds a steady speed, Drive::Road only (1.80 at full load)
	};

	constexpr EngineProfile profiles[] =
	{
		{},
		//						idle   at: idle run  load  full   up     down   level  bend
		{ Drive::Turbine,	0.55f, 0.55f, 0.85f, 0.85f, 1.00f, 0.55f, 1.10f, 1.00f, 0.00f },	// GasTurbine
		{ Drive::Road,		0.38f, 0.38f, 0.75f, 0.70f, 0.80f, 0.85f, 0.85f, 1.00f, 0.00f },	// TankDiesel
		{ Drive::Road,		0.33f, 0.33f, 0.75f, 0.70f, 0.64f, 0.85f, 0.85f, 1.00f, 0.15f },	// HeavyDiesel
		{ Drive::Road,		0.59f, 0.59f, 0.91f, 0.91f, 0.82f, 0.60f, 0.75f, 1.00f, 0.00f, 1.66f },	// LightDiesel
		{ Drive::Road,		0.20f, 0.20f, 0.65f, 0.60f, 1.00f, 0.60f, 0.75f, 1.00f, 0.15f },	// PetrolV8
		{ Drive::Road,		0.24f, 0.24f, 0.88f, 0.80f, 0.85f, 0.60f, 0.75f, 1.10f, 0.00f },	// FlatFour
		{ Drive::Road,		0.25f, 0.25f, 0.70f, 0.65f, 0.64f, 0.85f, 0.85f, 1.00f, 0.15f, 1.56f },	// TankPetrol
		{ Drive::Road,		0.28f, 0.28f, 0.80f, 0.75f, 1.00f, 0.85f, 1.00f, 1.00f, 0.15f },	// BoatDiesel
		{ Drive::Propeller,	0.45f, 0.45f, 0.85f, 1.00f, 1.00f, 0.35f, 0.70f, 1.45f, 0.15f },	// Rotary
		{ Drive::Propeller,	0.30f, 0.30f, 0.80f, 1.00f, 1.00f, 0.45f, 0.80f, 1.45f, 0.15f },	// InlineAero
		{ Drive::Propeller,	0.30f, 0.30f, 0.80f, 1.00f, 1.00f, 0.45f, 0.80f, 1.45f, 0.15f },	// RadialAero
		{ Drive::Propeller,	0.30f, 0.30f, 0.80f, 1.00f, 1.00f, 0.60f, 1.00f, 2.45f, 0.15f },	// RadialFour
		{ Drive::Jet,		0.62f, 0.62f, 0.95f, 1.00f, 1.00f, 0.70f, 1.10f, 1.05f, 0.15f },	// JetFighter
		{ Drive::Jet,		0.55f, 0.55f, 0.95f, 1.00f, 1.00f, 0.50f, 0.90f, 1.05f, 0.15f },	// JetLight
		{ Drive::Jet,		0.60f, 0.60f, 0.95f, 1.00f, 1.00f, 0.90f, 1.30f, 1.00f, 0.15f },	// JetAttack
		{ Drive::Jet,		0.60f, 0.60f, 0.95f, 1.00f, 1.00f, 1.00f, 1.50f, 1.00f, 0.15f },	// JetBomber
		{ Drive::Jet,		0.62f, 0.62f, 0.95f, 1.00f, 1.00f, 0.70f, 1.10f, 1.05f, 0.15f },	// JetClassic
		{ Drive::Rotor,		0.80f, 0.90f, 1.00f, 1.00f, 1.00f, 1.20f, 2.50f, 0.56f, 0.00f },	// RotorTwoBlade
		{ Drive::Rotor,		0.80f, 0.90f, 1.00f, 1.00f, 1.00f, 1.40f, 2.50f, 0.51f, 0.00f },	// RotorFiveBlade
		{ Drive::Rotor,		0.80f, 0.90f, 1.00f, 1.00f, 1.00f, 1.00f, 2.00f, 0.57f, 0.00f },	// RotorQuiet
	};
	static_assert( std::size( profiles ) == static_cast<size_t>( EngineKind::Count ) );

	// One sound channel each. The idle channel also plays tracks, tyres or propeller once the idle loop is silent
	enum Layer { LAYER_IDLE, LAYER_RUN, LAYER_LOAD };

	struct EngineLoops
	{
		sfxHandle_t	idle, run, load;		// 0 = no such file
		sfxHandle_t	propeller;				// sound of the propeller blades, without the engine
	};
	EngineLoops loops[std::size( profiles )];
	sfxHandle_t trackLoop, tyreLoop, burnerThump;

	struct EngineState
	{
		int		vehicle, time;
		float	revs, load;
		float	running;		// volume of the track, tyre or propeller loop, fades in from 0 when the idle channel is free
		bool	burning;
	};
	EngineState engines[MAX_GENTITIES];

	// time constants in seconds: load goes up / goes down at a steady speed / goes down with the throttle released
	constexpr float loadUp = 0.09f, loadEase = 0.70f, loadDrop = 0.18f;
	constexpr float turbineDrop = 0.90f, turbineCoast = 1.80f;	// turbine with the throttle released: seconds for the load / the engine speed to fall
	// an engine pulls hard up to this fraction of the top speed / range over which that eases off
	constexpr float levelSpeed = 0.78f, pullRange = 0.25f;
	constexpr float heldLoad = 0.30f;		// engine load while full throttle holds a steady speed, 0 to 1
	constexpr float roadEase = 0.30f, roadDrop = 0.06f;	// as loadEase and loadDrop, for Drive::Road
	constexpr float nearRange = 450.0f, farRange = 750.0f;	// between these distances the sound fades over to the run loop alone, in units
	constexpr int forgotten = 500;			// msec out of sight after which an engine starts at its current speed, without revving up
	constexpr float runningIn = 0.25f;		// seconds for the track, tyre or propeller loop to fade in
	constexpr float idleFastest = 1.6f;		// highest pitch of the idle loop, sounds bad above this
	constexpr float silent = 0.02f;			// loops below this volume are not played

	float smooth( float low, float high, float x )
	{
		const float t = std::clamp( ( x - low ) / ( high - low ), 0.0f, 1.0f );
		return t * t * ( 3 - 2 * t );
	}

	float share( float dt, float tau )
	{
		return 1 - expf( -dt / tau );
	}

	struct Demand { float revs, load; };

	float pullOf( float throttle, float asked, float speed )
	{
		const float holding = heldLoad * asked;
		return throttle > 0 ? holding + ( 1 - holding ) * std::clamp( ( asked * levelSpeed - speed ) / pullRange, 0.0f, 1.0f ) : 0.0f;
	}

	// road vehicles have no gears in this game, so the engine speed only follows the throttle
	Demand driving( const EngineProfile& engine, const EngineState& state, float throttle, float asked, float speed, bool fresh )
	{
		constexpr float arrived = 0.12f, easing = 0.06f;	// part of the speed-up still to go when the load starts to drop / range over which it drops
		constexpr float heldBack = 0.60f;	// below this fraction of the wanted speed the engine is under load, for example on a hill
		if( throttle <= 0 )
			return { engine.idle, 0.0f };
		const float goal = engine.idle + ( engine.full - engine.idle ) * asked;
		const float climbing = fresh ? 0.0f : ( ( goal - state.revs ) / ( engine.full - engine.idle ) - arrived ) / easing;
		const float slowed = ( asked * heldBack - speed ) / pullRange;
		const float holding = heldLoad * asked;
		return { goal, holding + ( 1 - holding ) * std::clamp( std::max( climbing, slowed ), 0.0f, 1.0f ) };
	}

	Demand demandOf( const EngineProfile& engine, const EngineState& state, const BasicDrawInfo_t& info, const completeVehicleData_t& veh, bool fresh )
	{
		const float top = std::max( 1.0f, veh.maxspeed * ( ( veh.cat & CAT_GROUND ) ? GROUND_SPEED_SCALE : 1.0f ) );
		const float speed = std::clamp( info.speed / top, 0.0f, 1.2f );
		// throttle above full means reverse, descend or afterburner
		const int full = std::max( 1, engine.drive == Drive::Jet ? static_cast<int>( MF_THROTTLE_MILITARY ) : veh.maxthrottle );
		const float over = static_cast<float>( std::max( 0, info.throttle - full ) ) / full;
		const float throttle = std::clamp( static_cast<float>( info.throttle ) / full, 0.0f, 1.0f );
		switch( engine.drive )
		{
		case Drive::Road:
			return driving( engine, state, throttle, over > 0 ? over : throttle, speed, fresh );
		case Drive::Turbine:
		{
			const float asked = over > 0 ? over : throttle;
			const float load = pullOf( throttle, asked, speed );
			return { engine.idle + ( 1 - engine.idle ) * std::max( load, 0.75f * std::min( speed, 1.0f ) ), load };
		}
		case Drive::Propeller:
			return { std::max( engine.idle + ( 1 - engine.idle ) * throttle, 0.55f * std::min( speed, 1.0f ) ), throttle * throttle * throttle };
		case Drive::Jet:
			return { engine.idle + ( 1 - engine.idle ) * throttle, over > 0 ? 1.0f : 0.0f };
		case Drive::Rotor:
		{
			const bool parked = ( info.ONOFF & OO_LANDED ) && throttle <= 0;
			const float bank = std::min( 1.0f, fabsf( AngleSubtract( info.angles[ROLL], 0 ) ) / 40.0f );
			const float load = parked ? 0.0f : std::clamp( ( over > 0 ? 0.35f : 0.15f + 0.65f * throttle ) + 0.35f * bank + 0.35f * speed * speed, 0.0f, 1.0f );
			return { parked ? engine.idle : 1.0f - 0.04f * load, load };
		}
		}
		return { engine.idle, 0 };
	}

	constexpr float steadyLoadVolume = 0.12f, letGoPart = 0.60f;	// volume of the load loop at full throttle and steady speed / of the run loop with the throttle released

	// volume of each loop, before the volume of the vehicle is applied
	struct Mix { float idle, run, load; };

	Mix mixOf( const EngineProfile& engine, const EngineState& state )
	{
		const float above = std::clamp( ( state.revs - engine.idle ) / ( 1 - engine.idle ), 0.0f, 1.0f );
		Mix mix;
		// square root, so the two loops together stay equally loud during the change
		const float up = smooth( 0.06f, 0.42f, above );
		mix.idle = sqrtf( 1 - up );
		if( engine.drive == Drive::Jet )
		{
			mix.run = 0.95f * smooth( 0.0f, 0.55f, above );
			mix.load = state.load;
			mix.run *= 1 - 0.35f * state.load;
			mix.idle *= 0.6f;
			return mix;
		}
		if( engine.drive == Drive::Rotor )
		{
			mix.idle = 0.75f * ( 1 - smooth( 0.1f, 0.9f, above ) );
			mix.run = 0.85f * smooth( 0.1f, 0.9f, above );
			mix.load = smooth( 0.15f, 1.0f, state.load );
			mix.run *= 1 - 0.3f * mix.load;
			return mix;
		}
		if( engine.drive == Drive::Road )
		{
			const float digging = smooth( 0.35f, 0.75f, state.load );
			const float driven = smooth( 0.0f, 0.20f, state.load );
			mix.load = driven * ( steadyLoadVolume + ( 1 - steadyLoadVolume ) * digging );
			mix.run = sqrtf( 1 - digging ) * ( driven + ( 1 - driven ) * sqrtf( up ) * letGoPart );
			mix.idle = ( 1 - driven );
			return mix;
		}
		mix.load = powf( state.load, 0.7f ) * ( 0.72f + 0.28f * above );
		mix.run = ( 0.42f + 0.33f * above ) * sqrtf( up ) * sqrtf( std::max( 0.0f, 1 - 0.8f * state.load ) );
		mix.idle *= 0.55f * sqrtf( std::max( 0.0f, 1 - state.load ) );
		return mix;
	}

	// perceived loudness of the loop files: idle / run / load / tracks, tyres or propeller
	constexpr float idleFileLoudness = 0.68f, runFileLoudness = 0.81f, loadFileLoudness = 1.21f, runningFileLoudness = 0.72f;

	float loudnessOf( const EngineProfile& engine, const EngineState& state )
	{
		if( engine.drive == Drive::Road )
		{
			constexpr float standing = 0.56f, rolling = 0.76f, digging = 1.80f;	// loudness at idle / rolling with the throttle released / under full load
			const float above = std::clamp( ( state.revs - engine.idle ) / ( engine.full - engine.idle ), 0.0f, 1.0f );
			const float letGo = standing + ( rolling - standing ) * smooth( 0.1f, 1.0f, above );
			return letGo + ( engine.held - letGo ) * smooth( 0.0f, heldLoad, state.load ) + ( digging - engine.held ) * smooth( 0.35f, 0.80f, state.load );
		}
		constexpr float holding = 1.04f, pulled = 1.42f, easyLoad = 0.35f, fullLoad = 0.75f;	// loudness at a steady speed / under full load, and the loads where the rise to full load begins / ends
		const float idling = engine.drive == Drive::Turbine ? 0.56f : 0.74f;
		const float above = std::clamp( ( state.revs - engine.idle ) / ( 1 - engine.idle ), 0.0f, 1.0f );
		const float moving = std::max( smooth( 0.06f, 0.42f, above ), smooth( 0.0f, easyLoad, state.load ) );
		return idling + ( holding - idling ) * moving + ( pulled - holding ) * smooth( easyLoad, fullLoad, state.load );
	}

	sfxHandle_t commonLoop( const EngineProfile& engine, const BasicDrawInfo_t& info )
	{
		switch( engine.drive )
		{
		case Drive::Propeller:	return cgs.media.engineProp;
		case Drive::Jet:		return info.throttle > MF_THROTTLE_MILITARY ? cgs.media.engineJetAB : cgs.media.engineJet;
		case Drive::Rotor:		return cgs.media.engineHelo;
		default:				return cgs.media.engineTank;
		}
	}

	float commonPitch( const EngineProfile& engine, const EngineState& state )
	{
		constexpr float atRest = 0.5f, atSpeed = 1.5f;	// pitch of the common loop at idle / at full throttle
		return atRest + ( atSpeed - atRest ) * std::clamp( ( state.revs - engine.idle ) / ( engine.full - engine.idle ), 0.0f, 1.0f );
	}

	sfxHandle_t registerIfThere( const char* path )
	{
		return FileSystem::readFile( path, nullptr ) > 0 ? SoundSystem::registerSound( path, false ) : 0;
	}
}

void CGame::registerEngineSounds()
{
	std::fill( std::begin( engines ), std::end( engines ), EngineState{} );
	std::fill( std::begin( loops ), std::end( loops ), EngineLoops{} );
	for( int i = 0; i < bg_numberOfVehicles; i++ )
	{
		const int kind = static_cast<int>( availableVehicles[i].engineKind );
		if( !kind || loops[kind].idle || !( availableVehicles[i].gameset & cgs.gameset ) )
			continue;
		const char* name = engineType( availableVehicles[i].engineKind ).name;
		EngineLoops found;
		found.idle = registerIfThere( va( "sound/engines/%s_idle.wav", name ) );
		found.run = registerIfThere( va( "sound/engines/%s_run.wav", name ) );
		found.load = registerIfThere( va( "sound/engines/%s_load.wav", name ) );
		found.propeller = profiles[kind].drive == Drive::Propeller ? registerIfThere( va( "sound/engines/%s_propeller.wav", name ) ) : 0;
		if( found.idle && found.run )
			loops[kind] = found;
	}
	trackLoop = registerIfThere( "sound/engines/tracks.wav" );
	tyreLoop = registerIfThere( "sound/engines/tyres.wav" );
	burnerThump = registerIfThere( "sound/engines/burner_light.wav" );
}

// makes no sound in menus
void CGame::engineSound( const BasicDrawInfo_t& info )
{
	const completeVehicleData_t& veh = availableVehicles[info.vehicleIndex];
	const int kind = static_cast<int>( veh.engineKind );
	if( info.entityNum < 0 || info.entityNum >= MAX_GENTITIES || !kind )
		return;
	const EngineProfile& engine = profiles[kind];
	EngineState& state = engines[info.entityNum];

	const int passed = cg.time - state.time;
	const bool fresh = state.vehicle != info.vehicleIndex || passed < 0 || passed > forgotten || !state.time;
	if( fresh )
	{
		state = {};
		state.vehicle = info.vehicleIndex;
	}
	state.time = cg.time;

	const Demand want = demandOf( engine, state, info, veh, fresh );
	if( fresh )
	{
		state.revs = want.revs;
		state.load = want.load;
		state.burning = want.load > 0;
	}
	else
	{
		const float dt = passed * 0.001f;
		const bool coasting = engine.drive == Drive::Turbine && !info.throttle;
		const bool road = engine.drive == Drive::Road;
		state.revs += ( want.revs - state.revs ) * share( dt, want.revs > state.revs ? engine.spinUp : coasting ? turbineCoast : engine.runDown );
		state.load += ( want.load - state.load ) * share( dt, want.load > state.load ? loadUp : coasting ? turbineDrop : info.throttle ? road ? roadEase : loadEase : road ? roadDrop : loadDrop );
	}
	if( !loops[kind].idle )
	{
		if( engine.drive == Drive::Road || engine.drive == Drive::Turbine )
			SoundSystem::addLoopLayer( info.entityNum, LAYER_RUN, info.origin, info.velocity, commonLoop( engine, info ), commonPitch( engine, state ), 1.0f );
		else
			SoundSystem::addEngineSound( info.entityNum, info.origin, info.velocity, commonLoop( engine, info ) );
		return;
	}
	const float distance = Distance( info.origin, cg.refdef.vieworg );
	if( engine.drive == Drive::Jet )
	{
		if( want.load > 0 && !state.burning && burnerThump )
			SoundSystem::startSound( nullptr, info.entityNum, CHAN_BODY, burnerThump );
		state.burning = want.load > 0;
	}

	// slightly different pitch per vehicle, so a row of tanks does not sound like one
	const float own = 1 + 0.012f * ( info.entityNum * 7 % 5 - 2 );
	const auto bent = [&]( float pitch ) { return engine.bend > 0 ? expf( engine.bend * tanhf( logf( pitch ) / engine.bend ) ) : pitch; };
	const auto layer = [&]( int number, sfxHandle_t sfx, float pitch, float volume ) {
		if( sfx && volume > silent )
			SoundSystem::addLoopLayer( info.entityNum, number, info.origin, info.velocity, sfx, std::clamp( pitch * own, 0.4f, 2.2f ), volume * engine.level );
	};
	Mix mix = mixOf( engine, state );
	const float far = smooth( nearRange, farRange, distance );
	const float roadSpeed = info.speed / ( veh.maxspeed * GROUND_SPEED_SCALE );
	sfxHandle_t runningLoop = 0;
	float running = 0, runningPitch = 1;
	if( engine.drive == Drive::Propeller )
	{
		runningLoop = loops[kind].propeller;
		running = 0.45f * smooth( 0.2f, 1.0f, state.revs );
		runningPitch = 0.85f + 0.15f * state.revs;
	}
	else if( ( veh.cat & CAT_GROUND ) && ( info.ONOFF & OO_LANDED ) )
	{
		const bool wheels = veh.caps & HC_WHEELS;
		runningLoop = wheels ? tyreLoop : trackLoop;
		running = ( wheels ? 0.4f : 0.5f ) * smooth( 0.08f, 0.8f, roadSpeed );
		runningPitch = 0.75f + 0.35f * roadSpeed;
	}
	if( !runningLoop )
		running = 0;
	mix.idle *= 1 - far;
	mix.load *= 1 - far;
	mix.run += ( 1 - mix.run ) * far;
	running *= 1 - far;

	const bool idleHeard = mix.idle > silent;
	state.running = idleHeard ? 0 : state.running + ( running - state.running ) * share( passed * 0.001f, runningIn );
	const float parts[] = { mix.idle * idleFileLoudness, mix.run * runFileLoudness, mix.load * loadFileLoudness, state.running * runningFileLoudness };
	float power = 0;
	for( float part : parts )
		power += part * part;
	const float gain = loudnessOf( engine, state ) / sqrtf( std::max( power, 0.01f ) );
	mix.idle *= gain;
	mix.run *= gain;
	mix.load *= gain;
	if( idleHeard )
		layer( LAYER_IDLE, loops[kind].idle, std::min( bent( state.revs / engine.idleAt ), idleFastest ), mix.idle );
	else
		layer( LAYER_IDLE, runningLoop, runningPitch, state.running * gain );
	layer( LAYER_RUN, loops[kind].run, bent( state.revs / engine.runAt ), mix.run );
	layer( LAYER_LOAD, loops[kind].load, engine.drive == Drive::Jet ? 1.0f : bent( state.revs / engine.loadAt ), mix.load );
}

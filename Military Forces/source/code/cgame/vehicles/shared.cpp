#include "../cg_local.h"
#include "../cg_casings.h"
#include "../cg_wind.h"
#include <algorithm>
#include <ranges>
#include <string>

constexpr int MAX_TEAM_SKIN_MODELS = 2048;

static qhandle_t cg_teamSkins[2][MAX_TEAM_SKIN_MODELS];

// true if any detail level of the model exists, the most detailed one can be in an HD pack
static bool modelExists( const char *name )
{
	const std::string file = name;
	const std::string base = file.substr( 0, file.rfind( '.' ) );
	return OpenFile( name, FS_READ ) || std::ranges::any_of( std::views::iota( 1, MD3_MAX_LODS ),
		[&]( int level ) { return static_cast<bool>( OpenFile( ( base + "_" + std::to_string( level ) + ".md3" ).c_str(), FS_READ ) ); } );
}

qhandle_t CGame::registerVehiclePart( const char *name, bool expected )
{
	fileHandle_t f;

	if( !modelExists( name ) ) {
		if( expected )
			CGame::printf( "MFQ3 Warning: Unable to load model '%s'\n", name );
		return 0;
	}
	qhandle_t model = refExport.RegisterModel( name );
	if( model > 0 && model < MAX_TEAM_SKIN_MODELS ) {
		char skin[128];
		char base[128];
		Q_strncpyz( base, name, sizeof(base) );
		if( strlen( base ) > 4 ) base[strlen( base ) - 4] = 0;
		for( int t = 0; t < 2; ++t ) {
			Com_sprintf( skin, sizeof(skin), "%s_team%d.skin", base, t + 1 );
			cg_teamSkins[t][model] = 0;
			if( const OpenFile file( skin, FS_READ ); file ) {
				f = file.handle();
				cg_teamSkins[t][model] = refExport.RegisterSkin( skin );
			}
		}
	}
	return model;
}

int CGame::apparentTeam( int clientNum, int viewerTeam )
{
	const clientInfo_t& ci = cgs.clientinfo[clientNum];
	if( static_cast<int>( ci.team ) == viewerTeam )
		return viewerTeam;
	return ci.paintTeam && !ci.paintBlown ? ci.paintTeam : static_cast<int>( ci.team );
}

qhandle_t CGame::teamSkin( qhandle_t model, int team )
{
	if( team < 1 || team > 2 || model <= 0 || model >= MAX_TEAM_SKIN_MODELS ) 
		return 0;
	return cg_teamSkins[team - 1][model];
}

/*
===============
CGame::initShadows

Initialise all the shadow parameters for each vehicle
===============
*/

void CGame::initShadows( )
{
	qhandle_t customShadowShader = -1;
	float xRad = 0, yRad = 0;
	int vehicle = 0;

	// cache the vehicle's custom shadow shader (if we can find one - format is <modelName>Shadow, "like f-16Shadow")
	for( vehicle = 0; vehicle < bg_numberOfVehicles; vehicle++ )
	{
		// try to load a custom shader. An LQM consists of several models and has no shadow picture
		customShadowShader = (availableVehicles[ vehicle ].cat & CAT_LQM) ? 0 :
			refExport.RegisterShader( va( "%sShadow", availableVehicles[ vehicle ].modelName ) );
		
		// replace SHADOW_x fallback op. with the custom shader handle?
		if( customShadowShader )
		{
			availableVehicles[ vehicle ].shadowShader = customShadowShader;
		}
		else if( !(availableVehicles[ vehicle ].cat & CAT_LQM) && availableVehicles[ vehicle ].shadowShader == SHADOW_DEFAULT )
		{
			// default shadow of the category
			const int category = VehicleData::extractEnumFromId( vehicle, CAT_ANY ) - 1;
			if( category >= 0 && category < MF_MAX_CATEGORIES && cat_fileRef[ category ] )
			{
				cgs.media.shadowMarkShader[ category ] = refExport.RegisterShader( va( "%sshadow", cat_fileRef[ category ] ) );
			}
		}

		// setup default shadow size adjusters if none set
		if( availableVehicles[ vehicle ].shadowCoords[ SHC_XADJUST ] == 0 &&
			availableVehicles[ vehicle ].shadowCoords[ SHC_YADJUST ] == 0 )
		{
			// create x & y adjusters from the vehicle's bound box
			xRad = availableVehicles[ vehicle ].maxs[ 0 ];
			yRad = availableVehicles[ vehicle ].maxs[ 1 ];
			xRad -= availableVehicles[ vehicle ].mins[ 0 ];
			yRad -= availableVehicles[ vehicle ].mins[ 1 ];
			xRad *= 0.5f;
			yRad *= 0.5f;
			availableVehicles[ vehicle ].shadowCoords[ SHC_XADJUST ] = xRad;
			availableVehicles[ vehicle ].shadowCoords[ SHC_YADJUST ] = yRad;
		}

		// setup default shadow orientation modifiers/adjusters if none set
		// NOTE: will be set for all vehicles, but currently only used on flying ones
		
		// maximums
		if( availableVehicles[ vehicle ].shadowAdjusts[ SHO_PITCHMAX ] == 0 &&
			availableVehicles[ vehicle ].shadowAdjusts[ SHO_ROLLMAX ] == 0 )
		{
			availableVehicles[ vehicle ].shadowAdjusts[ SHO_PITCHMAX ] = 90.0f;
			availableVehicles[ vehicle ].shadowAdjusts[ SHO_ROLLMAX ] = 90.0f;
		}

		// modifiers
		if( availableVehicles[ vehicle ].shadowAdjusts[ SHO_PITCHMOD ] == 0 &&
			availableVehicles[ vehicle ].shadowAdjusts[ SHO_ROLLMOD ] == 0 )
		{
			availableVehicles[ vehicle ].shadowAdjusts[ SHO_PITCHMOD ] = 0.8f;
			availableVehicles[ vehicle ].shadowAdjusts[ SHO_ROLLMOD ] = 0.8f;
		}
	}
}

/*
===============
CGame::cacheVehicles
===============
*/

void CGame::cacheVehicles()
{
	int i;
	int total = bg_numberOfVehicles + bg_numberOfGroundInstallations;
	
	for( i = 0; i < bg_numberOfVehicles; i++ )
	{
		CGame::loadingStep( i, total );
		if( availableVehicles[i].gameset & cgs.gameset ) {
			CGame::loadingString(availableVehicles[i].descriptiveName, ": model");
			if( availableVehicles[i].cat & CAT_PLANE ) {
					CGame::cachePlane(i);
			}
			else if( availableVehicles[i].cat & CAT_GROUND ) {
					CGame::cacheGroundVehicle(i);
			}
			else if( availableVehicles[i].cat & CAT_HELO ) {
					CGame::cacheHelo(i);
			}
			else if( availableVehicles[i].cat & CAT_LQM ) {
					CGame::cacheLQM(i);
			}
			else if( availableVehicles[i].cat & CAT_BOAT ) {
					CGame::cacheBoat(i);
			}
			else {
				Common::error( ERR_DROP, "Invalid Vehicle type in CG_CacheVehicles (%d,%d)", 
					i, availableVehicles[i].cat );
			}
		}
	}
	for( i = 0; i < bg_numberOfGroundInstallations; i++ ) {
		CGame::loadingStep( bg_numberOfVehicles + i, total );
		if( availableGroundInstallations[i].gameset & cgs.gameset ) {
			CGame::loadingString(availableGroundInstallations[i].descriptiveName, ": model");
			CGame::cacheGroundInstallation(i);
		}
	}

}

/*
===============
CGame::registerVehicle

load the vehicle
===============
*/
void CGame::registerVehicle( clientInfo_t *ci )
{
//	Common::printf( "RegVehicle = %i\n" ,ci->vehicle);    
	if( availableVehicles[ci->vehicle].cat & CAT_PLANE ) {
		CGame::registerPlane(ci);
	}
	else if( availableVehicles[ci->vehicle].cat & CAT_GROUND ) {
		CGame::registerGroundVehicle(ci);
	}
	else if( availableVehicles[ci->vehicle].cat & CAT_HELO ) {
		CGame::registerHelo(ci);
	}
	else if( availableVehicles[ci->vehicle].cat & CAT_LQM ) {
		CGame::registerLQM(ci);
	}
	else if( availableVehicles[ci->vehicle].cat & CAT_BOAT ) {
		CGame::registerBoat(ci);
	}
	else
		Common::error( ERR_DROP, "Invalid vehicle type in register vehicle" );
}

int ClientEntity::loadoutVehicle()
{
	if( this->currentState.eType == ET_VEHICLE ) 
	{
		int clientNum = this->currentState.clientNum;
		if( clientNum < 0 || clientNum >= MAX_CLIENTS ) 
			return -1;
		return cgs.clientinfo[clientNum].vehicle;
	}
	if( this->currentState.eType == ET_MISC_VEHICLE && this->currentState.modelindex < 255 ) 
		return this->currentState.modelindex;
	return -1;
}

completeLoadout_t* ClientEntity::entityLoadout()
{
	int idx = this->loadoutVehicle();
	if( idx < 0 || idx >= bg_numberOfVehicles ) 
		return nullptr;

	int n = this->currentState.number;
	int key = ((idx + 1) << 1) | ((this->currentState.eFlags & EF_TELEPORT_BIT) ? 1 : 0);
	if( cg_loadoutKeys[n] != key ) 
	{
		VehicleData::getDefaultLoadoutForVehicle( idx, &cg_loadouts[n], nullptr );
		cg_loadoutKeys[n] = key;
	}
	return &cg_loadouts[n];
}

void ClientEntity::setDrawLoadout( BasicDrawInfo_t* info )
{
	info->usedLoadout = this->entityLoadout();
	if( !info->usedLoadout ) 
		return;

	bool local = this->currentState.eType == ET_VEHICLE && this->currentState.clientNum == cg.snap->ps.clientNum;
	for( int i = 0; i < info->usedLoadout->usedMounts; ++i ) 
		info->numWeaponsOnMount[i] = local ? cg.snap->ps.numWeaponsOnMount[i] :
			( (this->currentState.mountMask & (1 << i)) ? info->usedLoadout->mounts[i].num : 0 );
}

/*
===============
CG_Vehicle
===============
*/
void ClientEntity::vehicle() 
{
    clientInfo_t * ci;
    int	clientNum;

    // get client num and info
    clientNum = this->currentState.clientNum;
    if ( clientNum < 0 || clientNum >= MAX_CLIENTS )
	{
		Common::error( ERR_DROP, "Bad clientNum on player entity");
    }
    ci = &cgs.clientinfo[ clientNum ];
	//Common::printf( "Vehicle = %i\n" ,ci->vehicle);    

	// don't continue if client info is invalid
    if ( !ci->infoValid )
	{
		return;
    }

	// don't draw ourselves, if we are rendering the MFDs
	if( this == &cg.predictedPlayerEntity && cg.drawingMFD )
	{
		return;
	}

	if( ci->vehicle < 0 || ci->vehicle >= bg_numberOfVehicles )
	{
		return;
	}

	// plane?
	if( availableVehicles[ci->vehicle].cat & CAT_PLANE )
	{
		if( cg.radarTargets < MAX_RADAR_TARGETS && (cg.predictedPlayerEntity.currentState.ONOFF & OO_RADAR_AIR))
		{
			cg.radarEnts[cg.radarTargets++] = this;
		}
		this->plane( ci );
	}
	// ground vehicle?
	else if( availableVehicles[ci->vehicle].cat & CAT_GROUND )
	{
		if( cg.radarTargets < MAX_RADAR_TARGETS && (cg.predictedPlayerEntity.currentState.ONOFF & OO_RADAR_GROUND))
		{
			cg.radarEnts[cg.radarTargets++] = this;
		}
		this->groundVehicle( ci );
	}
	// helo?
	else if( availableVehicles[ci->vehicle].cat & CAT_HELO )
	{
		if( cg.radarTargets < MAX_RADAR_TARGETS && (cg.predictedPlayerEntity.currentState.ONOFF & OO_RADAR_AIR))
		{
			cg.radarEnts[cg.radarTargets++] = this;
		}
		this->helo( ci );
	}
	// lqm?
	else if( availableVehicles[ci->vehicle].cat & CAT_LQM)
	{
			this->lQM( ci );
	}
	// boat ?
	else if( availableVehicles[ci->vehicle].cat & CAT_BOAT )
	{
		if( cg.radarTargets < MAX_RADAR_TARGETS && (cg.predictedPlayerEntity.currentState.ONOFF & OO_RADAR_GROUND))
		{
			cg.radarEnts[cg.radarTargets++] = this;
		}
		this->boat( ci );
	}
	else
	{
		Common::error( ERR_DROP, "Error: CG_Vehicle got wrong CAT!\n" );
	}
}

void ClientEntity::leaveWake( int vehicle, const Vec3& left, const Vec3& up ) const
{
	const completeVehicleData_t& data = availableVehicles[vehicle];
	const bool helicopter = ( data.cat & CAT_HELO ) != 0;
	const int axis = helicopter ? 0 : 1;
	const float size = data.maxs[axis] - data.mins[axis];
	const float power = this->currentState.ONOFF & OO_LANDED ? 0.0f : 1.0f;
	Wind::passed( this->currentState.number, helicopter ? Wind::Craft::Helicopter : Wind::Craft::Plane, this->lerpOrigin, left, up, size, power );
}

/*
=============
CGame::vehicleObituary
=============
*/
void CGame::vehicleObituary( entityState_t *ent ) 
{
    clientInfo_t	*ci;
    int		        clientNum = ent->otherEntityNum;

    if ( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		Common::error( ERR_DROP, "CG_VehicleObituary: target out of range" );
    }
    ci = &cgs.clientinfo[clientNum];

    if ( !ci->infoValid ) {
		CGame::printf( "No obituary available!\n" );
		return;
    }

	if( availableVehicles[ci->vehicle].cat & CAT_PLANE ) {
		CGame::planeObituary( ent, ci );
	}
	else if( availableVehicles[ci->vehicle].cat & CAT_GROUND ) {
		CGame::groundVehicleObituary( ent, ci );
	}
	else if( availableVehicles[ci->vehicle].cat & CAT_HELO ) {
		CGame::heloObituary( ent, ci );
	}
	else if( availableVehicles[ci->vehicle].cat & CAT_LQM ) {
		CGame::lQMObituary( ent, ci );
	}
	else if( availableVehicles[ci->vehicle].cat & CAT_BOAT ) {
		CGame::boatObituary( ent, ci );
	}
	else {
		CGame::planeObituary( ent, ci );
	}

}

// Reticle for the weapon in a slot when nothing is tracked. An empty slot, or a weapon without its own reticle,
// shows the reticle of the gun, so that a vehicle with a gun always has something to aim with
int CGame::reticleOf( int vehicle, int weaponNum )
{
	const completeVehicleData_t& veh = availableVehicles[vehicle];
	const int weapon = weaponNum >= 0 && weaponNum < MAX_WEAPONS_PER_VEHICLE ? veh.weapons[weaponNum] : 0;
	const int own = weapon > 0 ? static_cast<int>( availableWeapons[weapon].crosshair ) : 0;
	if( own > CH_DEFAULT && own < CH_NUMCROSSHAIRS && cgs.media.reticle[own] )
		return own;
	return veh.weapons[WP_MACHINEGUN] > 0 ? CH_GUNMODE : own;
}

/*
=============
CGame::vehicleMuzzleFlash

=============
*/
void CGame::vehicleMuzzleFlash( int weaponIdx, const refEntity_t *parent, qhandle_t parentModel, int idx, int entity ) {

	refEntity_t		flash[MAX_MUZZLEFLASHES];
	Vec3			angles;
	unsigned int	i,j;
	unsigned int	flashes;
	char			tag[16];

	// the main gun of a tank flashes at tag_maingun, its machine gun at tag_gun
	constexpr float mainGunFlash = 2.6f;	// size of its flash, as a multiple of a machine gun's
	const bool mainGun = availableWeapons[weaponIdx].type == WT_BALLISTICGUN;
	flashes = mainGun ? 1 : availableWeapons[weaponIdx].barrels;

	if( flashes > MAX_MUZZLEFLASHES ) flashes = MAX_MUZZLEFLASHES;

	for( i = 0; i < flashes; i++ ) {
		memset( &flash[i], 0, sizeof( flash[i] ) );
		VectorCopy( parent->lightingOrigin, flash[i].lightingOrigin );
		flash[i].shadowPlane = parent->shadowPlane;
		flash[i].renderfx = parent->renderfx;
		flash[i].hModel = cgs.media.vehicleMuzzleFlashModel;

		angles[YAW] = 0;
		angles[PITCH] = 0;
		angles[ROLL] = crandom() * 10;
		AnglesToAxis( angles, flash[i].axis );
		if(availableVehicles[idx].cat & CAT_LQM) {
			for(j = 0; j < 3; j++) 
				VectorScale(flash[i].axis[j], 1/(float)LQM_SCALE, flash[i].axis[j]);
		}
		if( mainGun ) {
			for( vec3_t& axis : flash[i].axis )
				VectorScale( axis, mainGunFlash, axis );
			flash[i].nonNormalizedAxes = true;
		}

		if( i > 0 ) {
			Com_sprintf( tag, sizeof( tag ), "tag_gun%d", i+1 );
		} else {
			strcpy( tag, "tag_gun" );
		}
		if( mainGun ) {
			Q_strncpyz( tag, "tag_maingun", sizeof( tag ) );
		}
		CGame::positionRotatedEntityOnTag( &flash[i], parent, parentModel, tag);
		refExport.AddRefEntityToScene( &flash[i] );
	}
	Casings::atMuzzle( entity, weaponIdx, flash, flashes );
}

/*
=============
CGame::planePilot
=============
*/
int CGame::cg_drawTeam;
bool CGame::cg_drawBurntOut;

void CGame::addVehiclePart( refEntity_t *re )
{
	if( cg_drawBurntOut )
		re->customShader = cgs.media.charredShader;
	if( cg_drawTeam && !re->customSkin && !re->customShader ) 
		re->customSkin = CGame::teamSkin( re->hModel, cg_drawTeam );
	refExport.AddRefEntityToScene( re );
}

// the event that ends the animation can get lost, so the end is computed from the time
int ClientEntity::foldingPartFrame( int& anim, int& frame, int& startTime, int downFrame, int moveTime, bool down )
{
	constexpr int frameTime = 25;		// msec per animation frame
	constexpr int stateLateBy = 300;	// msec, the new state from the server can arrive this late
	static_assert( GEAR_UP == BAY_UP && GEAR_ANIM_UP == BAY_ANIM_UP && GEAR_ANIM_DOWN == BAY_ANIM_DOWN );

	const int since = cg.time - startTime;
	const bool moves = startTime && since >= 0 && (anim == GEAR_ANIM_UP || anim == GEAR_ANIM_DOWN);
	if( !moves || since > std::max( downFrame * frameTime, moveTime + stateLateBy ) ) {
		anim = GEAR_ANIM_STOP;
		startTime = 0;
		frame = down ? downFrame : GEAR_UP;
	} else {
		const int step = std::min( since / frameTime, downFrame );
		frame = anim == GEAR_ANIM_UP ? downFrame - step : GEAR_UP + step;
	}
	return frame;
}

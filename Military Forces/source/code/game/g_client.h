#ifndef __G_CLIENT_H__
#define __G_CLIENT_H__

#include "q_shared.h"










struct GameClient : public ClientBase
{
	struct ClientPersistant
	{
		struct PlayerTeamState
		{
			enum ePlayerTeamStateState
			{
				TEAM_BEGIN,		// Beginning a team game, spawn at base
				TEAM_ACTIVE		// Now actively playing
			};

								PlayerTeamState();

			ePlayerTeamStateState state_;

			int					location_;

			int					captures_;
			int					flagrecovery_;
			int					fragcarrier_;

			float				lasthurtcarrier_;
			float				lastreturnedflag_;
			float				flagsince_;
			float				lastfraggedcarrier_;
		};

		enum eClientConnected
		{
			CON_DISCONNECTED,
			CON_CONNECTING,
			CON_CONNECTED
		} clientConnected_t;

							ClientPersistant();

		static const int	k_MAX_NETNAME = 36;

		eClientConnected	connected_;	
		usercmd_t			cmd_;					// we would lose angles if not persistant
		bool				localClient_;			// true if "ip" info key is "localhost"
		bool				initialSpawn_;			// the first spawn should be at a cool location
		bool				predictItemPickup_;		// based on cg_predictItems userinfo
		bool				pmoveFixed_;			//
		char				netname_[k_MAX_NETNAME];
		int					maxHealth_;				// for handicapping
		int					enterTime_;				// level.time the client entered the game
		PlayerTeamState		teamState_;				// status in teamplay games
		int					voteCount_;				// to prevent people from constantly calling votes
		int					teamVoteCount_;			// to prevent people from constantly calling votes
		bool				teamInfo_;				// send team overlay updates?
		int					lastRadar_;				// MFQ3 to remember radar setting
	};


	struct ClientSession
	{
		enum eSpectatorState
		{
			SPECTATOR_NOT,
			SPECTATOR_FREE,
			SPECTATOR_FOLLOW,
			SPECTATOR_SCOREBOARD
		};
		
							ClientSession();

		eTeam				sessionTeam_;
		int					spectatorTime_;		// for determining next-in-line to play
		eSpectatorState		spectatorState_;
		int					spectatorClient_;	// for chasecam and follow mode
		int					wins_;				// tournament stats
		int					losses_;			// tournament stats
		int					teamLeader_;		// true when this client is a team leader
		int					ridingClient_;		// client whose vehicle this player rides in, -1 = none
		int					seat_;
		int					paintTeam_;
	};

						GameClient();

	void				clear();

	// the rest of the structure is private to game
	ClientPersistant	pers_;
	ClientSession		sess_;

	bool				readyToExit_;		// wishes to leave the intermission

	bool				noclip_;
	bool				devHold_;
	bool				ruseBlown_;
	int					ruseSeenTime_;
	int					riderAmmo_;
	int					riderFireTime_;
	Vec3				devHoldOrigin_;
	Vec3				devHoldAngles_;

	int					lastCmdTime_;		// level.time of last usercmd_t, for EF_CONNECTION
											// we can't just use pers.lastCommand.time, because
											// of the g_sycronousclients case
	int					buttons_;
	int					oldbuttons_;
	int					latched_buttons_;

	Vec3				oldOrigin_;

	// sum up damage over an entire frame, so
	// shotgun blasts give a single big kick
	int					damage_done_;		// damage taken out of health
	int					damage_knockback_;	// impact damage
	Vec3				damage_from_;		// origin for vector calculation
	bool				damage_fromWorld_;	// if true, don't use the damage_from vector


	int					accuracy_shots_;	// total number of shots
	int					accuracy_hits_;		// total number of hits

	//
	int					lastkilled_client_;	// last client that this client killed
	int					lasthurt_client_;	// last client that damaged this client
	int					lasthurt_mod_;		// type of damage the client did

	// timers
	vec3_t				boardOrigin_ = { 0, 0, 0 };	// where this rider got aboard, for the lift scores
	int					ejectedTime_ = 0;		// when this player last bailed out of a vehicle, 0 if on foot from the start
	int					lastEnemyHitTime_ = 0;	// when an enemy last damaged this player
	bool				downedByEnemy_ = false;	// bailed out of a vehicle the enemy had been hitting: a lift for them can score
	float				stationPitch_[MAX_VEHICLE_TURRETS] = {};	// where each gun position points now, in the hull's space
	float				stationYaw_[MAX_VEHICLE_TURRETS] = {};
	unsigned			stationsLagging_ = 0;	// positions still swinging round to the aim
	vec3_t				stationAim_ = { 0, 0, 0 };	// where the vehicle's gun positions are aimed this frame: the gunner's look, or the pilot's
	bool				wreck_ = false;			// died and not yet respawned: what is left can still be blown up
	bool				downedUnderFire_ = false;	// ejected while under attack: picking them up is a rescue
	int					liftPilot_ = -1;		// who last gave this player a lift, until they die or take a vehicle
	int					liftScoreTime_ = 0;	// no lift score for this rider again before this time
	int					spawnedTime_ = 0;		// when this client last spawned at a spawn point
	int					spawnHoldTime_ = 0;	// when this client started waiting for an occupied spawn point
	int					respawnTime_;		// can respawn when time > this, force after g_forcerespwan
	int					inactivityTime_;	// kick players when time > this
	bool				inactivityWarning_;	// true if the five seoond warning has been given

	int					airOutTime_;

	int					lastKillTime_;		// for multiple kill rewards

	int					switchTeamTime_;	// time the player switched teams

	// timeResidual is used to handle events that happen every second
	// like health countdowns and regeneration
	int					timeResidual_;

	char				*areabits_;

	// MFQ3
	int					vehicle_;			// index of selected vehicle
	int					nextVehicle_;	
	int					devHoldThrottle_ = 0;
	int					advancedControls_;
};



#endif // __G_CLIENT_H__



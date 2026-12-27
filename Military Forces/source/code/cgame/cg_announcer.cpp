#include "cg_local.h"
#include "cg_announcer.h"

struct AnnouncerLine
{
	sfxHandle_t cgMedia_t::*	sound;
	const char*					file;
};

static constexpr AnnouncerLine lines[] = {
	{ &cgMedia_t::oneMinuteSound, "sound/feedback/1_minute.wav" },
	{ &cgMedia_t::fiveMinuteSound, "sound/feedback/5_minute.wav" },
	{ &cgMedia_t::suddenDeathSound, "sound/feedback/sudden_death.wav" },
	{ &cgMedia_t::oneFragSound, "sound/feedback/1_frag.wav" },
	{ &cgMedia_t::twoFragSound, "sound/feedback/2_frags.wav" },
	{ &cgMedia_t::threeFragSound, "sound/feedback/3_frags.wav" },
	{ &cgMedia_t::count3Sound, "sound/feedback/three.wav" },
	{ &cgMedia_t::count2Sound, "sound/feedback/two.wav" },
	{ &cgMedia_t::count1Sound, "sound/feedback/one.wav" },
	{ &cgMedia_t::countFightSound, "sound/feedback/fight.wav" },
	{ &cgMedia_t::countPrepareSound, "sound/feedback/prepare.wav" },
	{ &cgMedia_t::redLeadsSound, "sound/feedback/redleads.wav" },
	{ &cgMedia_t::blueLeadsSound, "sound/feedback/blueleads.wav" },
	{ &cgMedia_t::teamsTiedSound, "sound/feedback/teamstied.wav" },
	{ &cgMedia_t::redScoredSound, "sound/teamplay/voc_red_scores.wav" },
	{ &cgMedia_t::blueScoredSound, "sound/teamplay/voc_blue_scores.wav" },
	{ &cgMedia_t::redFlagReturnedSound, "sound/teamplay/voc_red_returned.wav" },
	{ &cgMedia_t::blueFlagReturnedSound, "sound/teamplay/voc_blue_returned.wav" },
	{ &cgMedia_t::enemyTookYourFlagSound, "sound/teamplay/voc_enemy_flag.wav" },
	{ &cgMedia_t::yourTeamTookEnemyFlagSound, "sound/teamplay/voc_team_flag.wav" },
	{ &cgMedia_t::youHaveFlagSound, "sound/teamplay/voc_you_flag.wav" },
	{ &cgMedia_t::takenLeadSound, "sound/feedback/takenlead.wav" },
	{ &cgMedia_t::tiedLeadSound, "sound/feedback/tiedlead.wav" },
	{ &cgMedia_t::lostLeadSound, "sound/feedback/lostlead.wav" },
};

static bool	female;

static bool wantsFemale()
{
	const bool drawn = atoi( CGame::configString( CS_ANNOUNCER ) ) != 0;
	const bool blue = cgs.gametype >= GT_TEAM && cg.snap && cg.snap->ps.persistant[PERS_TEAM] == ClientBase::TEAM_BLUE;
	return drawn != blue;
}

static void speakAs( bool woman )
{
	female = woman;
	for( const AnnouncerLine& line : lines )
		cgs.media.*line.sound = SoundSystem::registerAnnouncerLine( line.file, female );
}

void Announcer::load()
{
	// both, so changing teams does not load sounds during the match
	const bool wanted = wantsFemale();
	speakAs( !wanted );
	speakAs( wanted );
}

void Announcer::update()
{
	if( wantsFemale() != female )
		speakAs( !female );
}

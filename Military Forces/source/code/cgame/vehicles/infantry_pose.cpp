#include "../cg_local.h"
#include "infantry_pose.h"
#include <algorithm>
#include <cmath>

namespace {

constexpr int FORGET_POSE_TIME = 500;		// a pose not drawn for this long starts again from the beginning, in msec
constexpr int LATEST_FRAME_AHEAD = 200;		// most msec a frame time can lie in the future
constexpr int LEFT_GROUND_TIME = 100;		// msec in the air before the jump animation starts, shorter is only a step
constexpr int EMPTY_ARMS_BLEND = 150;		// msec to blend to the arm animation without a weapon
constexpr float STRAIGHTEN_TIME = 300.0f;	// msec to straighten the body under a parachute
constexpr float SWING_SPEED = 0.3f;			// how fast torso and legs turn after the view (cg_swingSpeed in ioquake3)
constexpr float SWING_CLAMP = 90.0f;		// most degrees torso or legs can lag behind
constexpr float TORSO_TOLERANCE = 25.0f;	// degrees the torso can be off before it starts to turn
constexpr float LEGS_TOLERANCE = 40.0f;		// degrees the legs can be off before they start to turn
constexpr float TORSO_SHARE = 0.25f;		// fraction of the legs' sideways angle that the torso turns with them

struct Choice
{
	int		animation;
	bool	backward = false;
};

bool hasMovement( const animation_t* animations, int animation )
{
	return animations[animation].numFrames > 0;
}

void start( LQMMovement_t& m, const animation_t* animations, Choice choice, const LQMMovement_t* inStepWith )
{
	const animation_t& animation = animations[choice.animation];
	m.animation = choice.animation;
	m.backward = choice.backward;
	if( !m.started ) {
		m.started = true;
		m.frameTime = m.oldFrameTime = cg.time;
		m.frame = m.oldFrame = animation.firstFrame + ( choice.backward ? animation.numFrames - 1 : 0 );
		m.animationTime = cg.time;
	} else
		m.animationTime = m.frameTime + ( inStepWith ? EMPTY_ARMS_BLEND : animation.initialLerp );
	m.countedFrom = inStepWith ? inStepWith->countedFrom : m.animationTime;
}

// ioquake3's CG_RunLerpFrame
void run( LQMMovement_t& m, const animation_t* animations, Choice choice, bool again = false, const LQMMovement_t* inStepWith = nullptr )
{
	if( !m.started || m.animation != choice.animation || m.backward != choice.backward || again )
		start( m, animations, choice, inStepWith );

	const animation_t& animation = animations[m.animation];
	if( cg.time >= m.frameTime ) {
		m.oldFrame = m.frame;
		m.oldFrameTime = m.frameTime;
		if( !animation.frameLerp )
			return;
		m.frameTime = cg.time < m.animationTime ? m.animationTime : m.oldFrameTime + animation.frameLerp;
		int frame = std::max( 0, ( m.frameTime - m.countedFrom ) / animation.frameLerp );
		if( frame >= animation.numFrames ) {
			if( animation.loopFrames )
				frame = ( frame - animation.numFrames ) % animation.loopFrames + animation.numFrames - animation.loopFrames;
			else {
				frame = animation.numFrames - 1;
				m.frameTime = cg.time;
			}
		}
		const bool backward = m.backward != static_cast<bool>( animation.reversed );
		m.frame = animation.firstFrame + ( backward ? animation.numFrames - 1 - frame : frame );
		if( cg.time > m.frameTime )
			m.frameTime = cg.time;
	}
	m.frameTime = std::min( m.frameTime, cg.time + LATEST_FRAME_AHEAD );
	m.oldFrameTime = std::min( m.oldFrameTime, cg.time );
	m.backlerp = m.frameTime == m.oldFrameTime ? 0.0f
		: 1.0f - static_cast<float>( cg.time - m.oldFrameTime ) / ( m.frameTime - m.oldFrameTime );
}

bool finished( const LQMMovement_t& m, const animation_t* animations )
{
	return cg.time >= m.animationTime + animations[m.animation].numFrames * animations[m.animation].frameLerp;
}

// ioquake3's CG_SwingAngles
void swing( LQMMovement_t& m, float destination, float tolerance )
{
	float off = AngleSubtract( m.yaw, destination );
	if( std::abs( off ) > tolerance )
		m.yawing = true;
	if( !m.yawing )
		return;

	off = AngleSubtract( destination, m.yaw );
	const float size = std::abs( off );
	const float scale = size < tolerance * 0.5f ? 0.5f : size < tolerance ? 1.0f : 2.0f;
	const float most = cg.frametime * scale * SWING_SPEED;
	if( size <= most ) {
		m.yaw = AngleMod( destination );
		m.yawing = false;
	} else
		m.yaw = AngleMod( m.yaw + std::copysign( most, off ) );

	off = AngleSubtract( destination, m.yaw );
	if( std::abs( off ) > SWING_CLAMP )
		m.yaw = AngleMod( destination - std::copysign( SWING_CLAMP - 1.0f, off ) );
}

// ioquake3's movementOffsets
float legsOffset( int anim )
{
	const bool ahead = anim & A_LQM_FORWARD, behind = anim & A_LQM_BACKWARD;
	const float side = anim & A_LQM_LEFT ? 1.0f : anim & A_LQM_RIGHT ? -1.0f : 0.0f;
	return behind ? side * -22.0f : ahead ? side * 22.0f : side * 45.0f;
}

Choice legsFor( LQMPose_t& pose, const animation_t* animations, int anim, int onOff )
{
	const bool behind = anim & A_LQM_BACKWARD;
	const bool moving = anim & ( A_LQM_FORWARD | A_LQM_BACKWARD | A_LQM_LEFT | A_LQM_RIGHT );
	const bool rising = ( anim & A_LQM_JUMP ) == A_LQM_JUMP && !( onOff & OO_STALLED );
	const bool airborne = ( anim & A_LQM_JUMP ) == A_LQM_JUMP || ( onOff & OO_STALLED );

	if( ( anim & A_LQM_CHUTE ) && hasMovement( animations, LEGS_CHUTE ) ) {
		pose.airborneTime = cg.time;
		pose.hopBack = false;
		return { LEGS_CHUTE };
	}

	if( airborne ) {
		if( !pose.airborneTime ) {
			pose.airborneTime = cg.time;
			pose.hopBack = behind;
		}
		if( rising || cg.time - pose.airborneTime > LEFT_GROUND_TIME || pose.legs.animation == LEGS_JUMP || pose.legs.animation == LEGS_JUMPB )
			return { pose.hopBack ? LEGS_JUMPB : LEGS_JUMP };
	} else if( pose.airborneTime ) {
		pose.airborneTime = 0;
		if( pose.legs.animation == LEGS_CHUTE || pose.legs.animation == LEGS_JUMP || pose.legs.animation == LEGS_JUMPB )
			pose.landedTime = cg.time;
	}

	if( pose.landedTime ) {
		const int land = pose.hopBack ? LEGS_LANDB : LEGS_LAND;
		if( !moving && cg.time - pose.landedTime < animations[land].numFrames * animations[land].frameLerp )
			return { land };
		pose.landedTime = 0;
	}

	const bool low = anim & A_LQM_CROUCH && !airborne;
	if( moving )
		return low ? Choice{ LEGS_WALKCR, behind } : Choice{ behind ? LEGS_BACK : LEGS_RUN };
	if( low )
		return { LEGS_IDLECR };
	return { pose.legs.yawing ? LEGS_TURN : LEGS_IDLE };
}

void moveEmptyArms( LQMPose_t& pose, const animation_t* animations )
{
	const LQMMovement_t& legs = pose.legs;
	Choice arms = { TORSO_STAND2 };
	switch( legs.animation ) {
	case LEGS_RUN:
		arms = { TORSO_RUN2 };
		break;
	case LEGS_BACK:
		arms = { TORSO_BACK2 };
		break;
	case LEGS_WALKCR:
		arms = { TORSO_WALKCR2, legs.backward };
		break;
	}
	if( arms.animation != TORSO_STAND2 && hasMovement( animations, arms.animation ) )
		run( pose.torso, animations, arms, false, &legs );
	else
		run( pose.torso, animations, { TORSO_STAND2 } );
}

void moveArms( LQMPose_t& pose, const animation_t* animations, int anim, bool firing )
{
	const bool shooting = pose.torso.started && pose.torso.animation == TORSO_ATTACK;
	const bool shotOver = shooting && finished( pose.torso, animations );
	if( firing || ( shooting && !shotOver ) ) {
		pose.weaponAway = false;
		run( pose.torso, animations, { TORSO_ATTACK }, firing && shotOver );
		return;
	}

	const bool hanging = ( anim & A_LQM_CHUTE ) && hasMovement( animations, TORSO_CHUTE );
	const bool putAway = hanging || ( ( anim & A_LQM_NO_AMMO ) && hasMovement( animations, TORSO_RUN2 ) );
	if( !pose.torso.started )
		pose.weaponAway = putAway;
	const int change = putAway ? TORSO_DROP : TORSO_RAISE;
	const bool changing = pose.torso.animation == change && !finished( pose.torso, animations );
	if( changing || ( putAway != pose.weaponAway && pose.torso.animation != change ) ) {
		run( pose.torso, animations, { change } );
		if( !putAway )
			pose.weaponAway = false;	// the weapon is visible while it is put away and while it is raised
		return;
	}
	pose.weaponAway = putAway;

	if( !pose.weaponAway )
		run( pose.torso, animations, { TORSO_STAND } );
	else if( hanging )
		run( pose.torso, animations, { TORSO_CHUTE } );
	else
		moveEmptyArms( pose, animations );
}

}

void playLQM( LQMPose_t& pose, const animation_t* animations, int anim, int onOff, bool firing, float viewYaw )
{
	if( cg.time < pose.drawnTime || cg.time - pose.drawnTime > FORGET_POSE_TIME ) {
		pose = {};
		pose.legs.yaw = pose.torso.yaw = AngleMod( viewYaw );
	}
	pose.drawnTime = cg.time;

	if( anim & A_LQM_DIE ) {
		run( pose.legs, animations, { BOTH_DEATH1 } );
		run( pose.torso, animations, { BOTH_DEATH1 } );
		return;
	}

	const bool moving = anim & ( A_LQM_FORWARD | A_LQM_BACKWARD | A_LQM_LEFT | A_LQM_RIGHT );
	const bool hanging = ( anim & A_LQM_CHUTE ) && hasMovement( animations, TORSO_CHUTE );
	if( moving || firing || hanging )
		pose.legs.yawing = pose.torso.yawing = true;
	const float offset = hanging ? 0.0f : legsOffset( anim );
	swing( pose.torso, viewYaw + offset * TORSO_SHARE, TORSO_TOLERANCE );
	swing( pose.legs, viewYaw + offset, LEGS_TOLERANCE );

	run( pose.legs, animations, legsFor( pose, animations, anim, onOff ) );

	moveArms( pose, animations, anim, firing );

	const float turn = cg.frametime / STRAIGHTEN_TIME;
	pose.upright = std::clamp( pose.upright + ( pose.torso.animation == TORSO_CHUTE ? turn : -turn ), 0.0f, 1.0f );
}

void setFrames( refEntity_t& part, const LQMMovement_t& movement )
{
	part.frame = movement.frame;
	part.oldframe = movement.oldFrame;
	part.backlerp = movement.backlerp;
}

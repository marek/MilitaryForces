#pragma once

struct LQMMovement_t;
struct LQMPose_t;
struct refEntity_t;

// degrees
inline constexpr float MAX_LQM_PITCH = 25.0f;

void playLQM( LQMPose_t& pose, const animation_t* animations, int anim, int onOff, bool firing, float viewYaw );
void setFrames( refEntity_t& part, const LQMMovement_t& movement );

#pragma once

// Air movement: the map's wind plus aircraft wakes. Drifting effects ask it for the air speed at a point
class Wind
{
public:
	enum class Craft { Plane, Helicopter };

	static void registerMap();
	static void readConfig();
	static void clear();

	// units per second, map wind plus aircraft wakes
	static Vec3 airAt( const Vec3& point, int time );

	// map wind only, faster than airAt()
	static Vec3 windAt( const Vec3& point, int time );

	static Vec3 openAt( const Vec3& point, int time );

	// units per second
	static Vec3 mean();

	// aircraft wakes only
	static Vec3 stirredAt( const Vec3& point, float radius, int leftOut, int time );
	static bool anyWakes();

	static bool wakeNear( const Vec3& middle, float radius, int time );

	// call every frame for each aircraft
	static void passed( int entity, Craft craft, const Vec3& place, const Vec3& left, const Vec3& up, float size, float power );
};

#ifndef CG_WEATHER_H
#define CG_WEATHER_H

// atmospherics: snow, rain and dust
class Weather
{
public:
	static void load();
	static void configure();
	static void addToScene();
};

#endif

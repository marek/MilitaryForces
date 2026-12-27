#ifndef TR_BACKDROP_H
#define TR_BACKDROP_H

// Units are display pixels, x to the right, y down. Colours are 0 to 1, alpha is not premultiplied
// Drawn into 8-bit buffers of its own, without the game's lighting, tone mapping or gamma

inline constexpr int BACKDROP_COLOURS_W = 96;		// size of the small copy of a painting that its colours are read from
inline constexpr int BACKDROP_COLOURS_H = 54;
inline constexpr int BACKDROP_COLOURS_BYTES = BACKDROP_COLOURS_W * BACKDROP_COLOURS_H * 3;

// cuts the dark shapes inside an outline out of a painting, to draw them in front of the vehicles
struct backdropCut_t {
	const vec2_t	*outline;			// points, as fractions of the painting's size
	int				numPoints;
	float			solid, clear;		// lightness 0 to 1: opaque below solid, transparent above clear
};

struct backdropSurface_t {
	int		skin;		// 0 = none
	int		numIndexes;
};

struct backdropModel_t {
	const float				*vertexes;		// position and normal, 6 floats each
	const float				*texCoords;		// 2 floats each, or nullptr
	int						numVertexes;
	const uint16_t			*indexes;
	int						numIndexes;
	const backdropSurface_t	*surfaces;
	int						numSurfaces;
};

enum class backdropStepKind_t { PICTURE, STROKE, VEHICLES, FUEL, FILL };

// x, y is the centre of the picture
struct backdropPictureStep_t {
	int		picture;
	float	x, y, w, h, turn;
	float	from, to;			// part of the picture's height to draw, 0 to 1 = all of it
	bool	shape;				// true = use only the picture's alpha, filled with colour
	vec4_t	colour;
	bool	add;
};

// half: from the middle of the stroke to its edge
struct backdropSection_t {
	vec2_t	middle, half;
};

// overlapping strokes do not get darker
struct backdropStrokeStep_t {
	int		firstSection, numStrokes, sectionsEach;
	bool	roundEnds;
	vec3_t	colour;
	vec3_t	alpha;				// opacity at from / at middle / at to
	float	middle;				// where the middle opacity is, 0 = at from, 1 = at to
	vec2_t	from, to;
	float	blur;				// pixels, 0 = sharp
	bool	add;
};

struct backdropVehicle_t {
	int		model;
	float	place[16];			// 4x4 matrix, column by column
	float	ground;				// height of the ground under the vehicle
};

struct backdropVehiclesStep_t {
	int		first, count;
	vec3_t	camera;				// horizon as a fraction of the painting's height, lens length, camera height
	vec3_t	light;
	vec4_t	material;			// light, fraction of it left in the shade, strength of lit edges, haze per metre
	vec3_t	haze;
	vec4_t	mud;				// colour of the mud, and the height it reaches on the vehicle
	float	shadow, reflect;	// opacity of the shadow / of the reflection, 0 = none
	bool	water;
};

enum class backdropFuel_t { SMOKE, BALL, FLAMES };

// one puff of smoke or fire. Positions are fractions of the painting, w and h are half sizes
struct backdropPiece_t {
	float			x, y, w, h, turn;
	backdropFuel_t	as;
	int				still;	// number of the smoke picture
	bool			mirrored;
	float			burnt, kind, moment, frameBlend;	// burnt part (0 to 1), flame variant or brightness of the soot, frame, blend to the next frame
	vec4_t			colour;
};

struct backdropFuelStep_t {
	int		first, count;
	int		smoke, ball, flames;		// picture numbers
	vec4_t	haze, tone;
	float	dim;
};

struct backdropStep_t {
	backdropStepKind_t	kind;
	union {
		backdropPictureStep_t	picture;
		backdropStrokeStep_t	stroke;
		backdropVehiclesStep_t	vehicles;
		backdropFuelStep_t		fuel;
		vec4_t					fill;		// colour added to the whole picture
	};
};

struct backdropScene_t {
	float					x, y, w, h;		// where the painting is on the display
	const backdropStep_t	*steps;
	int						numSteps;
	const backdropSection_t	*sections;
	const backdropVehicle_t	*vehicles;
	const backdropPiece_t	*pieces;
};

struct backdropFrame_t {
	backdropScene_t	scene, next;
	float			nextShows;				// opacity of the next scene, 0 = not drawn
	int				grain;					// picture of the film grain, 0 = none
	int				grainX, grainY;
	float			grainAlpha;
	float			wordsFade, wordsEnd;	// pixels from the left: darkened behind text up to wordsFade, fading out until wordsEnd (0 = none)
	float			wordsBrightest;			// 0 to 1, the picture behind text is darkened down to this brightness
};

struct backdropExport_t {
	// loads in the background, returns 0 if there is no such file. plain: keep the pixels as stored
	int		(*Picture)( const char *file, const backdropCut_t *cut, bool plain );
	// call until it returns true. wait: finish loading before returning
	bool	(*Ready)( int picture, bool wait );
	void	(*Free)( int picture );
	// BACKDROP_COLOURS_BYTES of RGB, nullptr until the picture is loaded
	const byte *(*Colours)( int picture );
	int		(*Skin)( const byte *jpeg, int length );
	int		(*Model)( const backdropModel_t *model );
	bool	(*Draw)( const backdropFrame_t *frame );
};

#endif

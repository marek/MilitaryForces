uniform sampler2D u_ScreenImageMap;
uniform sampler2D u_ScreenDepthMap;

uniform vec4      u_ViewInfo;	// zfar / znear, zfar, 1 / width, 1 / height
uniform vec4      u_Color;		// view rect: left, bottom, right, top
uniform float     u_Time;

varying vec2      var_Tex1;		// -1 to 1 across the disc, the air moves along y
varying vec4      var_Color;	// several values packed together in cg_heatshimmer.cpp

const float byteRange = 255.0;
const float stillStep = 24.0;	// units per step of the distance behind the hot air that stays still
const float alongRange = 127.5, radiusRange = 31.875;	// units at a colour value of 1: distance along the air stream / radius of the disc
const float smallCell = 1.7, largeCell = 4.5;		// size of the swirls in units: behind an engine / over a fire
const float flow = 7.0;			// swirls per second that move past
const float churn = 1.3;		// how fast the swirls change their shape
const float bend = 0.42;		// largest shift of the background, as a fraction of a swirl
const float mostBend = 0.012;	// largest shift of the background, as a fraction of the picture's height
const float softness = 12.0;	// units behind the hot air over which the wobble builds up, near objects bend less than far ones

float viewDepth(float z)
{
	return u_ViewInfo.y / mix(u_ViewInfo.x, 1.0, z);
}

float hash(vec3 p)
{
	p = fract(p * vec3(0.1031, 0.1030, 0.0973));
	p += dot(p, p.yzx + 33.33);
	return fract((p.x + p.y) * p.z);
}

float swell(vec3 p)
{
	vec3 cell = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	vec4 low = vec4(hash(cell), hash(cell + vec3(1, 0, 0)), hash(cell + vec3(0, 1, 0)), hash(cell + vec3(1, 1, 0)));
	vec4 high = vec4(hash(cell + vec3(0, 0, 1)), hash(cell + vec3(1, 0, 1)), hash(cell + vec3(0, 1, 1)), hash(cell + vec3(1, 1, 1)));
	vec4 mid = mix(low, high, f.z);
	return mix(mix(mid.x, mid.y, f.x), mix(mid.z, mid.w, f.x), f.y) * 2.0 - 1.0;
}

// nearest depth around a point, so that the edges of near objects do not bleed into the background
float nearestAt(vec2 at)
{
	vec2 px = u_ViewInfo.zw * 1.5;
	float z = min(texture2D(u_ScreenDepthMap, at + vec2(px.x, 0.0)).r, texture2D(u_ScreenDepthMap, at - vec2(px.x, 0.0)).r);
	z = min(z, min(texture2D(u_ScreenDepthMap, at + vec2(0.0, px.y)).r, texture2D(u_ScreenDepthMap, at - vec2(0.0, px.y)).r));
	return viewDepth(min(z, texture2D(u_ScreenDepthMap, at).r));
}

void main()
{
	vec2 here = gl_FragCoord.xy * u_ViewInfo.zw;
	float own = viewDepth(gl_FragCoord.z);
	float behind = viewDepth(texture2D(u_ScreenDepthMap, here).r);
	float round = 1.0 - dot(var_Tex1, var_Tex1);
	float told = floor(var_Color.r * byteRange + 0.5);
	float cell = told >= 128.0 ? largeCell : smallCell;
	float still = floor(mod(told, 128.0) / 16.0) * stillStep;
	float seenAside = mod(told, 16.0) / 15.0;
	float strength = var_Color.a * smoothstep(0.0, 0.8, round) * smoothstep(still, still * 1.8 + softness, behind - own);
	if (strength < 0.004)
		discard;

	// in world units, so that overlapping discs shift the background in the same way
	float radius = var_Color.b * radiusRange;
	vec3 at = vec3((var_Tex1 * radius + vec2(0.0, var_Color.g * alongRange)) / cell, u_Time * churn);
	at.y -= flow * seenAside * u_Time;
	vec2 shift = vec2(swell(at), swell(at + vec3(19.7, 7.3, 31.1)));
	shift += 0.5 * vec2(swell(at * 2.1 + 5.0), swell(at * 2.1 + 47.0));

	float unit = 1.0 / max(length(vec2(dFdx(var_Tex1.x), dFdy(var_Tex1.x))) * radius, 0.0001);
	shift *= strength * min(unit * cell * bend, mostBend / u_ViewInfo.w);

	vec2 from = clamp(here + shift * u_ViewInfo.zw, u_Color.xy + 2.0 * u_ViewInfo.zw, u_Color.zw - 2.0 * u_ViewInfo.zw);
	// avoids a double image of things in front
	if (nearestAt(from) < own + still)
		from = here;

	gl_FragColor = vec4(texture2D(u_ScreenImageMap, from).rgb, smoothstep(0.0, 0.25, strength));
}

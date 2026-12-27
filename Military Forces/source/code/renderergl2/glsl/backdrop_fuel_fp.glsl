// keep in sync with fuel_fp.glsl
uniform sampler2D u_Smoke;
uniform sampler2D u_Ball;
uniform sampler2D u_Flames;
uniform vec4 u_Air;
uniform vec4 u_Tone;			// scene colour, w: how much it replaces the fire's own
uniform float u_Dim;

varying vec4 var_Place;
varying vec3 var_What;
varying vec4 var_Colour;

const float across = 8.0, moments = 64.0, edge = 0.045, rise = 0.012;
const float sootless = 0.28, darkFirst = -0.12, darkLast = 1.08, cooler = 0.45, heatScale = 1.25;
const float skinFrom = -0.22, skinTo = 0.20, shinesThrough = 0.17, thins = 0.90;
const vec3 soot = vec3(0.165, 0.153, 0.145);
const float side = 0.22, foot = 0.05, seen0 = 0.03, seen1 = 0.24, coolest = 0.36, hotFoot = 0.24, part = 0.5, parts = 4.0;

vec3 glow(float heat)
{
	vec3 c = mix(vec3(0.05, 0.005, 0.0), vec3(0.40, 0.045, 0.004), smoothstep(0.0, 0.18, heat));
	c = mix(c, vec3(0.88, 0.22, 0.015), smoothstep(0.18, 0.38, heat));
	c = mix(c, vec3(1.0, 0.46, 0.04), smoothstep(0.38, 0.60, heat));
	c = mix(c, vec3(1.0, 0.73, 0.14), smoothstep(0.60, 0.82, heat));
	return mix(c, vec3(1.0, 0.90, 0.45), smoothstep(0.82, 1.0, heat));
}

vec2 ballAt(float moment, vec2 place)
{
	moment = mod(moment, moments);
	return texture2D(u_Ball, (vec2(mod(moment, across), floor(moment / across)) + place) / across).rg;
}

float flamesAt(float moment, vec2 place)
{
	moment = mod(moment, moments);
	bool later = moment >= moments * 0.5;
	if (later)
		moment -= moments * 0.5;
	vec2 s = texture2D(u_Flames, (vec2(mod(moment, across), floor(moment / across)) + clamp(place, 0.0, 1.0)) / vec2(across, across * 0.5)).rg;
	return later ? s.g : s.r;
}

vec4 hazed(vec3 c, float a)
{
	c = mix(c, u_Tone.rgb * dot(c, vec3(0.30, 0.59, 0.11)), u_Tone.a) * u_Dim;
	return vec4(mix(c, u_Air.rgb * a, u_Air.a), a);
}

void main()
{
	vec2 corner = var_Place.xy;
	float moment = var_Place.z, next = var_Place.w, burnt = var_What.y, kind = var_What.z;

	if (var_What.x < 0.5)
	{
		vec4 c = texture2D(u_Smoke, corner);
		float a = c.a * var_Colour.a;
		// dither, thin smoke layers show banding
		float grain = fract(sin(dot(gl_FragCoord.xy + corner * 917.0, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
		gl_FragColor = hazed(c.rgb * var_Colour.rgb * var_Colour.a, a) + grain / 255.0 * step(0.002, a);
		return;
	}
	if (var_What.x > 1.5)
	{
		vec2 place = kind > 0.0 ? vec2((kind - 1.0) / (parts - 1.0) * (1.0 - part) + corner.x * part, corner.y) : corner;
		float heat = mix(flamesAt(moment, place + vec2(0.0, rise * next)), flamesAt(moment + 1.0, place - vec2(0.0, rise * (1.0 - next))), next);
		vec2 inside = smoothstep(vec2(0.0), vec2(side, edge), vec2(min(corner.x, 1.0 - corner.x), corner.y));
		float alpha = smoothstep(seen0 + 0.5 * burnt, seen1 + 0.5 * burnt, heat * mix(0.6, 1.0, inside.x)) * inside.x * inside.y
			* smoothstep(0.0, foot, 1.0 - corner.y) * var_Colour.a;
		gl_FragColor = hazed(glow(mix(coolest, 1.0, heat) + hotFoot * smoothstep(0.65, 1.0, corner.y)) * alpha, alpha);
		return;
	}
	vec2 s = mix(ballAt(moment, corner), ballAt(moment + 1.0, corner), next);
	float dark = mix(darkFirst, darkLast, burnt), heat = heatScale * (s.r - dark) / (1.0 - darkFirst - cooler * dark);
	float light = clamp((s.g - sootless) / (1.0 - sootless), 0.0, 1.0);
	float alpha = smoothstep(0.0, sootless, s.g) * (1.0 - smoothstep(thins, 1.0, burnt)) * var_Colour.a;
	vec3 c = mix(soot * light * kind, glow(mix(shinesThrough, 1.0, clamp(heat, 0.0, 1.0)) * mix(0.82, 1.0, light)), smoothstep(skinFrom, skinTo, heat));
	gl_FragColor = hazed(c * alpha, alpha);
}

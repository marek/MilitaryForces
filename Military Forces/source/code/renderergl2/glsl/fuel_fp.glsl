uniform sampler2D u_DiffuseMap;	// smoke pictures
uniform sampler2D u_LightMap;	// fireball frames, red: how late a place burns out, green: light on the soot
uniform sampler2D u_NormalMap;	// heat of the ground flames, red: first half of the frames, green: second half

varying vec2      var_DiffuseTex;	// x below 2 = smoke picture, otherwise frame and variant packed by cg_puffs.cpp
varying vec4      var_Color;

const float across = 8.0, moments = 64.0;	// frames per row, number of frames
const float packedFrom = 0.5;				// offset added when packing, so that corners slightly outside the picture unpack correctly
const float edge = 0.045;					// fade at the border of a frame, hides the neighbouring frame
const float rise = 0.012;					// distance flames move up per frame, as a fraction of the picture

// Fireball: soot with fire in the gaps
const float sootless = 0.28;				// light on the soot below which the edge of the ball fades out
const float darkFirst = -0.12, darkLast = 1.08;	// darkness at ignition / when burnt out
const float cooler = 0.45, heatScale = 1.25;	// keeps the fire hot while the ball burns out / overall strength of the heat
const float skinFrom = -0.22, skinTo = 0.20;	// heat below which there is only soot / above which there is only fire
const float shinesThrough = 0.17;			// heat of the glow seen through thin soot, dark red
const float thins = 0.90;					// burnt part from which the ball fades out, before the smoke behind it does
const float lightSteps = 15.0;				// number of soot brightness steps, must match cg_puffs.cpp
const vec3 soot = vec3(0.165, 0.153, 0.145);

// Flames on the ground
const float side = 0.22;					// part of the width over which flames fade out left and right, so that many look like one sheet
const float foot = 0.05;					// fade at the bottom, hides the straight edge on the ground
const float clear = 0.03, full = 0.24;		// heat at which a flame starts to show / is opaque
const float coolest = 0.36;					// heat of the thinnest flame, orange
const float hotFoot = 0.24;					// extra heat at the bottom of a flame
const float part = 0.5, parts = 4.0;		// a single flame shows this fraction of the picture's width / number of different cut-outs

vec3 glow(float heat)
{
	vec3 color = mix(vec3(0.05, 0.005, 0.0), vec3(0.40, 0.045, 0.004), smoothstep(0.0, 0.18, heat));
	color = mix(color, vec3(0.88, 0.22, 0.015), smoothstep(0.18, 0.38, heat));
	color = mix(color, vec3(1.0, 0.46, 0.04), smoothstep(0.38, 0.60, heat));
	color = mix(color, vec3(1.0, 0.73, 0.14), smoothstep(0.60, 0.82, heat));
	return mix(color, vec3(1.0, 0.90, 0.45), smoothstep(0.82, 1.0, heat));
}

vec2 ballAt(float moment, vec2 place)
{
	moment = mod(moment, moments);
	return texture2D(u_LightMap, (vec2(mod(moment, across), floor(moment / across)) + place) / across).rg;
}

float flamesAt(float moment, vec2 place)
{
	moment = mod(moment, moments);
	bool later = moment >= moments * 0.5;
	if (later)
		moment -= moments * 0.5;
	vec2 seen = texture2D(u_NormalMap, (vec2(mod(moment, across), floor(moment / across)) + clamp(place, 0.0, 1.0)) / vec2(across, across * 0.5)).rg;
	return later ? seen.g : seen.r;
}

void main()
{
	if (var_DiffuseTex.x < 2.0)
	{
		vec4 color = texture2D(u_DiffuseMap, var_DiffuseTex) * var_Color;
		gl_FragColor = vec4(AddHaze(color.rgb, color.a), color.a);
		return;
	}

	float moment = floor(var_DiffuseTex.x * 0.5) - 1.0;
	float kind = floor(var_DiffuseTex.y * 0.25);
	vec2 corner = vec2(var_DiffuseTex.x - 2.0 * (moment + 1.0), var_DiffuseTex.y - 4.0 * kind) - packedFrom;
	bool flames = corner.y > 1.5;
	// divide by blue, which was sent as 1, to undo the fog
	float next = var_Color.r / max(var_Color.b, 0.004);
	float burnt = var_Color.g / max(var_Color.b, 0.004);

	if (flames)
	{
		corner.y -= 2.0;
		vec2 place = kind > 0.0 ? vec2((kind - 1.0) / (parts - 1.0) * (1.0 - part) + corner.x * part, corner.y) : corner;
		float heat = mix(flamesAt(moment, place + vec2(0.0, rise * next)), flamesAt(moment + 1.0, place - vec2(0.0, rise * (1.0 - next))), next);
		vec2 inside = smoothstep(vec2(0.0), vec2(side, edge), vec2(min(corner.x, 1.0 - corner.x), corner.y));
		float alpha = smoothstep(clear + 0.5 * burnt, full + 0.5 * burnt, heat * mix(0.6, 1.0, inside.x)) * inside.x * inside.y * smoothstep(0.0, foot, 1.0 - corner.y) * var_Color.a;
		gl_FragColor = vec4(AddHaze(glow(mix(coolest, 1.0, heat) + hotFoot * smoothstep(0.65, 1.0, corner.y)) * alpha, alpha), alpha);
		return;
	}

	corner = clamp(corner, 0.0, 1.0);
	vec2 seen = mix(ballAt(moment, corner), ballAt(moment + 1.0, corner), next);
	float dark = mix(darkFirst, darkLast, burnt);
	float heat = heatScale * (seen.r - dark) / (1.0 - darkFirst - cooler * dark);
	float light = clamp((seen.g - sootless) / (1.0 - sootless), 0.0, 1.0);
	float alpha = smoothstep(0.0, sootless, seen.g) * (1.0 - smoothstep(thins, 1.0, burnt)) * var_Color.a;
	vec3 color = mix(soot * light * kind / lightSteps, glow(mix(shinesThrough, 1.0, clamp(heat, 0.0, 1.0)) * mix(0.82, 1.0, light)), smoothstep(skinFrom, skinTo, heat));
	gl_FragColor = vec4(AddHaze(color * alpha, alpha), alpha);
}

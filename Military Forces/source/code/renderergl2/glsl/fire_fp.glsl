uniform sampler2D u_DiffuseMap;	// still pictures of smoke
uniform sampler2D u_LightMap;	// frames of the fire animation, red: heat of the fireball, alpha: heat of the flames

varying vec2      var_DiffuseTex;	// x below 2 = smoke picture, otherwise frame and position, packed by cg_puffs.cpp
varying vec4      var_Color;

const float across = 8.0, moments = 64.0;	// frames per row / number of frames
const float edge = 0.045;					// fraction of a frame that fades at its border, because neighbouring frames bleed in
const float rise = 0.020, swell = 0.020;	// movement per frame, as a fraction of its size: flames upwards / fireball outwards
const float ragged = 0.25;					// fire below this heat is partly transparent, which gives a ragged edge
const float youngRim = 0.22, young = 0.4;	// lowest heat in a new fireball, so that its rim glows / burnt value at which this ends

vec3 glow(float heat)
{
	vec3 color = mix(vec3(0.05, 0.005, 0.0), vec3(0.42, 0.055, 0.005), smoothstep(0.0, 0.18, heat));
	color = mix(color, vec3(0.92, 0.27, 0.03), smoothstep(0.18, 0.38, heat));
	color = mix(color, vec3(1.0, 0.56, 0.10), smoothstep(0.38, 0.60, heat));
	color = mix(color, vec3(1.0, 0.83, 0.36), smoothstep(0.60, 0.82, heat));
	return mix(color, vec3(1.0, 0.95, 0.68), smoothstep(0.82, 1.0, heat));
}

vec4 at(float moment, vec2 place)
{
	moment = mod(moment, moments);
	return texture2D(u_LightMap, (vec2(mod(moment, across), floor(moment / across)) + clamp(place, 0.0, 1.0)) / across);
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
	bool flames = var_DiffuseTex.y >= 2.0;
	vec2 place = vec2(var_DiffuseTex.x - 2.0 * (moment + 1.0), var_DiffuseTex.y - (flames ? 2.0 : 0.0));
	// undo the fog that was multiplied into the colour, blue was 1 before it
	float next = var_Color.r / max(var_Color.b, 0.004);
	float burnt = var_Color.g / max(var_Color.b, 0.004);

	vec2 way = flames ? vec2(0.0, rise) : (vec2(0.5) - place) * swell;
	vec4 seen = mix(at(moment, place + way * next), at(moment + 1.0, place - way * (1.0 - next)), next);
	float heat = ((flames ? seen.a : seen.r) - burnt) / max(1.0 - 0.6 * burnt, 0.01);
	vec2 inside = smoothstep(vec2(0.0), vec2(edge), min(place, 1.0 - place));
	float alpha = smoothstep(0.0, ragged, heat) * inside.x * (flames && place.y > 0.5 ? 1.0 : inside.y) * var_Color.a;
	if (!flames)
		heat = mix(youngRim + (1.0 - youngRim) * heat, heat, smoothstep(0.0, young, burnt));
	gl_FragColor = vec4(AddHaze(glow(heat) * alpha, alpha), alpha);
}

uniform sampler2D u_Mask;
uniform float u_Mode;			// 0 = paint the stroke, 1 = write only its coverage, 2 = paint inside the mask
uniform float u_Round;			// 1 = round ends
uniform vec3 u_Colour;
uniform vec4 u_Stops;			// xyz = alpha at the start, middle and end, w = position of the middle, 0 to 1
uniform vec4 u_Way;				// start point (xy) and end point (zw) of the alpha gradient, in pixels

varying vec4 var_Within;
varying vec2 var_Pixel;

float covered()
{
	float wide = var_Within.y, along = var_Within.z, whole = var_Within.w;

	if (u_Round > 0.5)
	{
		vec2 away = vec2(var_Within.x, along - clamp(along, 0.0, whole));
		return clamp(wide - length(away) + 0.5, 0.0, 1.0) * min(2.0 * wide, 1.0);
	}
	float sides = clamp(wide - var_Within.x + 0.5, 0.0, 1.0) + clamp(wide + var_Within.x + 0.5, 0.0, 1.0) - 1.0;
	float ends = clamp(along + 0.5, 0.0, 1.0) + clamp(whole - along + 0.5, 0.0, 1.0) - 1.0;
	return max(sides, 0.0) * max(ends, 0.0);
}

void main()
{
	if (u_Mode > 0.5 && u_Mode < 1.5)
	{
		gl_FragColor = vec4(covered());
		return;
	}

	vec2 way = u_Way.zw - u_Way.xy;
	float gone = clamp(dot(var_Pixel - u_Way.xy, way) / max(dot(way, way), 0.0001), 0.0, 1.0);
	float alpha = gone < u_Stops.w ? mix(u_Stops.x, u_Stops.y, gone / u_Stops.w) : mix(u_Stops.y, u_Stops.z, (gone - u_Stops.w) / max(1.0 - u_Stops.w, 0.0001));

	alpha *= u_Mode > 1.5 ? texture2D(u_Mask, var_Within.xy).a : covered();
	gl_FragColor = vec4(u_Colour, 1.0) * alpha;
}

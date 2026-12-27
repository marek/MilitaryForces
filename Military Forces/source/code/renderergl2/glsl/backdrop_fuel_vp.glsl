attribute vec3 attr_Position;
attribute vec4 attr_TexCoord0;	// xy: place in the picture, z: frame, w: blend to the next frame
attribute vec4 attr_TexCoord1;	// x: 0 = smoke, 1 = ball, 2 = flames, y: burnt part, z: flame variant or brightness of the soot
attribute vec4 attr_Color;

varying vec4 var_Place;
varying vec3 var_What;
varying vec4 var_Colour;

void main()
{
	var_Place = attr_TexCoord0;
	var_What = attr_TexCoord1.xyz;
	var_Colour = attr_Color;
	gl_Position = vec4(attr_Position.xy, 0.0, 1.0);
}

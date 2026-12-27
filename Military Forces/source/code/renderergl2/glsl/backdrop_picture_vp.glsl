attribute vec3 attr_Position;
attribute vec4 attr_TexCoord0;

varying vec2 var_Place;

void main()
{
	var_Place = attr_TexCoord0.xy;
	gl_Position = vec4(attr_Position.xy, 0.0, 1.0);
}

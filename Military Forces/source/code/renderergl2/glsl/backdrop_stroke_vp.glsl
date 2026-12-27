attribute vec3 attr_Position;	// in display pixels
attribute vec4 attr_TexCoord0;	// distance from the middle of the stroke, half its width, distance along it, its length

uniform vec2 u_Size;			// size of the display in pixels

varying vec4 var_Within;
varying vec2 var_Pixel;

void main()
{
	var_Within = attr_TexCoord0;
	var_Pixel = attr_Position.xy;
	gl_Position = vec4(2.0 * attr_Position.x / u_Size.x - 1.0, 1.0 - 2.0 * attr_Position.y / u_Size.y, 0.0, 1.0);
}

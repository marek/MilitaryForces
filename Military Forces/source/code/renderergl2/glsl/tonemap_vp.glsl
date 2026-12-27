attribute vec3 attr_Position;
attribute vec4 attr_TexCoord0;

uniform mat4   u_ModelViewProjectionMatrix;
uniform vec3   u_ToneMinAvgMaxLinear;

varying vec2   var_TexCoords;
varying float  var_InvRange;

void main()
{
	gl_Position = u_ModelViewProjectionMatrix * vec4(attr_Position, 1.0);
	var_TexCoords = attr_TexCoord0.st;
	var_InvRange = 1.0 / (u_ToneMinAvgMaxLinear.z - u_ToneMinAvgMaxLinear.x);
}

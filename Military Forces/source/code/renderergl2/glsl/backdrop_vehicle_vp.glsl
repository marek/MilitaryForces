attribute vec3 attr_Position;
attribute vec3 attr_Normal;
attribute vec4 attr_TexCoord0;

uniform mat4 u_Place;
uniform float u_Ground;
uniform vec3 u_Camera;			// horizon as a fraction of the painting's height, lens length, camera height
uniform vec3 u_Overhead;		// direction to the light
uniform float u_Mode;			// 0 = the vehicle, 1 = its shadow on the ground, 2 = its reflection

varying vec3 var_Normal;
varying vec3 var_View;
varying vec3 var_Model;
varying vec3 var_Skin;			// xy: texture coordinates, z: height above the ground

const float aspect = 0.5625;	// height / width of the painting
const float nearest = 0.5, farthest = 20000.0;	// metres, near and far clip distance

void main()
{
	vec4 world = u_Place * vec4(attr_Position, 1.0);
	vec3 normal = mat3(u_Place) * attr_Normal;
	float over = world.z - u_Ground;

	if (u_Mode > 0.5 && u_Mode < 1.5)
	{
		world.xyz -= u_Overhead * (over / u_Overhead.z);
		world.z = u_Ground + 0.02;
	}
	if (u_Mode > 1.5)
	{
		world.z = 2.0 * u_Ground - world.z;
		normal.z = -normal.z;
	}
	vec3 view = vec3(world.x, world.y, world.z - u_Camera.z);

	var_Normal = normal;
	var_View = view;
	var_Model = attr_Position;
	var_Skin = vec3(attr_TexCoord0.xy, over);
	gl_Position = vec4(2.0 * u_Camera.y * view.x * aspect, (1.0 - 2.0 * u_Camera.x) * view.y + 2.0 * u_Camera.y * view.z,
		(2.0 * (view.y - nearest) / farthest - 1.0) * view.y, view.y);
}

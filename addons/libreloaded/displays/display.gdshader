// A model's display (the model format's display, 4.17) drawn of its texture (DynamicTextureServer):
// the model material's look, lit, glowing of the text only of a material that glows. A display of a
// part repeated spans its copies: each copy shows its slice of the texture by its number
// (INSTANCE_CUSTOM.r, the part's own 0) - in the order its face's texture runs along the copies' way,
// so a face seen from the other side reads from the last
shader_type spatial;

uniform sampler2D drawing : source_color, filter_linear_mipmap;
uniform vec4 albedo_color : source_color = vec4(1.0);
uniform float roughness : hint_range(0.0, 1.0) = 1.0;
uniform float metallic : hint_range(0.0, 1.0) = 0.0;
uniform bool glowing = false;
uniform vec4 emission_color : source_color = vec4(1.0);
uniform float emission_energy = 1.0;
// the copies the texture spans, 1 of a display of no part repeated
uniform float copy_count = 1.0;
// the way the copies go in the mesh's frame
uniform vec3 step_direction = vec3(0.0);

varying float slice;

void vertex() {
	float copy = INSTANCE_CUSTOM.r;
	// the face's texture runs along the copies' way (its tangent the way its u grows), or against
	slice = dot(TANGENT, step_direction) < 0.0 ? copy_count - 1.0 - copy : copy;
}

void fragment() {
	vec4 drawn = texture(drawing, vec2((UV.x + slice) / copy_count, UV.y));
	ALBEDO = drawn.rgb * albedo_color.rgb;
	ROUGHNESS = roughness;
	METALLIC = metallic;
	if (glowing) {
		EMISSION = drawn.rgb * emission_color.rgb * emission_energy;
	}
}

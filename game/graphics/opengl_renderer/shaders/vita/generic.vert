attribute vec3 position_in;   // 0
attribute vec4 rgba_in;       // 1
attribute vec2 tex_coord_in;  // 2
attribute vec4 byte_info;     // 3

uniform float mat_32;
uniform vec3 fog_constants;
uniform vec4 scale;
uniform float mat_23;
uniform float mat_33;
uniform int use_full_matrix;
uniform mat4 full_matrix;
uniform vec4 hvdf_offset;
uniform int warp_sample_mode;

varying vec3 tex_coord;  // z is the fog
varying vec4 fragment_color;
varying vec3 tex_flags;  // tcc, decal, fog enable

void main() {
  vec4 transformed;
  if (use_full_matrix != 0) {
    transformed = -(full_matrix[0] * position_in.x + full_matrix[1] * position_in.y +
                    full_matrix[2] * position_in.z + full_matrix[3]);
  } else {
    transformed.xyz = position_in * scale.xyz;
    transformed.z = transformed.z + mat_32;
    transformed.w = mat_23 * position_in.z + mat_33;
    transformed = -transformed;
  }

  float Q = fog_constants.x / transformed.w;
  float fog = 255.0 - clamp(hvdf_offset.w - transformed.w, fog_constants.y, fog_constants.z);

  tex_coord = vec3(tex_coord_in / 4096.0, fog);
  if (warp_sample_mode == 1) {
    tex_coord.y = (SCISSOR_HEIGHT / 512.0 - tex_coord.y) * SCISSOR_ADJUST;
  }

  transformed.xyz = transformed.xyz * Q + hvdf_offset.xyz;
  // convert from GS coordinates
  transformed.x = (transformed.x - 2048.0) / 256.0;
  transformed.y = (2048.0 - transformed.y) / 128.0;
  transformed.y = transformed.y * SCISSOR_ADJUST * HEIGHT_SCALE;
  transformed.z = transformed.z / 8388608.0 - 1.0;
  transformed.xyz = transformed.xyz * transformed.w;
  gl_Position = transformed;

  fragment_color = vec4(rgba_in.xyz, rgba_in.w * 2.0);

  // bit 0 is tcc, bit 1 is decal, bit 2 is fog.
  float bits = floor(byte_info.y + 0.5);
  float half_bits = floor(bits / 2.0);
  float quarter_bits = floor(half_bits / 2.0);
  tex_flags.x = bits - half_bits * 2.0;
  tex_flags.y = half_bits - quarter_bits * 2.0;
  tex_flags.z = quarter_bits - floor(quarter_bits / 2.0) * 2.0;
}

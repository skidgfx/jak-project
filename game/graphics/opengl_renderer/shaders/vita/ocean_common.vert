attribute vec3 position_in;   // 0
attribute vec4 rgba_in;       // 1
attribute vec3 tex_coord_in;  // 2
attribute float fog_in;       // 3

varying vec4 fragment_color;
varying vec4 tex_coord;  // w is the fog

uniform int bucket;

void main() {
  gl_Position = vec4((position_in.x - 0.5) * 16.0, -(position_in.y - 0.5) * 32.0 * SCISSOR_ADJUST * HEIGHT_SCALE,
                     position_in.z * 2.0 - 1.0, 1.0);
  fragment_color = vec4(rgba_in.xyz, rgba_in.w * 2.0);
  tex_coord = vec4(tex_coord_in, 0.0);

  if (bucket == 0) {
    fragment_color.xyz = fragment_color.xyz * 2.0;
    tex_coord.w = 255.0 - fog_in;
  } else if (bucket == 1) {
    fragment_color = fragment_color * 2.0;
  } else if (bucket == 3) {
    fragment_color = fragment_color * 2.0;
    tex_coord.w = 255.0 - fog_in;
  } else if (bucket == 4) {
    fragment_color.w = 0.0;
  }
}

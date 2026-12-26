attribute vec4 position_in;   // 0
attribute vec4 rgba_in;       // 1
attribute vec3 tex_coord_in;  // 2
attribute vec4 tex_info_in;   // 3
attribute float use_uv_in;    // 4

varying vec4 fragment_color;
varying vec4 tex_coord;  // w is the fog
varying vec4 tex_info;   // x is use_uv, y is tcc, z is decal, w is fog enable

uniform int offscreen_mode;

void main() {
  if (offscreen_mode == 1) {
    gl_Position = vec4((position_in.x - 0.453125) * 64.0, (position_in.y - 0.46484375) * 64.0,
                       position_in.z * 2.0 - 1.0, 1.0);
  } else {
    gl_Position = vec4((position_in.x - 0.5) * 16.0, -(position_in.y - 0.5) * 32.0 * SCISSOR_ADJUST * HEIGHT_SCALE,
                     position_in.z * 2.0 - 1.0, 1.0);
  }

  fragment_color = vec4(rgba_in.xyz, rgba_in.w * 2.0);
  tex_coord = vec4(tex_coord_in, 255.0 - position_in.w);
  tex_info = vec4(use_uv_in, tex_info_in.yzw);
}

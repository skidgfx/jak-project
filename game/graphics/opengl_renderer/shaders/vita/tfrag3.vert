attribute vec3 position_in;         // 0
attribute vec3 tex_coord_in;        // 1
attribute float time_of_day_index;  // 2

uniform vec4 hvdf_offset;
uniform vec4 cam_trans;
uniform mat4 pc_camera;
uniform float fog_min;
uniform float fog_max;
uniform int decal;

// The time of day colors are a 128 x 64 texture, sampled in the vertex shader.
uniform sampler2D tex_T10;

vec4 time_of_day(float index) {
  float color_y = floor(index / 128.0);
  float color_x = index - color_y * 128.0;
  return texture2DLod(tex_T10, vec2((color_x + 0.5) / 128.0, (color_y + 0.5) / 64.0), 0.0);
}

varying vec4 fragment_color;
varying vec3 tex_coord;  // z is the fog

void main() {
  vec3 vert = position_in - cam_trans.xyz;
  vec4 transformed = -(pc_camera[0] * vert.x + pc_camera[1] * vert.y + pc_camera[2] * vert.z);
  transformed.xyz = transformed.xyz - pc_camera[3].xyz;
  float fogginess = 255.0 - clamp(hvdf_offset.w - transformed.w, fog_min, fog_max);
  transformed.y = transformed.y * SCISSOR_ADJUST * HEIGHT_SCALE;
  gl_Position = transformed;

  vec4 tod = time_of_day(time_of_day_index);
  fragment_color = vec4(tod.xyz * 2.0, tod.w * 4.0);
  if (decal == 1) {
    // tfrag/tie always use TCC=RGB, so even with decal, alpha comes from fragment.
    fragment_color.xyz = vec3(1.0, 1.0, 1.0);
  }
  tex_coord = vec3(tex_coord_in.xy, fogginess);
}

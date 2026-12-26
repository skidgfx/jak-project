attribute vec3 position_in;         // 0
attribute vec3 tex_coord_in;        // 1
attribute float time_of_day_index;  // 2

uniform vec4 hvdf_offset;
uniform mat4 camera;
uniform float fog_constant;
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
  vec4 transformed = -(camera[0] * position_in.x + camera[1] * position_in.y +
                       camera[2] * position_in.z + camera[3]);
  float fogginess = 255.0 - clamp(hvdf_offset.w - transformed.w, fog_min, fog_max);
  transformed.xyz = transformed.xyz * (fog_constant / transformed.w) + hvdf_offset.xyz;
  // convert from GS coordinates
  transformed.x = (transformed.x - 2048.0) / 256.0;
  transformed.y = (2048.0 - transformed.y) / 128.0;
  transformed.y = transformed.y * SCISSOR_ADJUST * HEIGHT_SCALE;
  transformed.z = transformed.z / 8388608.0 - 1.0;
  transformed.xyz = transformed.xyz * transformed.w;
  gl_Position = transformed;

  vec4 tod = time_of_day(time_of_day_index);
  fragment_color = vec4(tod.xyz * 2.0, tod.w * 4.0);
  if (decal == 1) {
    // tfrag/tie always use TCC=RGB, so even with decal, alpha comes from fragment.
    fragment_color.xyz = vec3(1.0, 1.0, 1.0);
  }
  tex_coord = vec3(tex_coord_in.xy, fogginess);
}

// The CPU does the work of the original shader for every corner, see Sprite3::transform_vertices.
attribute vec4 position_in;   // 0
attribute vec4 tex_coord_in;  // 1
attribute vec4 rgba;          // 2

varying vec4 fragment_color;
varying vec3 tex_coord;  // z is 1 to use the texture's alpha

void main() {
  fragment_color = rgba;
  tex_coord = tex_coord_in.xyz;

  // convert from GS coordinates
  vec4 transformed = position_in;
  transformed.x = (transformed.x - 2048.0) / 256.0;
  transformed.y = (2048.0 - transformed.y) / 128.0;
  transformed.y = transformed.y * SCISSOR_ADJUST * HEIGHT_SCALE;
  transformed.z = transformed.z / 8388608.0 - 1.0;
  transformed.xyz = transformed.xyz * transformed.w;
  gl_Position = transformed;
}

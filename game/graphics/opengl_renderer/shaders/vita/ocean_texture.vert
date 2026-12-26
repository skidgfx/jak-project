attribute vec2 position_in;   // 0
attribute vec4 rgba_in;       // 1
attribute vec2 tex_coord_in;  // 2

varying vec4 fragment_color;
varying vec2 tex_coord;

void main() {
  // inputs are 0 - 2048.
  gl_Position = vec4((position_in - vec2(1024.0, 1024.0)) / 1024.0, 0.5, 1.0);
  fragment_color = vec4(rgba_in.xyz * 2.0, 1.0);
  tex_coord = tex_coord_in;
}

attribute vec2 position_in;   // 0
attribute vec2 tex_coord_in;  // 1

varying vec2 tex_coord;
uniform float scale;

void main() {
  gl_Position = vec4(position_in * scale - vec2(1.0 - scale, 1.0 - scale), 0.5, 1.0);
  tex_coord = tex_coord_in;
}

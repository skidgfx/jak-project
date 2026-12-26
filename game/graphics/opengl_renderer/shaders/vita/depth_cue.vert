attribute vec2 xy_in;  // 0
attribute vec2 st_in;  // 1

uniform vec4 u_color;
uniform float u_depth;

varying vec4 fragment_color;
varying vec2 tex_coord;

void main() {
  fragment_color = u_color * 2.0;
  tex_coord = st_in;
  // convert from [0,1] to clip-space
  gl_Position = vec4(xy_in * 2.0 - vec2(1.0, 1.0), u_depth * 2.0 - 1.0, 1.0);
}

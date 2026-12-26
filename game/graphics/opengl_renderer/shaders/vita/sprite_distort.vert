attribute vec3 position;  // 0
attribute vec2 st_in;     // 1

uniform vec4 u_color;

varying vec4 fragment_color;
varying vec2 tex_coord;

void main() {
  fragment_color = u_color * 2.0;
  tex_coord = st_in;
  gl_Position = vec4((position.x - 2048.0) / 256.0, (2048.0 - position.y) / 128.0,
                     position.z / 8388608.0 - 1.0, 1.0);
  gl_Position.y = gl_Position.y * HEIGHT_SCALE;
}

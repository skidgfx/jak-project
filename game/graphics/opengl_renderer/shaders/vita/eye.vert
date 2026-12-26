attribute vec4 xyst_in;  // 0

varying vec2 tex_coord;

void main() {
  gl_Position = vec4((xyst_in.x - 768.0) / 256.0, (xyst_in.y - 768.0) / 256.0, 0.0, 1.0);
  tex_coord = xyst_in.zw;
}

varying vec4 fragment_color;
varying vec2 tex_coord;
uniform sampler2D framebuffer_tex;

void main() {
  // the texture coordinates are for a 512 line framebuffer
  vec2 coord = vec2(tex_coord.x, (1.0 - tex_coord.y) - (1.0 - SCISSOR_HEIGHT / 512.0) / 2.0);
  gl_FragColor = fragment_color * texture2D(framebuffer_tex, coord);
}

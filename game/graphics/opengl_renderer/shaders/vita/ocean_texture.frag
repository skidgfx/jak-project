varying vec4 fragment_color;
varying vec2 tex_coord;
uniform sampler2D tex_T0;

void main() {
  gl_FragColor = fragment_color * texture2D(tex_T0, tex_coord);
}

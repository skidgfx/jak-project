varying vec4 fragment_color;
varying vec2 tex_coord;
uniform sampler2D tex;

void main() {
  gl_FragColor = fragment_color * texture2D(tex, tex_coord);
}

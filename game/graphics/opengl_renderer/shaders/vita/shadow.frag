uniform vec4 shadow_color;

void main() {
  gl_FragColor = shadow_color * 2.0;
}

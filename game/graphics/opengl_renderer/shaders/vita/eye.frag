varying vec2 tex_coord;
uniform sampler2D tex_T0;

void main() {
  vec4 T0 = texture2D(tex_T0, tex_coord);
  gl_FragColor = vec4(T0.xyz, T0.w * 2.0);
}

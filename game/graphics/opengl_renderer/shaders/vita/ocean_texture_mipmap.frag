varying vec2 tex_coord;
uniform float alpha_intensity;
uniform sampler2D tex_T0;

void main() {
  vec4 T0 = texture2D(tex_T0, tex_coord);
  gl_FragColor = vec4(T0.xyz, T0.w * alpha_intensity);
}

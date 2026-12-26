varying vec4 fragment_color;
varying vec3 tex_coord;
uniform sampler2D tex_T0;
uniform float alpha_min;
uniform float alpha_max;

void main() {
  vec4 T0 = texture2D(tex_T0, tex_coord.xy);
  if (tex_coord.z < 0.5) {
    T0.w = 1.0;
  }
  vec4 result = fragment_color * T0;
  if (result.w < alpha_min || result.w > alpha_max) {
    discard;
  }
  gl_FragColor = result;
}

varying vec4 fragment_color;
varying vec3 tex_coord;

uniform sampler2D tex_T0;
uniform float alpha_min;
uniform float alpha_max;
uniform vec4 fog_color;

void main() {
  vec4 result = fragment_color * texture2D(tex_T0, tex_coord.xy);
  if (result.w < alpha_min || result.w > alpha_max) {
    discard;
  }
  result.xyz = mix(result.xyz, fog_color.xyz, clamp(tex_coord.z * fog_color.w, 0.0, 1.0));
  gl_FragColor = result;
}

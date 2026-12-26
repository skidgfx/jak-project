varying vec3 tex_coord;
varying vec4 fragment_color;
varying vec3 tex_flags;

uniform float alpha_reject;
uniform float color_mult;
uniform vec4 fog_color;
uniform sampler2D tex_T0;

void main() {
  vec4 T0 = texture2D(tex_T0, tex_coord.xy);
  vec4 result;
  if (tex_flags.y > 0.5) {
    // decal
    result = vec4(T0.xyz, T0.w * 2.0);
  } else {
    // modulate
    result = fragment_color * T0 * 2.0;
  }
  if (tex_flags.x < 0.5) {
    // no tcc: the texture has no alpha
    result.w = fragment_color.w * 2.0;
  }
  if (result.w < alpha_reject) {
    discard;
  }
  result.xyz = result.xyz * color_mult;
  if (tex_flags.z > 0.5) {
    result.xyz = mix(result.xyz, fog_color.xyz, clamp(fog_color.w * tex_coord.z, 0.0, 1.0));
  }
  gl_FragColor = result;
}

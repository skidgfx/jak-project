varying vec4 fragment_color;
varying vec4 tex_coord;

uniform vec4 fog_color;
uniform int bucket;
uniform sampler2D tex_T0;

void main() {
  vec4 T0 = texture2D(tex_T0, tex_coord.xy / tex_coord.z);
  vec4 result = fragment_color * T0;
  if (bucket == 0) {
    result.w = fragment_color.w;
  }
  // the fog is always 0 in the buckets without fog
  result.xyz = mix(result.xyz, fog_color.xyz, clamp(fog_color.w * tex_coord.w, 0.0, 1.0));
  gl_FragColor = result;
}

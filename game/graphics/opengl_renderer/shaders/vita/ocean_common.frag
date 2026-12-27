varying vec4 fragment_color;
varying vec4 tex_coord;

uniform vec4 fog_color;
uniform int bucket;
uniform sampler2D tex_T0;
uniform sampler2D tex_small;

void main() {
  vec2 st = tex_coord.xy / tex_coord.z;
  vec4 T0 = texture2D(tex_T0, st);
  if (bucket == 3) {
    // The version for PC has mipmaps with less alpha, to fade out the waves and the reflections with
    // distance. Do the same with the level that it would use, for a texture of 128 x 128 pixels.
    vec2 dx = dFdx(st) * 128.0;
    vec2 dy = dFdy(st) * 128.0;
    float level = 0.5 * log2(max(dot(dx, dx), dot(dy, dy)) + 0.0001);
    float detail = clamp(1.0 - 0.51 * level, 0.0, 1.0);
    T0.xyz = mix(texture2D(tex_small, st).xyz, T0.xyz, detail);
    T0.w = T0.w * detail;
  }
  vec4 result = fragment_color * T0;
  if (bucket == 0) {
    result.w = fragment_color.w;
  }
  // the fog is always 0 in the buckets without fog
  result.xyz = mix(result.xyz, fog_color.xyz, clamp(fog_color.w * tex_coord.w, 0.0, 1.0));
  gl_FragColor = result;
}

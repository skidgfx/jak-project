// The same as tfrag3, but without discard. The PS Vita can only skip pixels that are behind something
// if the shader never discards any, and this makes a big difference.
varying vec4 fragment_color;
varying vec3 tex_coord;

uniform sampler2D tex_T0;
uniform vec4 fog_color;

void main() {
  vec4 result = fragment_color * texture2D(tex_T0, tex_coord.xy);
  result.xyz = mix(result.xyz, fog_color.xyz, clamp(tex_coord.z * fog_color.w, 0.0, 1.0));
  gl_FragColor = result;
}

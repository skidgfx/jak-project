varying vec4 fragment_color;
varying vec3 tex_coord;
uniform sampler2D tex_T0;

void main() {
  vec4 T0 = texture2D(tex_T0, tex_coord.xy / tex_coord.z);
  gl_FragColor = vec4(fragment_color.xyz * T0.xyz, fragment_color.w);
}

varying vec2 tex_coord;
uniform sampler2D tex_T0;
uniform vec4 color_mult;
uniform vec4 color_add;

void main() {
  vec3 T0 = texture2D(tex_T0, tex_coord).xyz;
  gl_FragColor = vec4(T0 * color_mult.xyz * color_mult.w, 1.0) + color_add;
}

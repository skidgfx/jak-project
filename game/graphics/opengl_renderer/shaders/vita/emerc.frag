varying vec3 vtx_color;
varying vec2 tex_coord;
uniform sampler2D tex_T0;

void main() {
  vec4 T0 = texture2D(tex_T0, tex_coord);
  gl_FragColor = vec4(T0.xyz * vtx_color, T0.w * 2.0);
}

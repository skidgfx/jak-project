varying vec3 tex_coord;
uniform sampler2D tex_T0;

void main() {
  gl_FragColor = texture2D(tex_T0, tex_coord.xy) * tex_coord.z;
}

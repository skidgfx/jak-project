varying vec4 vtx_color;
varying vec3 tex_coord;
varying vec2 fade;

uniform sampler2D tex_T0;
uniform vec4 fog_color;
uniform int ignore_alpha;
uniform int decal_enable;

void main() {
  vec4 result = texture2D(tex_T0, tex_coord.xy);
  // all merc is tcc=rgba and modulate
  if (decal_enable == 0) {
    result = result * vtx_color;
  }
  result.w = result.w * fade.x + fade.y;
  if (ignore_alpha == 0) {
    if (result.w < 0.128) {
      discard;
    }
  }
  result.xyz = mix(result.xyz, fog_color.xyz, clamp(fog_color.w * tex_coord.z, 0.0, 1.0));
  gl_FragColor = result;
}

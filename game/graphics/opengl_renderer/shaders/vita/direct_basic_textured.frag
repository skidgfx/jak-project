varying vec4 fragment_color;
varying vec4 tex_coord;
varying vec4 tex_info;

uniform float alpha_min;
uniform float alpha_max;
uniform float color_mult;
uniform float alpha_mult;
uniform float ta0;
uniform int greater;
uniform vec4 fog_color;
uniform sampler2D tex_T20;

void main() {
  vec2 coord;
  if (tex_info.x > 0.5) {
    vec2 tex_size = vec2(textureSize(tex_T20, 0));
    coord = (tex_coord.xy / 16.0) / tex_size;
  } else {
    coord = tex_coord.xy / tex_coord.z;
  }
  vec4 T0 = texture2D(tex_T20, coord);
  if (T0.w == 0.0) {
    T0.w = ta0;
  }

  vec4 result;
  if (tex_info.z > 0.5) {
    // decal
    result = vec4(T0.xyz, T0.w * 2.0);
  } else {
    // modulate
    result = fragment_color * T0 * 2.0;
  }
  if (tex_info.y < 0.5) {
    // no tcc: the texture has no alpha
    result.w = fragment_color.w * 2.0;
  }
  result = vec4(result.xyz * color_mult, result.w * alpha_mult);
  if (greater != 0) {
    if (result.w <= alpha_min || result.w > alpha_max) {
      discard;
    }
  } else {
    if (result.w < alpha_min || result.w >= alpha_max) {
      discard;
    }
  }
  if (tex_info.w > 0.5) {
    result.xyz = mix(result.xyz, fog_color.xyz, clamp(fog_color.w * tex_coord.w, 0.0, 1.0));
  }
  gl_FragColor = result;
}

attribute vec3 position_in;  // 0
attribute vec4 rgba_in;      // 1

varying vec4 fragment_color;

void main() {
  gl_Position = vec4((position_in.x - 0.5) * 16.0, -(position_in.y - 0.5) * 32.0 * SCISSOR_ADJUST * HEIGHT_SCALE,
                     position_in.z * 2.0 - 1.0, 1.0);
  fragment_color = vec4(rgba_in.xyz, rgba_in.w * 2.0);
}

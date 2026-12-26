attribute vec3 position_in;  // 0

void main() {
  gl_Position = vec4((position_in.x - 0.5) * 16.0, -(position_in.y - 0.5) * 32.0 * SCISSOR_ADJUST,
                     position_in.z * 2.0 - 1.0, 1.0);
}

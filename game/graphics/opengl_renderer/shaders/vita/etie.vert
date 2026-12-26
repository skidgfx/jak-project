attribute vec3 position_in;  // 0
attribute vec4 normal_in;    // 3, 10 bits per component
attribute vec4 proto_tint;   // 4

uniform vec4 envmap_tod_tint;
uniform vec4 persp0;
uniform vec4 persp1;
uniform mat4 cam_no_persp;

varying vec4 fragment_color;
varying vec3 tex_coord;  // z is the fog, unused

float signed_10_bits(float value) {
  if (value > 511.5) {
    value = value - 1024.0;
  }
  return value / 511.0;
}

vec3 unpack_normal(vec4 bytes) {
  // the 32-bit value is x, y, z from the lowest to the highest bits.
  float y_low = floor(bytes.y / 4.0);
  float z_low = floor(bytes.z / 16.0);
  float w_low = floor(bytes.w / 64.0);
  float x = bytes.x + (bytes.y - y_low * 4.0) * 256.0;
  float y = y_low + (bytes.z - z_low * 16.0) * 64.0;
  float z = z_low + (bytes.w - w_low * 64.0) * 16.0;
  return vec3(signed_10_bits(x), signed_10_bits(y), signed_10_bits(z));
}

void main() {
  vec3 normal = unpack_normal(normal_in);
  vec3 nrm = cam_no_persp[0].xyz * normal.x + cam_no_persp[1].xyz * normal.y +
             cam_no_persp[2].xyz * normal.z;
  vec4 view = cam_no_persp[0] * position_in.x + cam_no_persp[1] * position_in.y +
              cam_no_persp[2] * position_in.z + cam_no_persp[3];

  // environment map coordinates, see the comments in the normal version of this shader.
  nrm.z = nrm.z - 1.0;
  float nrm_dot = dot(view.xyz, nrm);
  vec3 rfl = view.xyz * nrm.z;
  float Q_envmap = -0.5 / length(rfl);
  tex_coord = vec3((nrm.xy * nrm_dot + rfl.xy) * Q_envmap + vec2(0.5, 0.5), 0.0);

  vec4 transformed = vec4(persp1.x * view.x, persp1.y * view.y, persp1.z, persp1.w);
  transformed = transformed + persp0 * view.z;
  transformed.xyz = transformed.xyz / transformed.w;
  // convert from GS coordinates
  transformed.x = (transformed.x - 2048.0) / 256.0;
  transformed.y = (2048.0 - transformed.y) / 128.0;
  transformed.y = transformed.y * SCISSOR_ADJUST * HEIGHT_SCALE;
  transformed.z = transformed.z / 8388608.0 - 1.0;
  transformed.xyz = transformed.xyz * transformed.w;
  gl_Position = transformed;

  fragment_color = proto_tint * envmap_tod_tint;
}

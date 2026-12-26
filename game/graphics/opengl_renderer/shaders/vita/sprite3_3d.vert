attribute vec4 xyz_sx;        // 0
attribute vec4 quat_sy;       // 1
attribute vec4 rgba;          // 2
attribute vec2 flags_matrix;  // 3
attribute vec4 tex_info_in;   // 4

uniform vec4 hvdf_offset;
uniform mat4 camera;
uniform mat4 hud_matrix;
uniform vec4 hud_hvdf_offset;
uniform vec4 hud_hvdf_user[75];
uniform float pfog0;
uniform float fog_min;
uniform float min_scale;
uniform float max_scale;
uniform float deg_to_rad;
uniform float inv_area;
uniform vec4 basis_x;
uniform vec4 basis_y;
uniform vec4 xy_array[8];
uniform vec4 xyz_array[4];
uniform vec4 st_array[4];

varying vec4 fragment_color;
varying vec3 tex_coord;  // z is 1 to use the texture's alpha

void main() {
  vec3 position = xyz_sx.xyz;
  vec3 quat = quat_sy.xyz;
  int vert_id = int(tex_info_in.z + 0.5);
  float rendermode = tex_info_in.w;  // 1: 2D, 2: HUD, 3: 3D
  int hud_id = int(flags_matrix.y + 0.5);

  vec4 transformed;
  if (rendermode > 1.5 && rendermode < 2.5) {
    transformed = hud_matrix[0] * position.x + hud_matrix[1] * position.y +
                  hud_matrix[2] * position.z + hud_matrix[3];
  } else {
    transformed =
        camera[0] * position.x + camera[1] * position.y + camera[2] * position.z + camera[3];
  }
  float Q = pfog0 / transformed.w;

  // fade out small sprites
  vec2 scales = vec2(xyz_sx.w, quat_sy.w) * Q;
  vec4 color = rgba;
  color.w = color.w * min(scales.y * scales.x * inv_area, 1.0);
  fragment_color = vec4(color.xyz * 2.0, color.w * 4.0);

  if (rendermode > 2.5) {
    // 3D sprites
    float qr = sqrt(abs(1.0 - dot(quat, quat)));
    vec3 rot0 = vec3(1.0 - 2.0 * (quat.y * quat.y + quat.z * quat.z),
                     2.0 * (quat.x * quat.y + quat.z * qr),
                     2.0 * (quat.x * quat.z - quat.y * qr));
    vec3 rot1 = vec3(2.0 * (quat.x * quat.y - quat.z * qr),
                     1.0 - 2.0 * (quat.x * quat.x + quat.z * quat.z),
                     2.0 * (quat.y * quat.z + quat.x * qr));
    vec3 rot2 = vec3(2.0 * (quat.x * quat.z + quat.y * qr),
                     2.0 * (quat.y * quat.z - quat.x * qr),
                     1.0 - 2.0 * (quat.x * quat.x + quat.y * quat.y));
    vec4 off = xyz_array[vert_id];
    vec3 pos = position + rot0 * (off.x * xyz_sx.w) + rot1 * off.y + rot2 * (off.z * quat_sy.w);
    transformed = -(camera[0] * pos.x + camera[1] * pos.y + camera[2] * pos.z + camera[3]);
    transformed.xyz = transformed.xyz * (pfog0 / transformed.w) + hvdf_offset.xyz;
  } else {
    transformed.xyz = transformed.xyz * Q;
    if (rendermode < 1.5) {
      // 2D sprites
      transformed = transformed + hvdf_offset;
      transformed.w = max(transformed.w, fog_min);
      scales = clamp(scales, min_scale, max_scale);
    } else {
      // HUD sprites. There is no max scale.
      if (hud_id == 0) {
        transformed = transformed + hud_hvdf_offset;
      } else {
        transformed = transformed + hud_hvdf_user[hud_id - 1];
      }
      scales = max(scales, vec2(min_scale, min_scale));
    }

    float angle = quat.z * deg_to_rad;
    float sp_sin = sin(angle);
    float sp_cos = cos(angle);
    float flag = flags_matrix.x - floor(flags_matrix.x / 16.0) * 16.0;
    vec4 corner = xy_array[int(tex_info_in.z + flag + 0.5)];
    vec4 axis_x = (basis_x * sp_cos - basis_y * sp_sin) * scales.x;
    vec4 axis_y = (basis_x * sp_sin + basis_y * sp_cos) * scales.y;
    transformed = transformed + axis_x * corner.x + axis_y * corner.y;
  }

  tex_coord = vec3(st_array[vert_id].xy, tex_info_in.y);

  // convert from GS coordinates
  transformed.x = (transformed.x - 2048.0) / 256.0;
  transformed.y = (2048.0 - transformed.y) / 128.0;
  transformed.y = transformed.y * SCISSOR_ADJUST * HEIGHT_SCALE;
  transformed.z = transformed.z / 8388608.0 - 1.0;
  transformed.xyz = transformed.xyz * transformed.w;
  gl_Position = transformed;
}

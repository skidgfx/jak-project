attribute vec3 position_in;  // 0
attribute vec3 normal_in;    // 1
attribute vec3 weights_in;   // 2
attribute vec3 mats;         // 5

uniform vec4 hvdf_offset;
uniform vec4 fog_constants;
uniform mat4 perspective_matrix;
uniform vec4 fade;

// Each bone is 8 vectors: the 4 columns of the matrix, the 3 columns of the rotation, and padding.
UNIFORM_BLOCK ub_bones {
  vec4 bones[1024];
} BONES;

vec4 bone_position(float bone, vec3 pt) {
  int i = int(bone * 8.0 + 0.5);
  return BONES.bones[i] * pt.x + BONES.bones[i + 1] * pt.y + BONES.bones[i + 2] * pt.z + BONES.bones[i + 3];
}

vec3 bone_normal(float bone, vec3 nrm) {
  int i = int(bone * 8.0 + 0.5);
  return BONES.bones[i + 4].xyz * nrm.x + BONES.bones[i + 5].xyz * nrm.y + BONES.bones[i + 6].xyz * nrm.z;
}

varying vec3 vtx_color;
varying vec2 tex_coord;

void main() {
  vec4 view = bone_position(mats.x, position_in) * weights_in.x;
  vec3 nrm = bone_normal(mats.x, normal_in) * weights_in.x;

  // game may send garbage bones if the weight is 0, don't let NaNs sneak in.
  if (weights_in.y > 0.0) {
    view = view + bone_position(mats.y, position_in) * weights_in.y;
    nrm = nrm + bone_normal(mats.y, normal_in) * weights_in.y;
  }
  if (weights_in.z > 0.0) {
    view = view + bone_position(mats.z, position_in) * weights_in.z;
    nrm = nrm + bone_normal(mats.z, normal_in) * weights_in.z;
  }
  nrm = normalize(nrm);

  vec4 transformed = -(perspective_matrix[0] * view.x + perspective_matrix[1] * view.y +
                       perspective_matrix[2] * view.z + perspective_matrix[3] * view.w);

  // environment map coordinates, see the comments in the normal version of this shader.
  vec3 unperspect = vec3(transformed.x / perspective_matrix[0].x,
                         transformed.y / perspective_matrix[1].y,
                         transformed.w / perspective_matrix[2].w);
  nrm.z = nrm.z - 1.0;
  float scale = dot(unperspect, nrm) / nrm.z;
  vec3 reflected = unperspect + nrm * scale;
  tex_coord = vec2(0.5, 0.5) - reflected.xy * (0.5 / length(reflected));

  float Q = fog_constants.x / transformed.w;
  transformed.xyz = transformed.xyz * Q + hvdf_offset.xyz;
  // convert from GS coordinates
  transformed.x = (transformed.x - 2048.0) / 256.0;
  transformed.y = (2048.0 - transformed.y) / 128.0;
  transformed.y = transformed.y * SCISSOR_ADJUST * HEIGHT_SCALE;
  transformed.z = transformed.z / 8388608.0 - 1.0;
  transformed.xyz = transformed.xyz * transformed.w;
  gl_Position = transformed;

  vtx_color = fade.xyz * 2.0;
}

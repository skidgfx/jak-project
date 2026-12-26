attribute vec3 xyz_in;            // 0, position from sine table
attribute vec2 st_in;             // 1, tex coord from sine table
attribute vec4 instance_xyz_s;    // 2, sprite position + texture S-coord
attribute vec4 instance_scale_t;  // 3, sprite scale + texture T-coord

uniform vec4 u_color;

varying vec4 fragment_color;
varying vec2 tex_coord;

void main() {
  fragment_color = u_color * 2.0;

  // Every slice has 5 vertices: 2 scaled by sizeX, 2 scaled by sizeY (sizeZ for tex coords), and
  // the center vertex, which isn't modified.
  float vert_id = float(gl_VertexID);
  float slice_vert_id = vert_id - floor(vert_id / 5.0) * 5.0;
  vec2 scales = vec2(0.0, 0.0);
  if (slice_vert_id < 1.5) {
    scales = instance_scale_t.xx;
  } else if (slice_vert_id < 3.5) {
    scales = instance_scale_t.yz;
  }

  tex_coord = vec2(instance_xyz_s.w, instance_scale_t.w) + st_in * scales.y;
  vec3 position = instance_xyz_s.xyz + xyz_in * scales.x;
  gl_Position = vec4((position.x - 2048.0) / 256.0, (2048.0 - position.y) / 128.0,
                     position.z / 8388608.0 - 1.0, 1.0);
  gl_Position.y = gl_Position.y * HEIGHT_SCALE;
}

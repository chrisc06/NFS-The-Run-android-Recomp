#version 450

// Reload a full 1024x560 RGBA8 G-buffer from the authoritative guest
// image. A draw can need the texture between writes to its two halves.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, rgba8) uniform writeonly image2D target;
layout(set = 1, binding = 0, std430) readonly buffer GuestMemory {
  uint color[];
};

// GetTiledOffset2D(x, y, 1024, 2) in 32-bit words.
uint guest_word(uint x, uint y) {
  uint tile = ((y >> 5) << 15) | ((x >> 5) << 10);
  uint row = ((y & 30u) << 5) | ((y & 1u) << 2);
  uint col = ((x & 28u) << 1) | (x & 3u);
  return tile | row | (col ^ ((y & 8u) << 2));
}

void main() {
  uvec2 xy = gl_GlobalInvocationID.xy;
  // k8in32 reverses all four guest bytes. Both UNORM and SNORM sampling
  // views use the exact same underlying bytes.
  vec4 value = unpackUnorm4x8(color[guest_word(xy.x, xy.y)]).abgr;
  imageStore(target, ivec2(xy), value);
}

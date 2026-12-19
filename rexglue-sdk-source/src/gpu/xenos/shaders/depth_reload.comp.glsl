#version 450

// Reload the 1024x560 D24FS8 surface directly from guest memory. A draw
// may sample the full image between resolves of its left and right halves.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, r32f) uniform writeonly image2D target;
layout(set = 1, binding = 0, std430) readonly buffer GuestMemory {
  uint depth_stencil[];
};

// GetTiledOffset2D(x, y, 1024, 2) in 32-bit words.
uint guest_word(uint x, uint y) {
  uint tile = ((y >> 5) << 15) | ((x >> 5) << 10);
  uint row = ((y & 30u) << 5) | ((y & 1u) << 2);
  uint col = ((x & 28u) << 1) | (x & 3u);
  return tile | row | (col ^ ((y & 8u) << 2));
}

float decode_depth(uint word) {
  // k8in32 followed by dropping the stencil byte.
  uint depth = ((word & 255u) << 16) | (word & 0xFF00u) | ((word >> 16) & 255u);
  if (depth == 0u) return 0.0;

  // Match the SDK's depth-float loader, including the 20-bit subnormals.
  uint mantissa = depth & 0xFFFFFu;
  uint exponent = depth >> 20;
  if (exponent == 0u) {
    uint high = uint(findMSB(mantissa));
    exponent = high - 19u;
    mantissa = (mantissa << (20u - high)) & 0xFFFFFu;
  }
  return uintBitsToFloat(((exponent + 112u) << 23) | (mantissa << 3));
}

void main() {
  uvec2 xy = gl_GlobalInvocationID.xy;
  float depth = decode_depth(depth_stencil[guest_word(xy.x, xy.y)]);
  imageStore(target, ivec2(xy), vec4(depth));
}

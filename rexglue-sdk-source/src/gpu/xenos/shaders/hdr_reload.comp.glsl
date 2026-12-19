#version 450

// Use a UINT view to keep every bit of the source RGBA16F payload,
// including denormals, NaNs, and signed zero. Sampling uses SFLOAT.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, rgba16ui) uniform writeonly uimage2D target;
layout(set = 1, binding = 0, std430) readonly buffer GuestMemory {
  uvec2 pixels[];
};
layout(push_constant) uniform SourceLayout { uint pitch_tiles; };

// GetTiledOffset2D(x, y, pitch, 3) in pairs of 32-bit words.
uint guest_pixel(uint x, uint y) {
  uint tile = ((y >> 5) * pitch_tiles + (x >> 5)) << 10;
  uint row = ((y & 1u) << 1) | ((y & 6u) << 5) |
             ((y & 8u) << 6) | ((y & 16u) << 4);
  uint col = (x & 1u) | ((x & 2u) << 1) | ((x & 4u) << 3) | (x & 24u);
  return tile | row | (col ^ ((y & 8u) << 1));
}

void main() {
  uvec2 xy = gl_GlobalInvocationID.xy;
  uvec2 words = pixels[guest_pixel(xy.x, xy.y)];
  uvec2 lanes = ((words & 0x00FF00FFu) << 8) | ((words >> 8) & 0x00FF00FFu);
  imageStore(target, ivec2(xy), uvec4(lanes & 65535u, lanes >> 16).xzyw);
}

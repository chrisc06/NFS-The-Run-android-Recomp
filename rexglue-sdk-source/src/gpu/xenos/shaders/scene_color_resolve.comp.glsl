#version 450
#extension GL_EXT_samplerless_texture_functions : require

// Only complete 1024x576 single-sample RGBA8 copies with red and blue swapped.
// Dispatch 128x72 groups. The texture and resolve must agree on byte order.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, rgba8) uniform writeonly image2D sampled_color;
layout(set = 1, binding = 0) uniform texture2D source_color;
layout(set = 2, binding = 0, std430) writeonly buffer GuestMemory {
  uint color[];
};
layout(push_constant) uniform SourceOrigin { uvec2 origin; uint endian; };

// GetTiledOffset2D(x, y, 1024, 2) in 32-bit words. 32x32 tiles are
// contiguous. Within each tile, row bit 3 toggles the bank chosen by x.
uint guest_word(uint x, uint y) {
  uint tile = ((y >> 5) << 15) | ((x >> 5) << 10);
  uint row = ((y & 30u) << 5) | ((y & 1u) << 2);
  uint col = ((x & 28u) << 1) | (x & 3u);
  return tile | row | (col ^ ((y & 8u) << 2));
}

void main() {
  uvec2 xy = gl_GlobalInvocationID.xy;
  ivec2 src = ivec2(origin + xy);
  vec4 value = texelFetch(source_color, src, 0).bgra;
  imageStore(sampled_color, ivec2(xy), value);
  // For k8in32, reverse the bytes of the already channel-swapped word.
  color[guest_word(xy.x, xy.y)] = packUnorm4x8(endian == 2u ? value.abgr : value);
}

#version 450
#extension GL_EXT_samplerless_texture_functions : require

// One 512x560 single-sample RGBA8 half of a 1024-pixel-wide surface.
// Dispatch 64x70 groups. The destination buffer starts at this half's
// first tile. Preserve the opposite half and the final 16 rows of padding.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 1, binding = 0) uniform texture2D source_color;
layout(set = 0, binding = 0, std430) writeonly buffer GuestMemory {
  uint color[];
};
layout(push_constant) uniform SourceOrigin { uvec2 origin; uint swap_rb; };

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
  vec4 value = texelFetch(source_color, src, 0);
  if (swap_rb != 0u) value = value.bgra;
  // k8in32 reverses all four bytes after the optional red/blue swap.
  color[guest_word(xy.x, xy.y)] = packUnorm4x8(value.abgr);
}

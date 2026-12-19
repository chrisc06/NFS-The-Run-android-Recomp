#version 450
#extension GL_EXT_samplerless_texture_functions : require

// One 512x560 single-sample RGBA8 half of a 1024-pixel-wide surface.
// With KEEP_HALF_IMAGE, the buffer spans the whole surface. Update
// the same 512 columns in the already valid sampling image and in guest
// memory. Otherwise the buffer starts at this half's first tile.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 1, binding = 0) uniform texture2D source_color;
#ifdef KEEP_HALF_IMAGE
layout(set = 0, binding = 0, rgba8) uniform writeonly image2D target;
layout(set = 2, binding = 0, std430) writeonly buffer GuestMemory {
#else
layout(set = 0, binding = 0, std430) writeonly buffer GuestMemory {
#endif
  uint color[];
};
layout(push_constant) uniform SourceOrigin {
  uvec2 origin;
  uint swap_rb;
#ifdef KEEP_HALF_IMAGE
  uint dst_x;
#endif
};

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
#ifdef KEEP_HALF_IMAGE
  xy.x += dst_x;
  imageStore(target, ivec2(xy), value);
#endif
  // k8in32 reverses all four bytes after the optional red/blue swap.
  color[guest_word(xy.x, xy.y)] = packUnorm4x8(value.abgr);
}

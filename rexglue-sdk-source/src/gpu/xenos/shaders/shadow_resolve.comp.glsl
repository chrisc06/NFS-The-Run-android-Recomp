#version 450
#extension GL_EXT_samplerless_texture_functions : require

// Full 1024x1024 single-sample D24S8 cascades only. Dispatch 128x128 groups.
// Use the same host depth/stencil views as the normal EDRAM dump.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, r32f) uniform writeonly image2D sampled_depth;
layout(set = 1, binding = 0) uniform texture2D source_depth;
layout(set = 1, binding = 1) uniform utexture2D source_stencil;
layout(set = 2, binding = 0, std430) writeonly buffer GuestMemory {
  uint d24s8[];
};
layout(push_constant) uniform SourceOrigin { uvec2 origin; };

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
  float z = texelFetch(source_depth, src, 0).r;
  uint s = texelFetch(source_stencil, src, 0).r;
  uint depth = uint(roundEven(z * 16777215.0));
  // k8in32 swaps the complete D24S8 word. Stencil occupies the top byte.
  d24s8[guest_word(xy.x, xy.y)] = (s << 24) | ((depth & 255u) << 16) |
                                  (depth & 65280u) | (depth >> 16);
  // Match texture_load_depth_unorm_cs, including its endpoint correction.
  float decoded = float(depth + (depth >> 23)) * (1.0 / 16777216.0);
  imageStore(sampled_depth, ivec2(xy), vec4(decoded, 0.0, 0.0, 1.0));
}

#version 450

#ifdef PAIRED_DEPTH
#extension GL_EXT_samplerless_texture_functions : require
#endif

// The 1024x560 D24FS8 sampling image and tiled guest memory. A draw
// may sample the full image between resolves of its left and right halves.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, r32f) uniform writeonly image2D target;
#ifdef PAIRED_DEPTH
layout(set = 1, binding = 0) uniform texture2D source_depth;
layout(set = 1, binding = 1) uniform utexture2D source_stencil;
layout(push_constant) uniform SourceOrigin { uvec2 origin; uint round_even; uint dst_x; };
layout(set = 2, binding = 0, std430) writeonly buffer GuestMemory {
#else
layout(set = 1, binding = 0, std430) readonly buffer GuestMemory {
#endif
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

#ifdef PAIRED_DEPTH
// Encode like PreClampedDepthTo20e4 with the Vulkan depth remap enabled.
// The normal EDRAM dump also retains the low 24 bits after rounding.
uint encode_depth(float z, uint stencil) {
  uint bits = floatBitsToUint(z);
  uint adjusted = bits < 0x38000000u
      ? ((bits & 0x7FFFFFu) | 0x800000u) >> min(112u - (bits >> 23), 24u)
      : bits - (111u << 23);
  if (round_even != 0u) adjusted += 3u + ((adjusted >> 3) & 1u);
  uint depth = (adjusted >> 3) & 0xFFFFFFu;
  return (stencil << 24) | ((depth & 255u) << 16) | (depth & 0xFF00u) | (depth >> 16);
}
#endif

void main() {
  uvec2 xy = gl_GlobalInvocationID.xy;
#ifdef PAIRED_DEPTH
  ivec2 src = ivec2(origin + xy);
  uint word = encode_depth(texelFetch(source_depth, src, 0).r,
                           texelFetch(source_stencil, src, 0).r);
  xy.x += dst_x;
  depth_stencil[guest_word(xy.x, xy.y)] = word;
  float depth = decode_depth(word);
#else
  float depth = decode_depth(depth_stencil[guest_word(xy.x, xy.y)]);
#endif
  imageStore(target, ivec2(xy), vec4(depth));
}

#version 450
#extension GL_EXT_samplerless_texture_functions : require

// Sample the same raw 16-bit ownership view as the regular EDRAM dump.
// Each invocation writes one pixel to the tiled guest buffer. The host
// checks that both dimensions are multiples of eight before dispatch.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, std430) writeonly buffer GuestMemory {
  uvec2 pixels[];
};
layout(set = 1, binding = 0) uniform utexture2D source_color;
layout(push_constant) uniform PostCopy {
  uvec2 origin;
  uint swap_rb;
  uint pitch_tiles;
  int bias;
  uint fixed_source;
};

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
  uvec4 lanes = texelFetch(source_color, ivec2(origin + xy), 0);
  if (fixed_source != 0u) {
    // Match Full64's signed EDRAM decode and UNORM16 output conversion.
    // The guest exponent has already been adjusted by GetResolveInfo.
    ivec4 q = bitfieldExtract(ivec4(lanes), 0, 16);
    vec4 c = max(vec4(-1.0), vec4(q) * (32.0 / 32767.0));
    c *= uintBitsToFloat(uint(127 + bias) << 23);
    lanes = uvec4(clamp(c, 0.0, 1.0) * 65535.0 + 0.5);
  }
  // The float path preserves every source bit, including NaN payloads.
  if (swap_rb != 0u) lanes = lanes.bgra;
  lanes = ((lanes & 255u) << 8) | (lanes >> 8);
  pixels[guest_pixel(xy.x, xy.y)] = lanes.rb | (lanes.ga << 16);
}

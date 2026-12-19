#version 450
#extension GL_EXT_samplerless_texture_functions : require
#extension GL_EXT_spirv_intrinsics : require

spirv_instruction(set = "GLSL.std.450", id = 81) float nclamp(float c, float lo, float hi);

// Full 1024x560 scene, k_2_10_10_10_FLOAT -> RGBA16F, no bias or swap.
// The source is RGBA16F but must round-trip through Xenos 7e3 and A2.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0, std430) writeonly buffer GuestMemory {
  uvec2 pixels[];
};
layout(set = 1, binding = 0) uniform texture2D source_color;
layout(push_constant) uniform SourceOrigin { uvec2 origin; };

// GetTiledOffset2D(x, y, pitch, 3) in pairs of 32-bit words.
uint guest_pixel(uint x, uint y) {
  uint tile = ((y >> 5) * 32u + (x >> 5)) << 10;
  uint row = ((y & 1u) << 1) | ((y & 6u) << 5) |
             ((y & 8u) << 6) | ((y & 16u) << 4);
  uint col = (x & 1u) | ((x & 2u) << 1) | ((x & 4u) << 3) | (x & 24u);
  return tile | row | (col ^ ((y & 8u) << 1));
}

vec3 round_7e3(vec3 rgb) {
  // Use the dump's NClamp operation, including its NaN handling.
  uvec3 bits = floatBitsToUint(vec3(nclamp(rgb.r, 0.0, 31.875), nclamp(rgb.g, 0.0, 31.875),
                                    nclamp(rgb.b, 0.0, 31.875)));
  uvec3 tiny = ((bits & 0x7FFFFFu) | 0x800000u) >> min(125u - (bits >> 23), uvec3(24u));
  uvec3 biased = mix(bits - (124u << 23), tiny, lessThan(bits, uvec3(0x3E800000u)));
  // Round to the nearest representable 7e3 value, ties to even.
  uvec3 q = ((biased + 0x7FFFu + ((biased >> 16) & 1u)) >> 16) & 1023u;
  return mix(uintBitsToFloat((q << 16) + (124u << 23)), vec3(q) * (1.0 / 512.0),
             lessThan(q, uvec3(128u)));
}

void main() {
  uvec2 xy = gl_GlobalInvocationID.xy;
  vec4 src = texelFetch(source_color, ivec2(origin + xy), 0);
  float a = nclamp(src.a, 0.0, 1.0);
  vec4 value = vec4(round_7e3(src.rgb), float(uint(a * 3.0 + 0.5)) * (1.0 / 3.0));
  uvec2 words = uvec2(packHalf2x16(value.rg), packHalf2x16(value.ba));
  pixels[guest_pixel(xy.x, xy.y)] = ((words & 0x00FF00FFu) << 8) | ((words >> 8) & 0x00FF00FFu);
}

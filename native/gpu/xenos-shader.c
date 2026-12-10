#include "xenos-shader.h"

typedef struct {
  uint32_t low;
  uint32_t high;
} ControlFlow;

typedef struct {
  uint32_t index;
  int isTemp;
  uint32_t swizzle;
} AluSource;

enum {
  CF_EXEC = 1,
  CF_EXEC_END = 2,
  CF_ALLOC = 12,
};

enum {
  ALLOC_POSITION = 1,
  ALLOC_INTERPOLATORS = 2,
  ALLOC_COLORS = 2,
};

enum {
  SEQ_ALU = 0,
  SEQ_FETCH = 1,
  SEQ_SERIALIZE = 2,
};

enum {
  VECTOR_MUL = 1,
  VECTOR_MAX = 2,
  VECTOR_MAD = 11,
  SCALAR_RETAIN_PREV = 50,
  EXPORT_POSITION = 62,
};

enum {
  ALU_SWIZZLE_XYZW = 0x00,
  ALU_SWIZZLE_XXXX = 0x6C,
  FETCH_SWIZZLE_XYZW = 0x688,
  FETCH_SWIZZLE_XY01 = 0xB08,
  FETCH_SWIZZLE_XY11 = 0xB48,
  FETCH_SWIZZLE_WZYX = 0x053,
  VERTEX_FORMAT_8_8_8_8 = 6,
  VERTEX_FORMAT_32_32_FLOAT = 37,
};

static const AluSource UNUSED_SOURCE = {0, 0, ALU_SWIZZLE_XYZW};

static AluSource temp(uint32_t index, uint32_t swizzle) {
  return (AluSource){index, 1, swizzle};
}

static AluSource constant(uint32_t index) {
  return (AluSource){index, 0, ALU_SWIZZLE_XYZW};
}

static ControlFlow cf_exec(uint32_t address, uint32_t count, uint32_t sequence, uint32_t vertexFetchMask, int isEnd) {
  uint32_t opcode = isEnd ? CF_EXEC_END : CF_EXEC;
  return (ControlFlow){
    address | (count << 12) | (sequence << 16) | ((vertexFetchMask & 0xF) << 28),
    ((vertexFetchMask >> 4) & 0x3) | (1 << 9) | (opcode << 12),
  };
}

static ControlFlow cf_alloc(uint32_t type, uint32_t size) {
  return (ControlFlow){size, (type << 9) | (CF_ALLOC << 12)};
}

static uint32_t sequence_of(const uint32_t* kinds, uint32_t count) {
  uint32_t sequence = 0;
  for (uint32_t index = 0; index < count; index++) sequence |= kinds[index] << (index * 2);
  return sequence;
}

static void emit(XenosShader* shader, uint32_t value) {
  shader->dwords[shader->count++] = value;
}

static void emit_control_flow(XenosShader* shader, const ControlFlow* flow, uint32_t count) {
  for (uint32_t index = 0; index < count; index += 2) {
    ControlFlow first = flow[index];
    ControlFlow second = index + 1 < count ? flow[index + 1] : (ControlFlow){0, 0};
    emit(shader, first.low);
    emit(shader, (first.high & 0xFFFF) | (second.low << 16));
    emit(shader, (second.low >> 16) | (second.high << 16));
  }
}

static void emit_vertex_fetch(XenosShader* shader, uint32_t destination, uint32_t destinationSwizzle, uint32_t fetchConstant, uint32_t offsetInDwords, uint32_t strideInDwords, uint32_t format, int isNormalized) {
  uint32_t isSigned = !isNormalized;
  emit(shader, (destination << 12) | (1 << 19) | ((fetchConstant / 3) << 20) | ((fetchConstant % 3) << 25));
  emit(shader, destinationSwizzle | (isSigned << 12) | (!isNormalized << 13) | (format << 16));
  emit(shader, strideInDwords | (offsetInDwords << 8));
}

static void emit_texture_fetch(XenosShader* shader, uint32_t destination, uint32_t source, uint32_t fetchConstant) {
  uint32_t sourceSwizzleXYZ = 0 | (1 << 2) | (2 << 4);
  uint32_t useFetchConstant = 3;
  emit(shader, 1 | (source << 5) | (destination << 12) | (1 << 19) | (fetchConstant << 20) | (sourceSwizzleXYZ << 26));
  emit(shader, FETCH_SWIZZLE_XYZW | (useFetchConstant << 12) | (useFetchConstant << 14) | (useFetchConstant << 16) | (7 << 18) | (useFetchConstant << 24) | (useFetchConstant << 26) | (1 << 28));
  emit(shader, (1 << 1) | (1 << 14));
}

static void emit_alu(XenosShader* shader, uint32_t opcode, uint32_t destination, int isExport, AluSource first, AluSource second, AluSource third) {
  emit(shader, destination | ((uint32_t)isExport << 15) | (0xF << 16) | (SCALAR_RETAIN_PREV << 26));
  emit(shader, third.swizzle | (second.swizzle << 8) | (first.swizzle << 16));
  emit(shader, third.index | (second.index << 8) | (first.index << 16) | (opcode << 24) | ((uint32_t)third.isTemp << 29) | ((uint32_t)second.isTemp << 30) | ((uint32_t)first.isTemp << 31));
}

void xenos_build_quad_vertex_shader(XenosShader* shader) {
  const uint32_t fetches[] = {SEQ_FETCH, SEQ_FETCH, SEQ_FETCH};
  const uint32_t position[] = {SEQ_ALU | SEQ_SERIALIZE};
  const uint32_t interpolators[] = {SEQ_ALU, SEQ_ALU};
  const ControlFlow flow[] = {
    cf_exec(3, 3, sequence_of(fetches, 3), 0x7, 0),
    cf_alloc(ALLOC_POSITION, 0),
    cf_exec(6, 1, sequence_of(position, 1), 0, 0),
    cf_alloc(ALLOC_INTERPOLATORS, 1),
    cf_exec(7, 2, sequence_of(interpolators, 2), 0, 1),
  };
  const uint32_t vertexFetchConstant = 95;
  shader->count = 0;
  emit_control_flow(shader, flow, 5);
  emit_vertex_fetch(shader, 1, FETCH_SWIZZLE_XY01, vertexFetchConstant, 0, 5, VERTEX_FORMAT_32_32_FLOAT, 0);
  emit_vertex_fetch(shader, 2, FETCH_SWIZZLE_XY01, vertexFetchConstant, 2, 5, VERTEX_FORMAT_32_32_FLOAT, 0);
  emit_vertex_fetch(shader, 3, FETCH_SWIZZLE_WZYX, vertexFetchConstant, 4, 5, VERTEX_FORMAT_8_8_8_8, 1);
  emit_alu(shader, VECTOR_MAD, EXPORT_POSITION, 1, temp(1, ALU_SWIZZLE_XYZW), constant(0), constant(1));
  emit_alu(shader, VECTOR_MAX, 0, 1, temp(2, ALU_SWIZZLE_XYZW), temp(2, ALU_SWIZZLE_XYZW), UNUSED_SOURCE);
  emit_alu(shader, VECTOR_MAX, 1, 1, temp(3, ALU_SWIZZLE_XYZW), temp(3, ALU_SWIZZLE_XYZW), UNUSED_SOURCE);
}

void xenos_build_quad_pixel_shader(XenosShader* shader, ShaderSampleMode mode) {
  const uint32_t fetches[] = {SEQ_FETCH};
  const uint32_t colors[] = {SEQ_ALU | SEQ_SERIALIZE};
  const ControlFlow flow[] = {
    cf_exec(2, 1, sequence_of(fetches, 1), 0, 0),
    cf_alloc(ALLOC_COLORS, 0),
    cf_exec(3, 1, sequence_of(colors, 1), 0, 1),
  };
  uint32_t textureSwizzle = mode == SHADER_SAMPLE_ALPHA ? ALU_SWIZZLE_XXXX : ALU_SWIZZLE_XYZW;
  shader->count = 0;
  emit_control_flow(shader, flow, 3);
  emit_texture_fetch(shader, 2, 0, 0);
  emit_alu(shader, VECTOR_MUL, 0, 1, temp(1, ALU_SWIZZLE_XYZW), temp(2, textureSwizzle), UNUSED_SOURCE);
}

void xenos_build_resolve_vertex_shader(XenosShader* shader) {
  const uint32_t fetches[] = {SEQ_FETCH};
  const uint32_t position[] = {SEQ_ALU};
  const ControlFlow flow[] = {
    cf_exec(2, 1, sequence_of(fetches, 1), 0x1, 0),
    cf_alloc(ALLOC_INTERPOLATORS, 0),
    cf_alloc(ALLOC_POSITION, 0),
    cf_exec(3, 1, sequence_of(position, 1), 0, 1),
  };
  shader->count = 0;
  emit_control_flow(shader, flow, 4);
  emit_vertex_fetch(shader, 0, FETCH_SWIZZLE_XY11, 0, 0, 2, VERTEX_FORMAT_32_32_FLOAT, 0);
  emit_alu(shader, VECTOR_MAX, EXPORT_POSITION, 1, temp(0, ALU_SWIZZLE_XYZW), temp(0, ALU_SWIZZLE_XYZW), UNUSED_SOURCE);
  for (int index = 0; index < 3; index++) emit(shader, 0);
}

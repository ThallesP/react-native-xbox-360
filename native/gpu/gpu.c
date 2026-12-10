#include "gpu.h"
#include "xbox.h"
#include "xenos-shader.h"

#define RING_SIZE_IN_DWORDS 65536
#define RING_MASK (RING_SIZE_IN_DWORDS - 1)
#define SWAP_SLOT_IN_DWORDS 64
#define FRAME_COMMAND_BUDGET_IN_DWORDS 16384
#define VERTEX_ARENA_BYTES (8 * 1024 * 1024)
#define MAX_VERTICES_PER_DRAW 65535
#define RESOLVE_HEIGHT 736

enum {
  REG_CP_RB_WPTR = 0x01C5,
  REG_SCRATCH_REG6 = 0x057E,
  REG_WAIT_UNTIL = 0x05C8,
  REG_COHER_SIZE_HOST = 0x0A2F,
  REG_COHER_STATUS_HOST = 0x0A31,
  REG_RB_SURFACE_INFO = 0x2000,
  REG_COHER_DEST_BASE_1 = 0x2007,
  REG_COHER_DEST_BASE_7 = 0x200D,
  REG_PA_SC_SCREEN_SCISSOR_TL = 0x200E,
  REG_PA_SC_WINDOW_OFFSET = 0x2080,
  REG_VGT_MAX_VTX_INDX = 0x2100,
  REG_VGT_INDX_OFFSET = 0x2102,
  REG_RB_COLOR_MASK = 0x2104,
  REG_RB_STENCILREFMASK_BF = 0x210C,
  REG_SQ_PROGRAM_CNTL = 0x2180,
  REG_RB_DEPTHCONTROL = 0x2200,
  REG_RB_HIZCONTROL = 0x2203,
  REG_PA_CL_CLIP_CNTL = 0x2204,
  REG_RB_MODECONTROL = 0x2208,
  REG_PA_SC_AA_CONFIG = 0x2301,
  REG_PA_SU_VTX_CNTL = 0x2302,
  REG_PA_SC_AA_MASK = 0x2312,
  REG_RB_COPY_CONTROL = 0x2318,
  REG_RB_COPY_DEST_INFO = 0x231B,
  REG_RB_DEPTH_CLEAR = 0x231D,
  REG_ALU_CONSTANTS = 0x4000,
  REG_FETCH_CONSTANTS = 0x4800,
  REG_VERTEX_FETCH_95 = 0x48BE,
  REG_CONSTANT_FLUSH_FETCH = 0x5000,
};

enum {
  PM4_DRAW_INDX = 0x22,
  PM4_IM_LOAD_IMMEDIATE = 0x2B,
  PM4_DRAW_INDX_2 = 0x36,
  PM4_INVALIDATE_STATE = 0x3B,
  PM4_WAIT_REG_MEM = 0x3C,
  PM4_EVENT_WRITE = 0x46,
  PM4_EVENT_WRITE_SHD = 0x58,
  PM4_ME_INIT = 0x48,
};

enum {
  TEXTURE_FORMAT_8 = 2,
  TEXTURE_FORMAT_8_8_8_8 = 6,
  PRIMITIVE_TRIANGLE_LIST = 4,
  PRIMITIVE_RECTANGLE_LIST = 8,
  SOURCE_AUTO_INDEX = 2,
  EDRAM_COLOR_DEPTH = 4,
  EDRAM_COPY = 6,
  SHADER_VERTEX = 0,
  SHADER_PIXEL = 1,
  COLOR_TILES = 720,
};

typedef struct {
  uint8_t* bytes;
  uint32_t physicalAddress;
  uint32_t used;
} VertexArena;

static uint32_t* ring;
static volatile uint32_t* writebacks;
static uint32_t writeIndex;
static X_KEVENT vblankEvent;
static volatile uint32_t vblankCount;
static uint32_t systemCommandBuffer[64];
static uint32_t systemCommandBufferId;
static uint32_t systemWriteback[16];

static GpuFrontBuffer linearFrontBuffers[2];
static uint32_t linearBackBufferIndex;

static GpuFrontBuffer resolveTargets[2];
static VertexArena vertexArenas[2];
static float* resolveRectangle;
static uint32_t resolveRectanglePhysical;
static uint32_t frameNumber = 1;
static uint32_t clearColor;
static const GpuTexture* boundTexture;
static GpuTextureFormat boundPixelShader;
static XenosShader quadVertexShader;
static XenosShader alphaPixelShader;
static XenosShader rgbaPixelShader;
static XenosShader resolveVertexShader;

void rnx_gpu_interrupt_entry(uint32_t source, void* userData);

void rnx_gpu_interrupt(uint32_t source, void* userData) {
  if (source != 0) return;
  vblankCount++;
  KeSetEvent(&vblankEvent, 1, 0);
}

static void* allocate_physical(uint32_t size, uint32_t protect) {
  return MmAllocatePhysicalMemoryEx(0, size, protect | MEM_LARGE_PAGES, 0, 0x1FFFFFFF, 0x10000);
}

static void sleep_microseconds(int32_t microseconds) {
  LARGE_INTEGER interval = {-10LL * microseconds};
  KeDelayExecutionThread(1, 0, &interval);
}

static volatile uint32_t* read_pointer(void) {
  return &writebacks[0];
}

static volatile uint32_t* frame_fence(void) {
  return &writebacks[16];
}

static uint32_t float_bits(float value) {
  union {
    float asFloat;
    uint32_t asBits;
  } pun = {value};
  return pun.asBits;
}

static uint32_t xy(uint32_t x, uint32_t y) {
  return x | (y << 16);
}

static void write_register(uint32_t index, uint32_t value) {
  __asm__ volatile("sync" ::: "memory");
  *(volatile uint32_t*)(GPU_REGISTERS + index * 4) = value;
}

static void wait_for_ring_space(uint32_t dwords) {
  for (;;) {
    uint32_t used = (writeIndex - *read_pointer()) & RING_MASK;
    if (RING_SIZE_IN_DWORDS - used > dwords + 64) return;
    sleep_microseconds(100);
  }
}

static void emit(uint32_t value) {
  ring[writeIndex] = value;
  writeIndex = (writeIndex + 1) & RING_MASK;
}

static void emit_registers(uint32_t index, const uint32_t* values, uint32_t count) {
  emit(((count - 1) << 16) | index);
  for (uint32_t offset = 0; offset < count; offset++) emit(values[offset]);
}

static void emit_register(uint32_t index, uint32_t value) {
  emit_registers(index, &value, 1);
}

static void emit_packet(uint32_t opcode, uint32_t count) {
  emit(0xC0000000 | ((count - 1) << 16) | (opcode << 8));
}

static uint32_t* reserve_contiguous(uint32_t dwords) {
  wait_for_ring_space(dwords + 64);
  while (writeIndex + dwords > RING_SIZE_IN_DWORDS) emit(0x80000000);
  uint32_t* slot = ring + writeIndex;
  writeIndex = (writeIndex + dwords) & RING_MASK;
  return slot;
}

static void kick(void) {
  write_register(REG_CP_RB_WPTR, writeIndex);
}

static void emit_shader(uint32_t type, const XenosShader* shader) {
  emit_packet(PM4_IM_LOAD_IMMEDIATE, 2 + shader->count);
  emit(type);
  emit(shader->count);
  for (uint32_t index = 0; index < shader->count; index++) emit(shader->dwords[index]);
}

static void emit_invalidate_gpu_cache(uint32_t physicalAddress, uint32_t size, uint32_t action) {
  uint32_t range[] = {(size + 0x1FFF) & ~0x1FFFu, physicalAddress};
  emit_register(REG_COHER_STATUS_HOST, action);
  emit_registers(REG_COHER_SIZE_HOST, range, 2);
  emit_packet(PM4_WAIT_REG_MEM, 5);
  emit(0x00000003);
  emit(REG_COHER_STATUS_HOST);
  emit(0x00000000);
  emit(0x80000000);
  emit(0x00000008);
}

static void texture_fetch_constant(uint32_t* fetch, uint32_t address, uint32_t width, uint32_t height, uint32_t format, int isTiled, int isLinearFiltered) {
  uint32_t clampToEdge = 2;
  uint32_t filter = isLinearFiltered ? 1 : 0;
  fetch[0] = 2 | (clampToEdge << 10) | (clampToEdge << 13) | (clampToEdge << 16) | ((width >> 5) << 22) | ((uint32_t)isTiled << 31);
  fetch[1] = format | (address & 0xFFFFF000);
  fetch[2] = (width - 1) | ((height - 1) << 13);
  fetch[3] = (0x688 << 1) | (filter << 19) | (filter << 21);
  fetch[4] = 0;
  fetch[5] = 1 << 9;
}

static void emit_me_init(void) {
  const uint32_t meInit[] = {
    0x000003FF, 0, 0, 0, 0x80, 0x100, 0x180, 0x200, 0x280, 0x300, 0x380, 0x00010800, 0x00000007, 0, 0, 0, 0, 0,
  };
  emit_packet(PM4_ME_INIT, 18);
  for (uint32_t index = 0; index < 18; index++) emit(meInit[index]);
  kick();
}

void gpu_init(void) {
  gpu_init_with_microcode(0, 0);
}

void gpu_init_with_microcode(const uint32_t* pfpMicrocode, const uint32_t* meMicrocode) {
  ring = allocate_physical(RING_SIZE_IN_DWORDS * 4, PAGE_READWRITE | PAGE_WRITECOMBINE);
  writebacks = allocate_physical(0x10000, PAGE_READWRITE);
  for (int index = 0; index < 2; index++) {
    linearFrontBuffers[index].pixels = allocate_physical(GPU_WIDTH * GPU_HEIGHT * 4, PAGE_READWRITE);
    linearFrontBuffers[index].physicalAddress = MmGetPhysicalAddress(linearFrontBuffers[index].pixels);
    resolveTargets[index].pixels = allocate_physical(GPU_WIDTH * RESOLVE_HEIGHT * 4, PAGE_READWRITE);
    resolveTargets[index].physicalAddress = MmGetPhysicalAddress(resolveTargets[index].pixels);
    vertexArenas[index].bytes = allocate_physical(VERTEX_ARENA_BYTES, PAGE_READWRITE | PAGE_WRITECOMBINE);
    vertexArenas[index].physicalAddress = MmGetPhysicalAddress(vertexArenas[index].bytes);
  }
  frame_fence()[0] = 0;
  resolveRectangle = allocate_physical(0x10000, PAGE_READWRITE);
  resolveRectanglePhysical = MmGetPhysicalAddress(resolveRectangle);
  float rectangle[] = {-0.5f, -0.5f, GPU_WIDTH - 0.5f, 0.0f, GPU_WIDTH - 0.5f, GPU_HEIGHT - 0.5f};
  for (int index = 0; index < 6; index++) resolveRectangle[index] = rectangle[index];

  xenos_build_quad_vertex_shader(&quadVertexShader);
  xenos_build_quad_pixel_shader(&alphaPixelShader, SHADER_SAMPLE_ALPHA);
  xenos_build_quad_pixel_shader(&rgbaPixelShader, SHADER_SAMPLE_RGBA);
  xenos_build_resolve_vertex_shader(&resolveVertexShader);

  KeInitializeEvent(&vblankEvent, 1, 0);
  VdGetSystemCommandBuffer(systemCommandBuffer, &systemCommandBufferId);
  if (pfpMicrocode && meMicrocode) VdInitializeEngines(0x4F810000, 0, 0, pfpMicrocode, meMicrocode);
  VdInitializeRingBuffer(MmGetPhysicalAddress(ring), 15);
  VdEnableRingBufferRPtrWriteBack(MmGetPhysicalAddress((void*)writebacks), 6);
  VdSetGraphicsInterruptCallback(rnx_gpu_interrupt_entry, 0);
  emit_me_init();
}

void gpu_wait_vblank(void) {
  KeWaitForSingleObject(&vblankEvent, 0, 1, 0, 0);
}

uint32_t gpu_vblank_count(void) {
  return vblankCount;
}

static void swap_to(uint32_t* virtualPixels, int isTiled) {
  uint32_t virtualAddress = (uint32_t)virtualPixels;
  uint32_t fetch[6];
  texture_fetch_constant(fetch, virtualAddress, GPU_WIDTH, GPU_HEIGHT, TEXTURE_FORMAT_8_8_8_8, isTiled, 0);
  uint32_t frontBufferAddress = virtualAddress;
  uint32_t textureFormat = TEXTURE_FORMAT_8_8_8_8;
  uint32_t colorSpace = 0;
  uint32_t width = GPU_WIDTH;
  uint32_t height = GPU_HEIGHT;
  uint32_t* slot = reserve_contiguous(SWAP_SLOT_IN_DWORDS);
  VdSwap(slot, fetch, systemWriteback, systemCommandBuffer, &systemCommandBufferId, &frontBufferAddress, &textureFormat, &colorSpace, &width, &height);
  kick();
}

GpuFrontBuffer* gpu_back_buffer(void) {
  return &linearFrontBuffers[linearBackBufferIndex];
}

void gpu_present(void) {
  swap_to(linearFrontBuffers[linearBackBufferIndex].pixels, 0);
  linearBackBufferIndex ^= 1;
}

GpuTexture gpu_create_texture(uint32_t width, uint32_t height, GpuTextureFormat format) {
  uint32_t bytesPerPixel = format == GPU_TEXTURE_ALPHA8 ? 1 : 4;
  uint32_t pitchInBytes = (width * bytesPerPixel + 255) & ~255u;
  uint8_t* pixels = allocate_physical(pitchInBytes * height, PAGE_READWRITE);
  return (GpuTexture){pixels, MmGetPhysicalAddress(pixels), width, height, pitchInBytes, format};
}

void gpu_texture_changed(const GpuTexture* texture) {
  for (uint32_t offset = 0; offset < texture->pitchInBytes * texture->height; offset += 128) {
    __asm__ volatile("dcbst 0, %0" ::"r"(texture->pixels + offset) : "memory");
  }
  __asm__ volatile("sync" ::: "memory");
  emit_invalidate_gpu_cache(texture->physicalAddress, texture->pitchInBytes * texture->height, 0x01000000);
}

uint32_t gpu_frames_in_flight(void) {
  return frameNumber - 1 - *frame_fence();
}

static VertexArena* current_arena(void) {
  return &vertexArenas[frameNumber & 1];
}

static uint32_t fenceWaitSleeps;

uint32_t gpu_take_fence_wait_microseconds(void) {
  uint32_t waited = fenceWaitSleeps * 200;
  fenceWaitSleeps = 0;
  return waited;
}

void gpu_begin_frame(uint32_t clearRgba) {
  while ((int32_t)(frameNumber - *frame_fence()) > 2) {
    sleep_microseconds(200);
    fenceWaitSleeps++;
  }
  wait_for_ring_space(FRAME_COMMAND_BUDGET_IN_DWORDS);
  current_arena()->used = 0;
  clearColor = ((clearRgba & 0xFF) << 24) | ((clearRgba & 0xFF00) << 8) | ((clearRgba >> 8) & 0xFF00) | (clearRgba >> 24);
  boundTexture = 0;

  uint32_t surface[] = {GPU_WIDTH | (GPU_WIDTH << 18), 0, COLOR_TILES};
  uint32_t window[] = {0, 0, xy(GPU_WIDTH, GPU_HEIGHT)};
  uint32_t control[] = {0, 0x07010701, 0x87000007, 0, 0x00080000, 0x00010000, 0x0000043F, 0, EDRAM_COLOR_DEPTH};
  uint32_t viewport[] = {
    0xFFFF00, 0xFFFF00, 0,
    float_bits(GPU_WIDTH / 2.0f), float_bits(GPU_WIDTH / 2.0f),
    float_bits(-GPU_HEIGHT / 2.0f), float_bits(GPU_HEIGHT / 2.0f),
    float_bits(1.0f), float_bits(0.0f),
  };
  uint32_t vertexConstants[] = {
    float_bits(2.0f / GPU_WIDTH), float_bits(-2.0f / GPU_HEIGHT), float_bits(0.0f), float_bits(1.0f),
    float_bits(-1.0f), float_bits(1.0f), float_bits(0.0f), float_bits(0.0f),
  };
  uint32_t indexRange[] = {0x00FFFFFF, 0, 0};
  uint32_t program[] = {3 | (2 << 8) | (1 << 16) | (1 << 17) | (1 << 20), 0, 0xFFFFFFFF};

  uint32_t screenScissor[] = {0, xy(GPU_WIDTH, GPU_HEIGHT)};
  emit_registers(REG_RB_SURFACE_INFO, surface, 3);
  emit_registers(REG_PA_SC_SCREEN_SCISSOR_TL, screenScissor, 2);
  emit_registers(REG_PA_SC_WINDOW_OFFSET, window, 3);
  emit_registers(REG_RB_DEPTHCONTROL, control, 9);
  emit_register(REG_RB_COLOR_MASK, 0xF);
  emit_registers(REG_RB_STENCILREFMASK_BF, viewport, 9);
  emit_register(REG_PA_SC_AA_CONFIG, 0);
  emit_register(REG_PA_SU_VTX_CNTL, 1);
  emit_register(REG_PA_SC_AA_MASK, 0xFFFF);
  emit_registers(REG_VGT_MAX_VTX_INDX, indexRange, 3);
  emit_shader(SHADER_VERTEX, &quadVertexShader);
  emit_shader(SHADER_PIXEL, &alphaPixelShader);
  boundPixelShader = GPU_TEXTURE_ALPHA8;
  emit_registers(REG_SQ_PROGRAM_CNTL, program, 3);
  emit_registers(REG_ALU_CONSTANTS, vertexConstants, 8);
}

GpuVertex* gpu_allocate_vertices(uint32_t count) {
  VertexArena* arena = current_arena();
  uint32_t bytes = count * sizeof(GpuVertex);
  if (arena->used + bytes > VERTEX_ARENA_BYTES) return 0;
  GpuVertex* vertices = (GpuVertex*)(arena->bytes + arena->used);
  arena->used += (bytes + 31) & ~31u;
  return vertices;
}

static uint32_t arena_physical_address(const GpuVertex* vertices) {
  VertexArena* arena = current_arena();
  return arena->physicalAddress + (uint32_t)((const uint8_t*)vertices - arena->bytes);
}

static void bind_texture(const GpuTexture* texture) {
  if (texture == boundTexture) return;
  boundTexture = texture;
  uint32_t format = texture->format == GPU_TEXTURE_ALPHA8 ? TEXTURE_FORMAT_8 : TEXTURE_FORMAT_8_8_8_8;
  uint32_t bytesPerPixel = texture->format == GPU_TEXTURE_ALPHA8 ? 1 : 4;
  uint32_t fetch[6];
  texture_fetch_constant(fetch, texture->physicalAddress, texture->pitchInBytes / bytesPerPixel, texture->height, format, 0, 1);
  fetch[2] = (texture->width - 1) | ((texture->height - 1) << 13);
  emit_registers(REG_FETCH_CONSTANTS, fetch, 6);
  if (texture->format != boundPixelShader) {
    emit_shader(SHADER_PIXEL, texture->format == GPU_TEXTURE_ALPHA8 ? &alphaPixelShader : &rgbaPixelShader);
    boundPixelShader = texture->format;
  }
}

void gpu_draw_triangles(const GpuTexture* texture, const GpuVertex* vertices, uint32_t count) {
  if (count == 0) return;
  bind_texture(texture);
  for (uint32_t first = 0; first < count; first += MAX_VERTICES_PER_DRAW - 2) {
    uint32_t batch = count - first < MAX_VERTICES_PER_DRAW - 2 ? count - first : MAX_VERTICES_PER_DRAW - 2;
    batch -= batch % 3;
    uint32_t vertexFetch[] = {arena_physical_address(vertices + first) | 3, 0x10000000 | 2 | ((batch * 5) << 2)};
    uint32_t flush[] = {0, 0, 0};
    emit_registers(REG_VERTEX_FETCH_95, vertexFetch, 2);
    emit_registers(REG_CONSTANT_FLUSH_FETCH, flush, 3);
    emit_register(REG_VGT_INDX_OFFSET, 0);
    emit_packet(PM4_DRAW_INDX, 2);
    emit(0);
    emit(PRIMITIVE_TRIANGLE_LIST | (SOURCE_AUTO_INDEX << 6) | (batch << 16));
  }
}

static void emit_resolve(GpuFrontBuffer* target) {
  uint32_t window[] = {0, 0, xy(GPU_WIDTH, GPU_HEIGHT)};
  uint32_t surface[] = {GPU_WIDTH | (GPU_WIDTH << 18), 0, COLOR_TILES};
  uint32_t copy[] = {
    0x00100000 | (1 << 8),
    target->physicalAddress,
    xy(GPU_WIDTH, RESOLVE_HEIGHT),
    TEXTURE_FORMAT_8_8_8_8 << 7,
  };
  uint32_t clear[] = {0xFFFFFF00, clearColor, clearColor};
  uint32_t indexRange[] = {0xFFFF, 0, 0};
  uint32_t screenSpace[] = {0x00010000, 0x00010000, 0x00000300};
  uint32_t vertexFetch[] = {resolveRectanglePhysical | 3, 0x10000000 | 2 | (6 << 2), 0, 0, 0, 0};
  uint32_t flush[] = {0, 0, 0};
  uint32_t program[] = {0x00010002, 0};

  emit_registers(REG_PA_SC_WINDOW_OFFSET, window, 3);
  emit_registers(REG_RB_SURFACE_INFO, surface, 3);
  emit_register(REG_RB_COLOR_MASK, 0xF);
  emit_register(REG_PA_SU_VTX_CNTL, 0);
  emit_registers(REG_RB_COPY_CONTROL, copy, 4);
  emit_registers(REG_RB_DEPTH_CLEAR, clear, 3);
  emit_register(REG_RB_MODECONTROL, EDRAM_COPY);
  emit_register(REG_RB_DEPTHCONTROL, 0x8777);
  emit_register(REG_WAIT_UNTIL, 0x00020000);
  emit_packet(PM4_INVALIDATE_STATE, 1);
  emit(0x00000100);
  emit_shader(SHADER_VERTEX, &resolveVertexShader);
  emit_registers(REG_SQ_PROGRAM_CNTL, program, 2);
  emit_register(REG_RB_HIZCONTROL, 0);
  emit_registers(REG_VGT_MAX_VTX_INDX, indexRange, 3);
  emit_registers(REG_PA_CL_CLIP_CNTL, screenSpace, 3);
  emit_register(REG_PA_SC_AA_MASK, 0xFFFF);
  emit_register(REG_COHER_DEST_BASE_7, 0);
  emit_registers(REG_FETCH_CONSTANTS, vertexFetch, 6);
  emit_registers(REG_CONSTANT_FLUSH_FETCH, flush, 3);
  emit_packet(PM4_DRAW_INDX_2, 1);
  emit(PRIMITIVE_RECTANGLE_LIST | (SOURCE_AUTO_INDEX << 6) | (3 << 16));
  emit_packet(PM4_EVENT_WRITE, 1);
  emit(0x00000006);
  emit_register(REG_COHER_DEST_BASE_1, 0);
  emit_invalidate_gpu_cache(target->physicalAddress, GPU_WIDTH * RESOLVE_HEIGHT * 4, 0x03000100);
  emit_register(REG_SCRATCH_REG6, 0x00010001);
  emit_register(REG_RB_COPY_CONTROL, 0);
  emit_register(REG_RB_COPY_DEST_INFO, 0);
}

void gpu_end_frame(void) {
  GpuFrontBuffer* target = &resolveTargets[frameNumber & 1];
  emit_resolve(target);
  emit_packet(PM4_EVENT_WRITE_SHD, 3);
  emit(0x00000007);
  emit(MmGetPhysicalAddress((void*)frame_fence()) | 2);
  emit(frameNumber);
  swap_to(target->pixels, 1);
  frameNumber++;
}

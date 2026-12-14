#include <stdio.h>
#include "gpu.h"
#include "gpu-display.h"
#include "gpu-ring.h"
#include "gpu-setup.h"
#include "xbox.h"
#include "xenos-shader.h"

#define RING_SIZE_IN_DWORDS 8192
#define RING_MASK (RING_SIZE_IN_DWORDS - 1)
#define RING_SIZE_LOG2 12
#define READ_POINTER_BLOCK_LOG2 6
#define SWAP_SLOT_IN_DWORDS 64
#define SYSTEM_COMMAND_BUFFER_DWORDS 37
#define VERTEX_ARENA_BYTES (8 * 1024 * 1024)
#define MAX_VERTICES_PER_DRAW 65535
#define RESOLVE_HEIGHT 736
#define FRONT_BUFFER_COUNT 3
#define QUEUE_SLOTS 4
#define SETUP_TIMEOUT_MS 1000
#define STALL_REPORT_SLEEPS 10000
#define OPAQUE_BLACK 0x000000FF
#define SYSTEM_UI_LINGER_FRAMES 30

enum {
  WRITEBACK_READ_POINTER = 0,
  WRITEBACK_FRAME_FENCE = 8,
  WRITEBACK_SYSTEM_FENCE = 12,
  WRITEBACK_RECTANGLE = 256,
};

enum {
  REG_INTERRUPT_STATUS = 0x1951,
  VBLANK_INTERRUPT = 1,
  ENGINES_FLAGS = 0x4F810000,
  EVENT_PS_DONE_TS = 3,
  EVENT_CACHE_FLUSH = 6,
  ENDIAN_8IN32 = 2,
  TEXTURE_FORMAT_8 = 2,
  TEXTURE_FORMAT_8_8_8_8 = 6,
  SWIZZLE_RGBA = 0x688,
  SWIZZLE_BGRA = 0x60A,
  PRIMITIVE_TRIANGLE_LIST = 4,
  PRIMITIVE_RECTANGLE_LIST = 8,
  SOURCE_AUTO_INDEX = 2,
  EDRAM_COLOR_DEPTH = 4,
  EDRAM_COPY = 6,
  COLOR_TILES = 720,
  COLOR_CONTROL = 0x87000007,
  COPY_CONVERT_AND_CLEAR_COLOR = 0x00100000 | (1 << 8),
  COPY_DEST_8888_SWAPPED = (TEXTURE_FORMAT_8_8_8_8 << 7) | (1 << 24),
  CONSTANT_GROUP_DWORDS = 16,
  PS_EXPORT_MODE_COLOR = 2 << 27,
  SAMPLE_CENTERS_ONLY = 1 << 2,
  QUAD_PROGRAM_CONTROL = 3 | (2 << 8) | (1 << 16) | (1 << 17) | (1 << 20) | PS_EXPORT_MODE_COLOR,
  INTERPOLATE_ALL_AT_CENTERS = 0xFFFFFFFF,
};

typedef struct {
  uint8_t* bytes;
  uint32_t physicalAddress;
  uint32_t used;
} VertexArena;

typedef struct {
  uint32_t address;
  GpuDisplaySize size;
} ShownFrame;

static volatile uint32_t* ring;
static volatile uint32_t* writeback;
static uint32_t writebackPhysical;
static uint32_t writeIndex;
static uint32_t lastFence;
static X_KEVENT vblankEvent;
static volatile uint32_t vblankCount;

static GpuFrontBuffer linearFrontBuffers[2];
static uint32_t linearBackBufferIndex;

static GpuFrontBuffer frontBuffers[FRONT_BUFFER_COUNT];
static GpuDisplaySize frontBufferSize;
static volatile uint32_t queuedFrames;
static volatile uint32_t flippedFrames;
static volatile uint32_t queuedFences[QUEUE_SLOTS];
static ShownFrame shownFrames[QUEUE_SLOTS];
static volatile bool isPresenting;

static VertexArena vertexArenas[2];
static uint32_t clearColor;
static const GpuTexture* boundTexture;
static GpuTextureFormat boundPixelShader;
static XenosShader quadVertexShader;
static XenosShader alphaPixelShader;
static XenosShader rgbaPixelShader;
static XenosShader resolveVertexShader;
static uint32_t fenceWaitSleeps;
static uint32_t systemUiFrames;
static bool hasReportedStall;

void rnx_gpu_interrupt_entry(uint32_t source, void* userData);
void rnx_gpu_engines_entry(void);

void rnx_gpu_engines(void) {
}

uint32_t gpu_register_read(uint32_t index) {
  return *(volatile uint32_t*)(GPU_REGISTERS + index * 4);
}

void gpu_register_write(uint32_t index, uint32_t value) {
  __asm__ volatile("sync" ::: "memory");
  *(volatile uint32_t*)(GPU_REGISTERS + index * 4) = value;
}

void gpu_sleep_milliseconds(uint32_t milliseconds) {
  LARGE_INTEGER interval = {-10000LL * milliseconds};
  KeDelayExecutionThread(1, 0, &interval);
}

static void sleep_microseconds(int32_t microseconds) {
  LARGE_INTEGER interval = {-10LL * microseconds};
  KeDelayExecutionThread(1, 0, &interval);
}

static void* allocate_physical(uint32_t size, uint32_t protect) {
  return MmAllocatePhysicalMemoryEx(0, size, protect | MEM_LARGE_PAGES, 0, 0x1FFFFFFF, 0x10000);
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

static bool is_fence_done(uint32_t fence) {
  return (int32_t)(writeback[WRITEBACK_FRAME_FENCE] - fence) >= 0;
}

static void kick(void) {
  gpu_register_write(REG_CP_RB_WPTR, writeIndex);
}

static uint32_t free_dwords(void) {
  return (writeback[WRITEBACK_READ_POINTER] - writeIndex - 1) & RING_MASK;
}

static void report_stall(const char* waitingFor) {
  if (hasReportedStall) return;
  hasReportedStall = true;
  char line[160];
  snprintf(line, sizeof line, "RNX: gpu stalled waiting for %s: read %u write %u fence %u of %u flipped %u of %u\n", waitingFor,
    writeback[WRITEBACK_READ_POINTER], writeIndex, writeback[WRITEBACK_FRAME_FENCE], lastFence, flippedFrames, queuedFrames);
  DbgPrint("%s", line);
}

void gpu_ring_reserve(uint32_t dwords) {
  if (free_dwords() >= dwords) return;
  kick();
  for (uint32_t sleeps = 0; free_dwords() < dwords; sleeps++) {
    if (sleeps == STALL_REPORT_SLEEPS) report_stall("ring space");
    sleep_microseconds(100);
  }
}

void gpu_ring_emit(uint32_t value) {
  ring[writeIndex] = value;
  writeIndex = (writeIndex + 1) & RING_MASK;
}

void gpu_ring_emit_packet(uint32_t opcode, uint32_t count) {
  gpu_ring_emit(0xC0000000 | ((count - 1) << 16) | (opcode << 8));
}

void gpu_ring_emit_registers(uint32_t index, const uint32_t* values, uint32_t count) {
  gpu_ring_emit(((count - 1) << 16) | index);
  for (uint32_t offset = 0; offset < count; offset++) gpu_ring_emit(values[offset]);
}

void gpu_ring_emit_register(uint32_t index, uint32_t value) {
  gpu_ring_emit_registers(index, &value, 1);
}

void gpu_ring_emit_register_repeated(uint32_t index, uint32_t value, uint32_t count) {
  gpu_ring_emit(((count - 1) << 16) | (1 << 15) | index);
  for (uint32_t offset = 0; offset < count; offset++) gpu_ring_emit(value);
}

void gpu_ring_emit_coherency(uint32_t actions, uint32_t physicalAddress, uint32_t sizeInBytes) {
  uint32_t first = physicalAddress & ~0xFFFu;
  uint32_t end = (physicalAddress + sizeInBytes + 0xFFF) & ~0xFFFu;
  uint32_t range[] = {end - first, first};
  gpu_ring_emit_register(REG_COHER_STATUS_HOST, actions);
  gpu_ring_emit_registers(REG_COHER_SIZE_HOST, range, 2);
  gpu_ring_emit_packet(PM4_WAIT_REG_MEM, 5);
  gpu_ring_emit(3);
  gpu_ring_emit(REG_COHER_STATUS_HOST);
  gpu_ring_emit(0);
  gpu_ring_emit(0x80000000);
  gpu_ring_emit(8);
}

void gpu_ring_emit_shader(uint32_t type, const uint32_t* dwords, uint32_t count) {
  gpu_ring_emit_packet(PM4_IM_LOAD_IMMEDIATE, 2 + count);
  gpu_ring_emit(type);
  gpu_ring_emit(count);
  for (uint32_t index = 0; index < count; index++) gpu_ring_emit(dwords[index]);
}

static void emit_shader(uint32_t type, const XenosShader* shader) {
  gpu_ring_emit_shader(type, shader->dwords, shader->count);
}

static void emit_quad_program(void) {
  uint32_t program[] = {QUAD_PROGRAM_CONTROL, SAMPLE_CENTERS_ONLY, INTERPOLATE_ALL_AT_CENTERS};
  gpu_ring_emit_registers(REG_SQ_PROGRAM_CNTL, program, 3);
}

static void emit_vertex_constants(const uint32_t* values) {
  uint32_t padding = (3 - (writeIndex & 3)) & 3;
  for (uint32_t index = 0; index < padding; index++) gpu_ring_emit(TYPE2_NOP);
  gpu_ring_emit_registers(REG_ALU_CONSTANTS, values, CONSTANT_GROUP_DWORDS);
}

static volatile uint32_t* reserve_contiguous(uint32_t dwords) {
  uint32_t untilEnd = RING_SIZE_IN_DWORDS - writeIndex;
  if (dwords > untilEnd) {
    gpu_ring_reserve(untilEnd);
    if (untilEnd > 1) gpu_ring_emit_packet(PM4_NOP, untilEnd - 1);
    else gpu_ring_emit(TYPE2_NOP);
    while (writeIndex != 0) gpu_ring_emit(0);
  }
  gpu_ring_reserve(dwords);
  volatile uint32_t* slot = ring + writeIndex;
  writeIndex = (writeIndex + dwords) & RING_MASK;
  return slot;
}

static uint32_t emit_fence(void) {
  uint32_t fence = ++lastFence;
  gpu_ring_reserve(4);
  gpu_ring_emit_packet(PM4_EVENT_WRITE_SHD, 3);
  gpu_ring_emit(EVENT_PS_DONE_TS);
  gpu_ring_emit((writebackPhysical + WRITEBACK_FRAME_FENCE * 4) | ENDIAN_8IN32);
  gpu_ring_emit(fence);
  return fence;
}

static bool wait_for_fence(uint32_t fence, uint32_t timeoutMs) {
  for (uint32_t waited = 0; waited < timeoutMs; waited++) {
    if (is_fence_done(fence)) return true;
    gpu_sleep_milliseconds(1);
  }
  return is_fence_done(fence);
}

static void texture_fetch_constant(uint32_t* fetch, uint32_t address, uint32_t width, uint32_t height, uint32_t format, int isTiled, int isLinearFiltered, uint32_t swizzle) {
  uint32_t clampToEdge = 2;
  uint32_t filter = isLinearFiltered ? 1 : 0;
  fetch[0] = 2 | (clampToEdge << 10) | (clampToEdge << 13) | (clampToEdge << 16) | ((width >> 5) << 22) | ((uint32_t)isTiled << 31);
  fetch[1] = format | (address & 0xFFFFF000);
  fetch[2] = (width - 1) | ((height - 1) << 13);
  fetch[3] = (swizzle << 1) | (filter << 19) | (filter << 21);
  fetch[4] = 0;
  fetch[5] = 1 << 9;
}

void rnx_gpu_interrupt(uint32_t source, void* userData) {
  if (source != 0 || !(gpu_register_read(REG_INTERRUPT_STATUS) & VBLANK_INTERRUPT)) return;
  vblankCount++;
  KeSetEvent(&vblankEvent, 1, 0);
  if (!isPresenting) return;
  uint32_t next = flippedFrames;
  __asm__ volatile("lwsync" ::: "memory");
  if (next == queuedFrames || !is_fence_done(queuedFences[next % QUEUE_SLOTS])) return;
  const ShownFrame* shown = &shownFrames[next % QUEUE_SLOTS];
  gpu_display_flip(shown->address, &shown->size);
  __asm__ volatile("lwsync" ::: "memory");
  flippedFrames = next + 1;
}

static void allocate_front_buffers(void) {
  for (int index = 0; index < FRONT_BUFFER_COUNT; index++) {
    volatile uint32_t* pixels = allocate_physical(GPU_WIDTH * RESOLVE_HEIGHT * 4, PAGE_READWRITE | PAGE_WRITECOMBINE);
    for (uint32_t pixel = 0; pixel < GPU_WIDTH * RESOLVE_HEIGHT; pixel++) pixels[pixel] = OPAQUE_BLACK;
    frontBuffers[index].pixels = (uint32_t*)pixels;
    frontBuffers[index].physicalAddress = MmGetPhysicalAddress((void*)pixels);
  }
  __asm__ volatile("sync" ::: "memory");
}

static void write_resolve_rectangle(void) {
  float rectangle[] = {-0.5f, -0.5f, GPU_WIDTH - 0.5f, 0.0f, GPU_WIDTH - 0.5f, GPU_HEIGHT - 0.5f};
  for (int index = 0; index < 6; index++) writeback[WRITEBACK_RECTANGLE + index] = float_bits(rectangle[index]);
}

static void take_gpu(const uint32_t* pfpMicrocode, const uint32_t* meMicrocode) {
  VdInitializeEngines(ENGINES_FLAGS, rnx_gpu_engines_entry, 0, pfpMicrocode, meMicrocode);
  VdInitializeRingBuffer(MmGetPhysicalAddress((void*)ring), RING_SIZE_LOG2);
  VdEnableRingBufferRPtrWriteBack(writebackPhysical + WRITEBACK_READ_POINTER * 4, READ_POINTER_BLOCK_LOG2);
  VdSetSystemCommandBufferGpuIdentifierAddress(&writeback[WRITEBACK_SYSTEM_FENCE]);
  gpu_setup_save_registers();
  gpu_ring_reserve(GPU_SETUP_MAX_DWORDS);
  gpu_setup_emit(true);
  uint32_t fence = emit_fence();
  kick();
  if (!wait_for_fence(fence, SETUP_TIMEOUT_MS)) report_stall("the set-up");
}

static void open_display(void) {
  gpu_display_open(GPU_WIDTH, GPU_HEIGHT);
  gpu_display_plan(GPU_WIDTH, GPU_HEIGHT, GPU_WIDTH, &frontBufferSize);
  gpu_display_describe(GPU_WIDTH, GPU_HEIGHT);
  gpu_display_show(frontBuffers[FRONT_BUFFER_COUNT - 1].physicalAddress, &frontBufferSize);
  isPresenting = true;
}

void gpu_init(void) {
  gpu_init_with_microcode(0, 0);
}

void gpu_init_with_microcode(const uint32_t* pfpMicrocode, const uint32_t* meMicrocode) {
  ring = allocate_physical(RING_SIZE_IN_DWORDS * 4, PAGE_READWRITE | PAGE_WRITECOMBINE);
  writeback = allocate_physical(0x10000, PAGE_READWRITE | PAGE_NOCACHE);
  writebackPhysical = MmGetPhysicalAddress((void*)writeback);
  for (uint32_t index = 0; index < WRITEBACK_RECTANGLE + 8; index++) writeback[index] = 0;
  write_resolve_rectangle();
  for (int index = 0; index < 2; index++) {
    linearFrontBuffers[index].pixels = allocate_physical(GPU_WIDTH * GPU_HEIGHT * 4, PAGE_READWRITE);
    linearFrontBuffers[index].physicalAddress = MmGetPhysicalAddress(linearFrontBuffers[index].pixels);
    vertexArenas[index].bytes = allocate_physical(VERTEX_ARENA_BYTES, PAGE_READWRITE | PAGE_WRITECOMBINE);
    vertexArenas[index].physicalAddress = MmGetPhysicalAddress(vertexArenas[index].bytes);
  }
  allocate_front_buffers();

  xenos_build_quad_vertex_shader(&quadVertexShader);
  xenos_build_quad_pixel_shader(&alphaPixelShader, SHADER_SAMPLE_ALPHA);
  xenos_build_quad_pixel_shader(&rgbaPixelShader, SHADER_SAMPLE_RGBA);
  xenos_build_resolve_vertex_shader(&resolveVertexShader);

  KeInitializeEvent(&vblankEvent, 1, 0);
  take_gpu(pfpMicrocode, meMicrocode);
  open_display();
  VdSetGraphicsInterruptCallback(rnx_gpu_interrupt_entry, 0);
}

bool gpu_finish(uint32_t timeoutMs) {
  uint32_t fence = emit_fence();
  kick();
  return wait_for_fence(fence, timeoutMs);
}

void gpu_shutdown(void) {
  uint32_t drained = emit_fence();
  kick();
  wait_for_fence(drained, SETUP_TIMEOUT_MS);
  for (uint32_t waited = 0; waited < 100 && flippedFrames != queuedFrames; waited++) gpu_sleep_milliseconds(1);
  isPresenting = false;
  VdSetGraphicsInterruptCallback(0, 0);
  gpu_display_close();
  gpu_ring_reserve(GPU_SETUP_MAX_DWORDS);
  gpu_setup_emit_put_back();
  uint32_t putBack = emit_fence();
  kick();
  if (!wait_for_fence(putBack, SETUP_TIMEOUT_MS)) {
    report_stall("the hand-back");
    return;
  }
  VdSetSystemCommandBufferGpuIdentifierAddress(0);
  VdShutdownEngines();
}

void gpu_wait_vblank(void) {
  KeWaitForSingleObject(&vblankEvent, 0, 1, 0, 0);
}

uint32_t gpu_vblank_count(void) {
  return vblankCount;
}

static bool swap(const GpuFrontBuffer* buffer, int isTiled, uint32_t swizzle, ShownFrame* shown) {
  uint32_t virtualAddress = (uint32_t)buffer->pixels;
  uint32_t fetch[6];
  texture_fetch_constant(fetch, virtualAddress, GPU_WIDTH, GPU_HEIGHT, TEXTURE_FORMAT_8_8_8_8, isTiled, 0, swizzle);
  uint32_t systemCommands[SYSTEM_COMMAND_BUFFER_DWORDS];
  uint32_t systemValue = 0;
  VdGetSystemCommandBuffer(systemCommands, &systemValue);
  uint32_t frontBufferAddress = virtualAddress;
  uint32_t textureFormat = TEXTURE_FORMAT_8_8_8_8;
  uint32_t colorSpace = 0;
  uint32_t width = GPU_WIDTH;
  uint32_t height = GPU_HEIGHT;
  volatile uint32_t* slot = reserve_contiguous(SWAP_SLOT_IN_DWORDS);
  VdSwap((void*)slot, fetch, &writeback[WRITEBACK_SYSTEM_FENCE], systemCommands, systemValue, &frontBufferAddress, &textureFormat, &colorSpace, &width, &height);
  if (!systemCommands[0] || !systemCommands[1]) return false;
  gpu_ring_reserve(GPU_SETUP_MAX_DWORDS);
  gpu_setup_emit(false);
  boundTexture = 0;
  if (!shown || frontBufferAddress == virtualAddress || textureFormat != TEXTURE_FORMAT_8_8_8_8 || colorSpace != 0) return true;
  shown->address = MmGetPhysicalAddress((void*)frontBufferAddress);
  gpu_display_plan(width, height, (width + 31) & ~31u, &shown->size);
  return true;
}

GpuFrontBuffer* gpu_back_buffer(void) {
  return &linearFrontBuffers[linearBackBufferIndex];
}

void gpu_present(void) {
  swap(&linearFrontBuffers[linearBackBufferIndex], 0, SWIZZLE_RGBA, 0);
  kick();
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
  gpu_ring_reserve(16);
  gpu_ring_emit_coherency(COHER_TEXTURE_CACHE, texture->physicalAddress, texture->pitchInBytes * texture->height);
}

bool gpu_is_system_ui_drawing(void) {
  return systemUiFrames > 0;
}

uint32_t gpu_frames_in_flight(void) {
  return queuedFrames - flippedFrames;
}

uint32_t gpu_take_fence_wait_microseconds(void) {
  uint32_t waited = fenceWaitSleeps * 200;
  fenceWaitSleeps = 0;
  return waited;
}

static VertexArena* current_arena(void) {
  return &vertexArenas[queuedFrames & 1];
}

static void wait_for_free_front_buffer(void) {
  uint32_t needed = queuedFrames - FRONT_BUFFER_COUNT + 2;
  for (uint32_t sleeps = 0; (int32_t)(flippedFrames - needed) < 0; sleeps++) {
    if (sleeps == STALL_REPORT_SLEEPS) report_stall("a flip");
    sleep_microseconds(200);
    fenceWaitSleeps++;
  }
}

void gpu_begin_frame(uint32_t clearRgba) {
  wait_for_free_front_buffer();
  current_arena()->used = 0;
  clearColor = ((clearRgba & 0xFF) << 24) | ((clearRgba & 0xFF00) << 8) | ((clearRgba >> 8) & 0xFF00) | (clearRgba >> 24);
  boundTexture = 0;

  uint32_t surface[] = {GPU_WIDTH | (GPU_WIDTH << 18), 0, COLOR_TILES};
  uint32_t window[] = {0, 0, xy(GPU_WIDTH, GPU_HEIGHT)};
  uint32_t control[] = {0, 0x07010701, COLOR_CONTROL, 0, 0x00080000, 0x00010000, 0x0000043F, 0, EDRAM_COLOR_DEPTH};
  uint32_t viewport[] = {
    0xFFFF00, 0xFFFF00, 0,
    float_bits(GPU_WIDTH / 2.0f), float_bits(GPU_WIDTH / 2.0f),
    float_bits(-GPU_HEIGHT / 2.0f), float_bits(GPU_HEIGHT / 2.0f),
    float_bits(1.0f), float_bits(0.0f),
  };
  uint32_t vertexConstants[CONSTANT_GROUP_DWORDS] = {
    float_bits(2.0f / GPU_WIDTH), float_bits(-2.0f / GPU_HEIGHT), float_bits(0.0f), float_bits(1.0f),
    float_bits(-1.0f), float_bits(1.0f), float_bits(0.0f), float_bits(0.0f),
  };
  uint32_t indexRange[] = {0x00FFFFFF, 0, 0};
  uint32_t screenScissor[] = {0, xy(GPU_WIDTH, GPU_HEIGHT)};

  gpu_ring_reserve(96 + quadVertexShader.count + alphaPixelShader.count);
  gpu_ring_emit_registers(REG_RB_SURFACE_INFO, surface, 3);
  gpu_ring_emit_registers(REG_PA_SC_SCREEN_SCISSOR_TL, screenScissor, 2);
  gpu_ring_emit_registers(REG_PA_SC_WINDOW_OFFSET, window, 3);
  gpu_ring_emit_registers(REG_RB_DEPTHCONTROL, control, 9);
  gpu_ring_emit_register(REG_RB_COLOR_MASK, 0xF);
  gpu_ring_emit_registers(REG_RB_STENCILREFMASK_BF, viewport, 9);
  gpu_ring_emit_register(REG_PA_SC_AA_CONFIG, 0);
  gpu_ring_emit_register(REG_PA_SU_VTX_CNTL, 1);
  gpu_ring_emit_register(REG_PA_SC_AA_MASK, 0xFFFF);
  gpu_ring_emit_registers(REG_VGT_MAX_VTX_INDX, indexRange, 3);
  gpu_ring_emit_packet(PM4_INVALIDATE_STATE, 1);
  gpu_ring_emit(INVALIDATE_SHADERS);
  emit_shader(SHADER_VERTEX, &quadVertexShader);
  emit_shader(SHADER_PIXEL, &alphaPixelShader);
  boundPixelShader = GPU_TEXTURE_ALPHA8;
  emit_quad_program();
  emit_vertex_constants(vertexConstants);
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
  texture_fetch_constant(fetch, texture->physicalAddress, texture->pitchInBytes / bytesPerPixel, texture->height, format, 0, 1, SWIZZLE_RGBA);
  fetch[2] = (texture->width - 1) | ((texture->height - 1) << 13);
  const XenosShader* pixelShader = texture->format == GPU_TEXTURE_ALPHA8 ? &alphaPixelShader : &rgbaPixelShader;
  gpu_ring_reserve(20 + pixelShader->count);
  gpu_ring_emit_registers(REG_FETCH_CONSTANTS, fetch, 6);
  if (texture->format != boundPixelShader) {
    emit_shader(SHADER_PIXEL, pixelShader);
    emit_quad_program();
    boundPixelShader = texture->format;
  }
}

void gpu_draw_triangles(const GpuTexture* texture, const GpuVertex* vertices, uint32_t count) {
  if (count == 0) return;
  bind_texture(texture);
  for (uint32_t first = 0; first < count; first += MAX_VERTICES_PER_DRAW - 2) {
    uint32_t batch = count - first < MAX_VERTICES_PER_DRAW - 2 ? count - first : MAX_VERTICES_PER_DRAW - 2;
    batch -= batch % 3;
    uint32_t address = arena_physical_address(vertices + first);
    uint32_t sizeInDwords = batch * sizeof(GpuVertex) / 4;
    uint32_t vertexFetchGroup[] = {0, 0, 0, 0, address | 3, 0x10000000 | ENDIAN_8IN32 | (sizeInDwords << 2)};
    uint32_t flush[] = {0, 0, 0};
    gpu_ring_reserve(48);
    gpu_ring_emit_coherency(COHER_VERTEX_CACHE, address, sizeInDwords * 4);
    gpu_ring_emit_registers(REG_VERTEX_FETCH_GROUP_31, vertexFetchGroup, 6);
    gpu_ring_emit_registers(REG_CONSTANT_FLUSH_FETCH, flush, 3);
    gpu_ring_emit_register(REG_VGT_INDX_OFFSET, 0);
    gpu_ring_emit_packet(PM4_DRAW_INDX_2, 1);
    gpu_ring_emit(PRIMITIVE_TRIANGLE_LIST | (SOURCE_AUTO_INDEX << 6) | (batch << 16));
  }
}

static void emit_resolve(const GpuFrontBuffer* target) {
  uint32_t rectanglePhysical = writebackPhysical + WRITEBACK_RECTANGLE * 4;
  uint32_t window[] = {0, 0, xy(GPU_WIDTH, GPU_HEIGHT)};
  uint32_t surface[] = {GPU_WIDTH | (GPU_WIDTH << 18), 0, COLOR_TILES};
  uint32_t copy[] = {COPY_CONVERT_AND_CLEAR_COLOR, target->physicalAddress, xy(GPU_WIDTH, RESOLVE_HEIGHT), COPY_DEST_8888_SWAPPED};
  uint32_t clear[] = {0xFFFFFF00, clearColor, clearColor};
  uint32_t indexRange[] = {0xFFFF, 0, 0};
  uint32_t screenSpace[] = {0x00010000, 0x00010000, 0x00000300};
  uint32_t vertexFetch[] = {rectanglePhysical | 3, 0x10000000 | ENDIAN_8IN32 | (6 << 2), 0, 0, 0, 0};
  uint32_t flush[] = {0, 0, 0};
  uint32_t program[] = {0x00010002, 0};

  gpu_ring_reserve(128 + resolveVertexShader.count);
  gpu_ring_emit_registers(REG_PA_SC_WINDOW_OFFSET, window, 3);
  gpu_ring_emit_coherency(COHER_VERTEX_CACHE, rectanglePhysical, 24);
  gpu_ring_emit_registers(REG_RB_SURFACE_INFO, surface, 3);
  gpu_ring_emit_register(REG_RB_COLOR_MASK, 0xF);
  gpu_ring_emit_register(REG_PA_SU_VTX_CNTL, 0);
  gpu_ring_emit_register(REG_PA_SC_AA_CONFIG, 0);
  gpu_ring_emit_registers(REG_RB_COPY_CONTROL, copy, 4);
  gpu_ring_emit_registers(REG_RB_DEPTH_CLEAR, clear, 3);
  gpu_ring_emit_register(REG_RB_MODECONTROL, EDRAM_COPY);
  gpu_ring_emit_register(REG_RB_MODECONTROL, EDRAM_COPY);
  gpu_ring_emit_register(REG_RB_DEPTHCONTROL, 0x8777);
  gpu_ring_emit_register(REG_RB_COLORCONTROL, COLOR_CONTROL);
  gpu_ring_emit_register(REG_WAIT_UNTIL, WAIT_3D_IDLE_CLEAN);
  gpu_ring_emit_packet(PM4_INVALIDATE_STATE, 1);
  gpu_ring_emit(INVALIDATE_VERTEX_SHADER);
  emit_shader(SHADER_VERTEX, &resolveVertexShader);
  gpu_ring_emit_registers(REG_SQ_PROGRAM_CNTL, program, 2);
  gpu_ring_emit_register(REG_RB_HIZCONTROL, 0);
  gpu_ring_emit_registers(REG_VGT_MAX_VTX_INDX, indexRange, 3);
  gpu_ring_emit_registers(REG_PA_CL_CLIP_CNTL, screenSpace, 3);
  gpu_ring_emit_register(REG_PA_SC_AA_MASK, 0xFFFF);
  gpu_ring_emit_register(REG_COHER_DEST_BASE_7, 0);
  gpu_ring_emit_registers(REG_FETCH_CONSTANTS, vertexFetch, 6);
  gpu_ring_emit_registers(REG_CONSTANT_FLUSH_FETCH, flush, 3);
  gpu_ring_emit_packet(PM4_DRAW_INDX_2, 1);
  gpu_ring_emit(PRIMITIVE_RECTANGLE_LIST | (SOURCE_AUTO_INDEX << 6) | (3 << 16));
  gpu_ring_emit_packet(PM4_EVENT_WRITE, 1);
  gpu_ring_emit(EVENT_CACHE_FLUSH);
  gpu_ring_emit_register(REG_COHER_DEST_BASE_1, 0);
  gpu_ring_emit_coherency(COHER_RESOLVE, target->physicalAddress, GPU_WIDTH * RESOLVE_HEIGHT * 4);
  gpu_ring_emit_register(REG_RB_COPY_CONTROL, 0);
  gpu_ring_emit_register(REG_RB_COPY_DEST_INFO, 0);
  gpu_ring_emit_register(REG_WAIT_UNTIL, WAIT_3D_IDLE_CLEAN);
}

void gpu_end_frame(void) {
  uint32_t frame = queuedFrames;
  const GpuFrontBuffer* target = &frontBuffers[frame % FRONT_BUFFER_COUNT];
  emit_resolve(target);
  ShownFrame shown = {target->physicalAddress, frontBufferSize};
  if (swap(target, 1, SWIZZLE_BGRA, &shown)) systemUiFrames = SYSTEM_UI_LINGER_FRAMES;
  else if (systemUiFrames) systemUiFrames--;
  uint32_t fence = emit_fence();
  kick();
  queuedFences[frame % QUEUE_SLOTS] = fence;
  shownFrames[frame % QUEUE_SLOTS] = shown;
  __asm__ volatile("lwsync" ::: "memory");
  queuedFrames = frame + 1;
}

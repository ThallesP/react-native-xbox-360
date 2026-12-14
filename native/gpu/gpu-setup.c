// Ported from xsdk's src/gpu_setup.c (https://github.com/xenosworks/xsdk), MIT License, Copyright (c) 2026 Mena,
// which carries libxenon's set-up from libxenon:drivers/xenos/xe.c under this notice:
//
// Copyright (c) 2009, free60.org
// USB Stack Copyright (c) 2000,2001,2002,2003,2005, Broadcom Corporation
//
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//     * Redistributions of source code must retain the above copyright
//       notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above copyright
//       notice, this list of conditions and the following disclaimer in the
//       documentation and/or other materials provided with the distribution.
//     * Neither the name of the copyright holder nor the names of its
//       contributors may be used to endorse or promote products derived
//       from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY free60.org ''AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL free60.org BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
// SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE

#include "gpu-setup.h"
#include "gpu-ring.h"

enum {
  ALL_MEMORY_BYTES = 0x20000000,
  POINT_DRAWS = 24,
  POINT_LIST_AUTO_INDEX_1 = 1 | 2 << 6 | 1 << 16,
  CLIP_DISABLE = 1 << 16,
  VTX_WINDOW_OFFSET_ENABLE = 1 << 16,
  VTE_XY_Z_ALREADY_TRANSFORMED = 0x300,
  PIX_CENTER_D3D = 4,
  POINT_SIZE_ONE_PIXEL = 0x00080008,
  POINT_RADIUS_ANY = 0xFFFF0000,
  EDRAM_MODE_COLOR_DEPTH = 4,
  SCREEN_SCISSOR_8192 = 8192 | 8192 << 16,
  VS_CONSTANTS_FROM_0 = 0 | 255 << 12,
  PS_CONSTANTS_FROM_256 = 256 | 255 << 12,
  REGISTER_SPLIT_FIRST = 0x10,
  REGISTER_SPLIT_LAST = 0x40,
  REGISTER_SPLIT_TOTAL = 0x80,
  PERF_STATE_RESET = 0,
  PERF_STATE_ENABLE = 1,
  RBBM1_COUNT = 0,
};

static const uint32_t setupVertexShader[] = {
  0x00001003, 0x00001200, 0xC4000000, 0x00001004, 0x00001200, 0xC2000000, 0x00001005, 0x10061200,
  0x22000000, 0xC8000000, 0x00000000, 0x02000000, 0xC800C000, 0x00000000, 0xC2000000, 0xC888C03E,
  0x00000000, 0xC2010100, 0xC8000000, 0x00000000, 0x02000000, 0x00000000, 0x00000000, 0x00000000,
};

static const uint32_t setupPixelShader[] = {
  0x00000000, 0x1001C400, 0x22000000, 0xC80F8000, 0x00000000, 0xC2000000, 0x00000000, 0x00000000, 0x00000000,
};

static const uint32_t savedRegisters[] = {
  REG_CP_PERFMON_CNTL, REG_RBBM_PERFCOUNTER1_SELECT, REG_UNKNOWN_0081, REG_UNKNOWN_0082, REG_PA_CL_ENHANCE,
  REG_SQ_GPR_MANAGEMENT, REG_SQ_FLOW_CONTROL, REG_SQ_INST_STORE_MANAGMENT, REG_SQ_EO_RT, REG_UNKNOWN_0E42,
  REG_RB_BC_CONTROL, REG_RB_SURFACE_INFO, REG_RB_COLOR_INFO, REG_RB_DEPTH_INFO, REG_COHER_DEST_BASE_7,
  REG_PA_SC_SCREEN_SCISSOR_TL, REG_PA_SC_SCREEN_SCISSOR_BR, REG_PA_SC_WINDOW_OFFSET, REG_PA_SC_WINDOW_SCISSOR_TL,
  REG_PA_SC_WINDOW_SCISSOR_BR, REG_VGT_MAX_VTX_INDX, REG_VGT_MIN_VTX_INDX, REG_VGT_INDX_OFFSET, REG_RB_COLOR_MASK,
  REG_PA_CL_VPORT_XSCALE, REG_PA_CL_VPORT_XOFFSET, REG_PA_CL_VPORT_YSCALE, REG_PA_CL_VPORT_YOFFSET,
  REG_PA_CL_VPORT_ZSCALE, REG_PA_CL_VPORT_ZOFFSET, REG_SQ_PROGRAM_CNTL, REG_SQ_CONTEXT_MISC, REG_RB_DEPTHCONTROL,
  REG_RB_HIZCONTROL, REG_PA_CL_CLIP_CNTL, REG_PA_SU_SC_MODE_CNTL, REG_PA_CL_VTE_CNTL, REG_RB_MODECONTROL,
  REG_PA_SU_POINT_SIZE, REG_PA_SU_POINT_MINMAX, REG_PA_SU_VTX_CNTL, REG_SQ_VS_CONST, REG_SQ_PS_CONST,
  REG_PA_SC_AA_CONFIG, REG_PA_SC_AA_MASK, REG_RB_COPY_CONTROL, REG_RB_COPY_DEST_BASE, REG_RB_COPY_DEST_PITCH,
  REG_RB_COPY_DEST_INFO, REG_RB_HIZ_CLEAR, REG_RB_DEPTH_CLEAR, REG_RB_COLOR_CLEAR, REG_RB_COLOR_CLEAR_LO,
};

#define SAVED_REGISTER_COUNT (sizeof savedRegisters / sizeof savedRegisters[0])

static uint32_t savedValues[SAVED_REGISTER_COUNT];

static void emit_window(uint32_t width, uint32_t height) {
  const uint32_t window[] = {0, 0, width | height << 16};
  gpu_ring_emit_registers(REG_PA_SC_WINDOW_OFFSET, window, 3);
}

static void emit_me_init(void) {
  static const uint32_t payload[] = {
    0x000003FF, 0, 0, 0, 0x80, 0x100, 0x180, 0x200, 0x280, 0x300, 0x380, 0x00010800, 7, 0, 0, 0, 0, 0,
  };
  gpu_ring_emit_packet(PM4_ME_INIT, 18);
  for (uint32_t index = 0; index < 18; index++) gpu_ring_emit(payload[index]);
}

static void emit_clock(void) {
  gpu_ring_emit_register(REG_CP_PERFMON_CNTL, PERF_STATE_RESET);
  gpu_ring_emit_register(REG_RBBM_PERFCOUNTER1_SELECT, RBBM1_COUNT);
  gpu_ring_emit_register(REG_CP_PERFMON_CNTL, PERF_STATE_ENABLE);
}

static void emit_shader_unit(void) {
  gpu_ring_emit_register(REG_SQ_INST_STORE_MANAGMENT, 0x00010800);
  gpu_ring_emit_register(REG_WAIT_UNTIL, WAIT_3D_IDLE_CLEAN);
  gpu_ring_emit_register(REG_SQ_EO_RT, 0);
  gpu_ring_emit_register(REG_SQ_FLOW_CONTROL, 0x04000000);
  gpu_ring_emit_packet(PM4_REG_RMW, 3);
  gpu_ring_emit(REG_UNKNOWN_0081);
  gpu_ring_emit(0xFFFFFFFF);
  gpu_ring_emit(0x80010000);
  gpu_ring_emit_packet(PM4_REG_RMW, 3);
  gpu_ring_emit(REG_UNKNOWN_0082);
  gpu_ring_emit(0xFFFFFFFF);
  gpu_ring_emit(0);
  gpu_ring_emit_register(REG_UNKNOWN_0E42, 0x1F60);
  gpu_ring_emit_register(REG_PA_CL_ENHANCE, 3);
}

static void emit_render_backend(void) {
  emit_window(1024, 720);
  emit_window(1024, 720);
  gpu_ring_emit_packet(PM4_INVALIDATE_STATE, 1);
  gpu_ring_emit(INVALIDATE_SHADERS);
  gpu_ring_emit_register(REG_WAIT_UNTIL, WAIT_3D_IDLE_CLEAN);
  gpu_ring_emit_register(REG_RB_BC_CONTROL, 0x0000200E);
}

static void emit_draw_state(void) {
  const uint32_t program[] = {0x1000000E, 0};
  const uint32_t indices[] = {0xFFFF, 0, 0};
  const uint32_t clip[] = {CLIP_DISABLE, VTX_WINDOW_OFFSET_ENABLE, VTE_XY_Z_ALREADY_TRANSFORMED};
  const uint32_t points[] = {POINT_SIZE_ONE_PIXEL, POINT_RADIUS_ANY};
  gpu_ring_emit_packet(PM4_INVALIDATE_STATE, 1);
  gpu_ring_emit(INVALIDATE_SHADERS);
  gpu_ring_emit_shader(SHADER_VERTEX, setupVertexShader, sizeof setupVertexShader / 4);
  gpu_ring_emit_shader(SHADER_PIXEL, setupPixelShader, sizeof setupPixelShader / 4);
  gpu_ring_emit_registers(REG_SQ_PROGRAM_CNTL, program, 2);
  gpu_ring_emit_registers(REG_VGT_MAX_VTX_INDX, indices, 3);
  gpu_ring_emit_registers(REG_PA_CL_CLIP_CNTL, clip, 3);
  gpu_ring_emit_register(REG_PA_SC_AA_MASK, 0xFFFF);
  gpu_ring_emit_register(REG_COHER_DEST_BASE_7, 0);
  gpu_ring_emit_register(REG_RB_DEPTHCONTROL, 0);
  gpu_ring_emit_register(REG_RB_HIZCONTROL, 0);
  gpu_ring_emit_register(REG_RB_MODECONTROL, EDRAM_MODE_COLOR_DEPTH);
  gpu_ring_emit_register(REG_RB_COLOR_MASK, 0);
  gpu_ring_emit_registers(REG_PA_SU_POINT_SIZE, points, 2);
  gpu_ring_emit_register(REG_PA_SU_VTX_CNTL, PIX_CENTER_D3D);
  emit_window(16, 16);
}

static void emit_register_split(void) {
  for (uint32_t step = REGISTER_SPLIT_FIRST; step <= REGISTER_SPLIT_LAST; step++) {
    uint32_t split = step << 12 | (REGISTER_SPLIT_TOTAL - step) << 4;
    gpu_ring_emit_register(REG_WAIT_UNTIL, WAIT_3D_IDLE_CLEAN);
    gpu_ring_emit_register_repeated(REG_SQ_GPR_MANAGEMENT, split | 1, 8);
    gpu_ring_emit_register(REG_SQ_GPR_MANAGEMENT, split);
  }
}

static void emit_point_draws(void) {
  for (uint32_t draw = 0; draw < POINT_DRAWS; draw++) {
    gpu_ring_emit_packet(PM4_DRAW_INDX_2, 1);
    gpu_ring_emit(POINT_LIST_AUTO_INDEX_1);
  }
  emit_window(1024, 720);
}

static void emit_state(void) {
  emit_shader_unit();
  emit_render_backend();
  emit_draw_state();
  emit_register_split();
  emit_point_draws();
  gpu_ring_emit_coherency(COHER_VERTEX_CACHE, 0, ALL_MEMORY_BYTES);
  const uint32_t screen[] = {0, SCREEN_SCISSOR_8192};
  gpu_ring_emit_registers(REG_PA_SC_SCREEN_SCISSOR_TL, screen, 2);
  const uint32_t constantSplit[] = {VS_CONSTANTS_FROM_0, PS_CONSTANTS_FROM_256};
  gpu_ring_emit_registers(REG_SQ_VS_CONST, constantSplit, 2);
}

void gpu_setup_save_registers(void) {
  for (uint32_t index = 0; index < SAVED_REGISTER_COUNT; index++) savedValues[index] = gpu_register_read(savedRegisters[index]);
}

void gpu_setup_emit(bool startsCommandProcessor) {
  if (startsCommandProcessor) {
    emit_me_init();
    emit_clock();
  }
  emit_state();
}

void gpu_setup_emit_put_back(void) {
  gpu_ring_emit_register(REG_WAIT_UNTIL, WAIT_3D_IDLE_CLEAN);
  for (uint32_t index = 0; index < SAVED_REGISTER_COUNT; index++) gpu_ring_emit_register(savedRegisters[index], savedValues[index]);
}

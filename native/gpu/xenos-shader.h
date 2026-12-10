#pragma once

#include <stdint.h>

#define SHADER_MAX_DWORDS 64

typedef struct {
  uint32_t dwords[SHADER_MAX_DWORDS];
  uint32_t count;
} XenosShader;

typedef enum {
  SHADER_SAMPLE_ALPHA,
  SHADER_SAMPLE_RGBA,
} ShaderSampleMode;

void xenos_build_quad_vertex_shader(XenosShader* shader);
void xenos_build_quad_pixel_shader(XenosShader* shader, ShaderSampleMode mode);
void xenos_build_resolve_vertex_shader(XenosShader* shader);

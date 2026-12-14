#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ui.h"

extern const UiFont rnx_fonts[];
extern const uint32_t rnx_font_count;
extern const UiImageAsset rnx_images[];
extern const uint32_t rnx_image_count;
extern const uint8_t* const rnx_bundle;
extern const uint32_t rnx_bundle_length;
extern const bool rnx_show_perf_overlay;
extern const uint32_t* const rnx_gpu_pfp_microcode;
extern const uint32_t* const rnx_gpu_me_microcode;
extern const uint8_t* const rnx_root_certificates;
extern const uint32_t rnx_root_certificates_length;
extern const int64_t rnx_build_unix_time;

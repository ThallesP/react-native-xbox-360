#pragma once

#include <stdint.h>

typedef struct JSContext JSContext;

void ui_binding_install(JSContext* context);
uint32_t ui_binding_dispatch(JSContext* context);
void ui_binding_log(const char* message, const char* stack);

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "quickjs.h"

typedef struct JsRuntime JsRuntime;

typedef struct {
  size_t memoryLimitInBytes;
  size_t stackSizeInBytes;
} JsRuntimeOptions;

JsRuntime* js_runtime_create(JsRuntimeOptions options);
void js_runtime_destroy(JsRuntime* runtime);
JSContext* js_runtime_context(JsRuntime* runtime);
JsRuntime* js_runtime_from_context(JSContext* context);

bool js_runtime_eval(JsRuntime* runtime, const char* source, size_t length, const char* fileName);
bool js_runtime_eval_bytecode(JsRuntime* runtime, const uint8_t* bytecode, size_t length);
uint8_t* js_runtime_compile(JsRuntime* runtime, const char* source, size_t length, const char* fileName, size_t* bytecodeLength);

void js_runtime_register_function(JsRuntime* runtime, const char* objectName, const char* name, JSCFunction* function, int argumentCount);
bool js_runtime_call(JsRuntime* runtime, JSValueConst function, int argumentCount, JSValueConst* arguments);
void js_runtime_report_exception(JsRuntime* runtime);

double js_runtime_now(void);
void js_runtime_run_jobs(JsRuntime* runtime);
double js_runtime_tick(JsRuntime* runtime, double nowMs);
bool js_runtime_is_idle(JsRuntime* runtime);

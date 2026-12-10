#include "js-runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DEFAULT_STACK_SIZE_IN_BYTES (768 * 1024)
#define TICK_BUDGET_MS 8.0
#define MINIMUM_INTERVAL_MS 1.0

typedef enum { TASK_TIMEOUT, TASK_INTERVAL, TASK_IMMEDIATE, TASK_FRAME } JsTaskKind;

typedef struct {
  int32_t id;
  JsTaskKind kind;
  uint32_t sequence;
  double dueMs;
  double intervalMs;
  JSValue function;
  int argumentCount;
  JSValue* arguments;
} JsTask;

typedef struct {
  JSValue promise;
  JSValue reason;
} JsRejection;

struct JsRuntime {
  JSRuntime* engine;
  JSContext* context;
  JsTask* tasks;
  int taskCount;
  int taskCapacity;
  int32_t nextTaskId;
  int32_t runningTaskId;
  uint32_t nextSequence;
  JsRejection* rejections;
  int rejectionCount;
  int rejectionCapacity;
};

extern const char js_prelude_source[];
extern const char js_prelude_source_end[];

static void print_write(void* file, const char* text, size_t length) {
  fwrite(text, 1, length, file);
}

static void print_value(JSContext* context, JSValueConst value) {
  if (!JS_IsString(value)) {
    JS_PrintValue(context, print_write, stdout, value, NULL);
    return;
  }
  size_t length;
  const char* text = JS_ToCStringLen(context, &length, value);
  if (!text) return;
  fwrite(text, 1, length, stdout);
  JS_FreeCString(context, text);
}

static void print_labeled(JSContext* context, const char* label, JSValueConst value) {
  fputs(label, stdout);
  print_value(context, value);
  fputc('\n', stdout);
}

double js_runtime_now(void) {
  struct timespec time;
  clock_gettime(CLOCK_MONOTONIC, &time);
  return (double)time.tv_sec * 1000.0 + (double)time.tv_nsec / 1000000.0;
}

JSContext* js_runtime_context(JsRuntime* runtime) {
  return runtime->context;
}

JsRuntime* js_runtime_from_context(JSContext* context) {
  return JS_GetContextOpaque(context);
}

void js_runtime_report_exception(JsRuntime* runtime) {
  JSValue exception = JS_GetException(runtime->context);
  print_labeled(runtime->context, "Uncaught ", exception);
  JS_FreeValue(runtime->context, exception);
}

static bool settle(JsRuntime* runtime, JSValue result) {
  bool isException = JS_IsException(result);
  if (isException) js_runtime_report_exception(runtime);
  JS_FreeValue(runtime->context, result);
  return !isException;
}

static void report_rejections(JsRuntime* runtime) {
  for (int index = 0; index < runtime->rejectionCount; index++) {
    JsRejection rejection = runtime->rejections[index];
    print_labeled(runtime->context, "Unhandled promise rejection: ", rejection.reason);
    JS_FreeValue(runtime->context, rejection.promise);
    JS_FreeValue(runtime->context, rejection.reason);
  }
  runtime->rejectionCount = 0;
}

void js_runtime_run_jobs(JsRuntime* runtime) {
  for (;;) {
    int status = JS_ExecutePendingJob(runtime->engine, NULL);
    if (status == 0) break;
    if (status < 0) js_runtime_report_exception(runtime);
  }
  report_rejections(runtime);
}

static void track_rejection(JSContext* context, JSValueConst promise, JSValueConst reason, JS_BOOL isHandled, void* opaque) {
  JsRuntime* runtime = opaque;
  if (isHandled) {
    for (int index = 0; index < runtime->rejectionCount; index++) {
      JsRejection* rejection = &runtime->rejections[index];
      if (!JS_SameValue(context, rejection->promise, promise)) continue;
      JS_FreeValue(context, rejection->promise);
      JS_FreeValue(context, rejection->reason);
      *rejection = runtime->rejections[--runtime->rejectionCount];
      return;
    }
    return;
  }
  if (runtime->rejectionCount == runtime->rejectionCapacity) {
    runtime->rejectionCapacity = runtime->rejectionCapacity * 2 + 8;
    runtime->rejections = realloc(runtime->rejections, runtime->rejectionCapacity * sizeof(JsRejection));
  }
  runtime->rejections[runtime->rejectionCount++] = (JsRejection){JS_DupValue(context, promise), JS_DupValue(context, reason)};
}

static void task_free(JsRuntime* runtime, JsTask* task) {
  JS_FreeValue(runtime->context, task->function);
  for (int index = 0; index < task->argumentCount; index++) JS_FreeValue(runtime->context, task->arguments[index]);
  free(task->arguments);
}

static void task_push(JsRuntime* runtime, JsTask task) {
  if (runtime->taskCount == runtime->taskCapacity) {
    runtime->taskCapacity = runtime->taskCapacity * 2 + 16;
    runtime->tasks = realloc(runtime->tasks, runtime->taskCapacity * sizeof(JsTask));
  }
  runtime->tasks[runtime->taskCount++] = task;
}

static JSValue task_add(JSContext* context, JsTaskKind kind, double delayMs, int argumentCount, JSValueConst* arguments) {
  JsRuntime* runtime = js_runtime_from_context(context);
  if (argumentCount < 1 || !JS_IsFunction(context, arguments[0])) return JS_ThrowTypeError(context, "callback is not a function");
  if (!(delayMs > 0)) delayMs = 0;
  JsTask task = {
    .id = runtime->nextTaskId++,
    .kind = kind,
    .sequence = runtime->nextSequence++,
    .dueMs = js_runtime_now() + delayMs,
    .intervalMs = delayMs,
    .function = JS_DupValue(context, arguments[0]),
    .argumentCount = argumentCount - 1,
  };
  if (task.argumentCount > 0) {
    task.arguments = malloc(task.argumentCount * sizeof(JSValue));
    for (int index = 0; index < task.argumentCount; index++) task.arguments[index] = JS_DupValue(context, arguments[index + 1]);
  }
  task_push(runtime, task);
  return JS_NewInt32(context, task.id);
}

static JSValue task_add_delayed(JSContext* context, JsTaskKind kind, int argumentCount, JSValueConst* arguments) {
  double delayMs = 0;
  if (argumentCount > 1 && JS_ToFloat64(context, &delayMs, arguments[1])) return JS_EXCEPTION;
  int callbackArgumentCount = argumentCount > 2 ? argumentCount - 2 : 0;
  JSValueConst callbackArguments[1 + callbackArgumentCount];
  if (argumentCount > 0) callbackArguments[0] = arguments[0];
  for (int index = 0; index < callbackArgumentCount; index++) callbackArguments[index + 1] = arguments[index + 2];
  return task_add(context, kind, delayMs, argumentCount > 0 ? 1 + callbackArgumentCount : 0, callbackArguments);
}

static JSValue global_set_timeout(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  return task_add_delayed(context, TASK_TIMEOUT, argumentCount, arguments);
}

static JSValue global_set_interval(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  return task_add_delayed(context, TASK_INTERVAL, argumentCount, arguments);
}

static JSValue global_set_immediate(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  return task_add(context, TASK_IMMEDIATE, 0, argumentCount, arguments);
}

static JSValue global_request_animation_frame(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  return task_add(context, TASK_FRAME, 0, argumentCount > 0 ? 1 : 0, arguments);
}

static JSValue global_clear_task(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  JsRuntime* runtime = js_runtime_from_context(context);
  int32_t id;
  if (argumentCount < 1 || JS_ToInt32(context, &id, arguments[0])) return JS_UNDEFINED;
  if (runtime->runningTaskId == id) runtime->runningTaskId = 0;
  for (int index = 0; index < runtime->taskCount; index++) {
    if (runtime->tasks[index].id != id) continue;
    task_free(runtime, &runtime->tasks[index]);
    runtime->tasks[index] = runtime->tasks[--runtime->taskCount];
    break;
  }
  return JS_UNDEFINED;
}

static JSValue microtask_run(JSContext* context, int argumentCount, JSValueConst* arguments) {
  return JS_Call(context, arguments[0], JS_UNDEFINED, 0, NULL);
}

static JSValue global_queue_microtask(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  if (argumentCount < 1 || !JS_IsFunction(context, arguments[0])) return JS_ThrowTypeError(context, "callback is not a function");
  if (JS_EnqueueJob(context, microtask_run, 1, arguments)) return JS_EXCEPTION;
  return JS_UNDEFINED;
}

static JSValue performance_now(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  return JS_NewFloat64(context, js_runtime_now());
}

static const char* const consoleLabels[] = {"", "warn: ", "error: "};

static JSValue console_print(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments, int level) {
  fputs(consoleLabels[level], stdout);
  for (int index = 0; index < argumentCount; index++) {
    if (index > 0) fputc(' ', stdout);
    print_value(context, arguments[index]);
  }
  fputc('\n', stdout);
  return JS_UNDEFINED;
}

static const JSCFunctionListEntry consoleFunctions[] = {
  JS_CFUNC_MAGIC_DEF("log", 0, console_print, 0),
  JS_CFUNC_MAGIC_DEF("info", 0, console_print, 0),
  JS_CFUNC_MAGIC_DEF("debug", 0, console_print, 0),
  JS_CFUNC_MAGIC_DEF("warn", 0, console_print, 1),
  JS_CFUNC_MAGIC_DEF("error", 0, console_print, 2),
};

static const JSCFunctionListEntry performanceFunctions[] = {
  JS_CFUNC_DEF("now", 0, performance_now),
};

static const JSCFunctionListEntry globalFunctions[] = {
  JS_CFUNC_DEF("setTimeout", 2, global_set_timeout),
  JS_CFUNC_DEF("setInterval", 2, global_set_interval),
  JS_CFUNC_DEF("setImmediate", 1, global_set_immediate),
  JS_CFUNC_DEF("requestAnimationFrame", 1, global_request_animation_frame),
  JS_CFUNC_DEF("clearTimeout", 1, global_clear_task),
  JS_CFUNC_DEF("clearInterval", 1, global_clear_task),
  JS_CFUNC_DEF("clearImmediate", 1, global_clear_task),
  JS_CFUNC_DEF("cancelAnimationFrame", 1, global_clear_task),
  JS_CFUNC_DEF("queueMicrotask", 1, global_queue_microtask),
  JS_OBJECT_DEF("console", consoleFunctions, sizeof consoleFunctions / sizeof consoleFunctions[0], JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE),
  JS_OBJECT_DEF("performance", performanceFunctions, sizeof performanceFunctions / sizeof performanceFunctions[0], JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE),
};

static JSValue eval_source(JsRuntime* runtime, const char* source, size_t length, const char* fileName, int flags) {
  char* terminated = malloc(length + 1);
  memcpy(terminated, source, length);
  terminated[length] = 0;
  JSValue result = JS_Eval(runtime->context, terminated, length, fileName, JS_EVAL_TYPE_GLOBAL | flags);
  free(terminated);
  return result;
}

bool js_runtime_eval(JsRuntime* runtime, const char* source, size_t length, const char* fileName) {
  bool isOk = settle(runtime, eval_source(runtime, source, length, fileName, 0));
  js_runtime_run_jobs(runtime);
  return isOk;
}

uint8_t* js_runtime_compile(JsRuntime* runtime, const char* source, size_t length, const char* fileName, size_t* bytecodeLength) {
  JSValue function = eval_source(runtime, source, length, fileName, JS_EVAL_FLAG_COMPILE_ONLY);
  if (JS_IsException(function)) {
    js_runtime_report_exception(runtime);
    return NULL;
  }
  uint8_t* bytecode = JS_WriteObject(runtime->context, bytecodeLength, function, JS_WRITE_OBJ_BYTECODE);
  JS_FreeValue(runtime->context, function);
  if (!bytecode) js_runtime_report_exception(runtime);
  return bytecode;
}

bool js_runtime_eval_bytecode(JsRuntime* runtime, const uint8_t* bytecode, size_t length) {
  JSValue function = JS_ReadObject(runtime->context, bytecode, length, JS_READ_OBJ_BYTECODE);
  if (JS_IsException(function)) {
    js_runtime_report_exception(runtime);
    return false;
  }
  bool isOk = settle(runtime, JS_EvalFunction(runtime->context, function));
  js_runtime_run_jobs(runtime);
  return isOk;
}

bool js_runtime_call(JsRuntime* runtime, JSValueConst function, int argumentCount, JSValueConst* arguments) {
  bool isOk = settle(runtime, JS_Call(runtime->context, function, JS_UNDEFINED, argumentCount, arguments));
  js_runtime_run_jobs(runtime);
  return isOk;
}

void js_runtime_register_function(JsRuntime* runtime, const char* objectName, const char* name, JSCFunction* function, int argumentCount) {
  JSContext* context = runtime->context;
  JSValue global = JS_GetGlobalObject(context);
  JSValue target = objectName ? JS_GetPropertyStr(context, global, objectName) : JS_DupValue(context, global);
  if (!JS_IsObject(target)) {
    target = JS_NewObject(context);
    JS_SetPropertyStr(context, global, objectName, JS_DupValue(context, target));
  }
  JS_SetPropertyStr(context, target, name, JS_NewCFunction(context, function, name, argumentCount));
  JS_FreeValue(context, target);
  JS_FreeValue(context, global);
}

static bool task_is_before(const JsTask* task, const JsTask* other) {
  if (task->kind == TASK_FRAME || task->dueMs == other->dueMs) return task->sequence < other->sequence;
  return task->dueMs < other->dueMs;
}

static int next_timer_task(JsRuntime* runtime, double nowMs) {
  int next = -1;
  for (int index = 0; index < runtime->taskCount; index++) {
    JsTask* task = &runtime->tasks[index];
    if (task->kind == TASK_FRAME || task->dueMs > nowMs) continue;
    if (next < 0 || task_is_before(task, &runtime->tasks[next])) next = index;
  }
  return next;
}

static int next_frame_task(JsRuntime* runtime, uint32_t sequenceLimit) {
  int next = -1;
  for (int index = 0; index < runtime->taskCount; index++) {
    JsTask* task = &runtime->tasks[index];
    if (task->kind != TASK_FRAME || task->sequence >= sequenceLimit) continue;
    if (next < 0 || task_is_before(task, &runtime->tasks[next])) next = index;
  }
  return next;
}

static void task_run(JsRuntime* runtime, int index, double frameTimeMs) {
  JSContext* context = runtime->context;
  JsTask task = runtime->tasks[index];
  runtime->tasks[index] = runtime->tasks[--runtime->taskCount];
  runtime->runningTaskId = task.id;
  JSValue frameTime = JS_NewFloat64(context, frameTimeMs);
  bool isFrame = task.kind == TASK_FRAME;
  settle(runtime, JS_Call(context, task.function, JS_UNDEFINED, isFrame ? 1 : task.argumentCount, isFrame ? &frameTime : task.arguments));
  bool shouldRepeat = task.kind == TASK_INTERVAL && runtime->runningTaskId == task.id;
  runtime->runningTaskId = 0;
  if (shouldRepeat) {
    task.dueMs = js_runtime_now() + (task.intervalMs > MINIMUM_INTERVAL_MS ? task.intervalMs : MINIMUM_INTERVAL_MS);
    task.sequence = runtime->nextSequence++;
    task_push(runtime, task);
  } else {
    task_free(runtime, &task);
  }
  js_runtime_run_jobs(runtime);
}

static void run_timer_tasks(JsRuntime* runtime, double deadlineMs) {
  for (;;) {
    double nowMs = js_runtime_now();
    int index = next_timer_task(runtime, nowMs);
    if (index < 0 || nowMs >= deadlineMs) return;
    task_run(runtime, index, 0);
  }
}

static void run_frame_tasks(JsRuntime* runtime, double frameTimeMs) {
  uint32_t sequenceLimit = runtime->nextSequence;
  for (;;) {
    int index = next_frame_task(runtime, sequenceLimit);
    if (index < 0) return;
    task_run(runtime, index, frameTimeMs);
  }
}

static double next_timer_delay(JsRuntime* runtime) {
  double nowMs = js_runtime_now();
  double delayMs = -1;
  for (int index = 0; index < runtime->taskCount; index++) {
    JsTask* task = &runtime->tasks[index];
    if (task->kind == TASK_FRAME) continue;
    double taskDelayMs = task->dueMs > nowMs ? task->dueMs - nowMs : 0;
    if (delayMs < 0 || taskDelayMs < delayMs) delayMs = taskDelayMs;
  }
  return delayMs;
}

double js_runtime_tick(JsRuntime* runtime, double nowMs) {
  double deadlineMs = js_runtime_now() + TICK_BUDGET_MS;
  js_runtime_run_jobs(runtime);
  run_timer_tasks(runtime, deadlineMs);
  run_frame_tasks(runtime, nowMs);
  run_timer_tasks(runtime, deadlineMs);
  return next_timer_delay(runtime);
}

bool js_runtime_is_idle(JsRuntime* runtime) {
  return runtime->taskCount == 0 && !JS_IsJobPending(runtime->engine);
}

JsRuntime* js_runtime_create(JsRuntimeOptions options) {
  JsRuntime* runtime = calloc(1, sizeof(JsRuntime));
  runtime->engine = JS_NewRuntime();
  runtime->context = JS_NewContext(runtime->engine);
  runtime->nextTaskId = 1;
  JS_SetMaxStackSize(runtime->engine, options.stackSizeInBytes ? options.stackSizeInBytes : DEFAULT_STACK_SIZE_IN_BYTES);
  if (options.memoryLimitInBytes) JS_SetMemoryLimit(runtime->engine, options.memoryLimitInBytes);
  JS_SetContextOpaque(runtime->context, runtime);
  JS_SetHostPromiseRejectionTracker(runtime->engine, track_rejection, runtime);
  JSValue global = JS_GetGlobalObject(runtime->context);
  JS_SetPropertyFunctionList(runtime->context, global, globalFunctions, sizeof globalFunctions / sizeof globalFunctions[0]);
  JS_FreeValue(runtime->context, global);
  js_runtime_eval(runtime, js_prelude_source, js_prelude_source_end - js_prelude_source, "js-prelude.js");
  return runtime;
}

void js_runtime_destroy(JsRuntime* runtime) {
  for (int index = 0; index < runtime->taskCount; index++) task_free(runtime, &runtime->tasks[index]);
  for (int index = 0; index < runtime->rejectionCount; index++) {
    JS_FreeValue(runtime->context, runtime->rejections[index].promise);
    JS_FreeValue(runtime->context, runtime->rejections[index].reason);
  }
  free(runtime->tasks);
  free(runtime->rejections);
  JS_FreeContext(runtime->context);
  JS_FreeRuntime(runtime->engine);
  free(runtime);
}

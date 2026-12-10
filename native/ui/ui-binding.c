#include "ui-binding.h"
#include "quickjs.h"
#include "ui-commands.h"
#include "ui.h"

static uint32_t uint_arg(JSContext* context, JSValueConst value) {
  uint32_t result = 0;
  JS_ToUint32(context, &result, value);
  return result;
}

static double number_arg(JSContext* context, JSValueConst value) {
  double result = 0;
  JS_ToFloat64(context, &result, value);
  return result;
}

static JSValue js_create(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  ui_command_create(uint_arg(context, argv[0]), (ViewType)uint_arg(context, argv[1]));
  return JS_UNDEFINED;
}

static JSValue js_set_props(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  uint32_t tag = uint_arg(context, argv[0]);
  uint32_t length = 0;
  JSValue lengthValue = JS_GetPropertyStr(context, argv[1], "length");
  JS_ToUint32(context, &length, lengthValue);
  JS_FreeValue(context, lengthValue);
  for (uint32_t index = 0; index + 1 < length; index += 2) {
    JSValue idValue = JS_GetPropertyUint32(context, argv[1], index);
    JSValue value = JS_GetPropertyUint32(context, argv[1], index + 1);
    PropId prop = (PropId)uint_arg(context, idValue);
    if (JS_IsNumber(value)) {
      ui_command_set_number(tag, prop, number_arg(context, value));
    } else if (JS_IsString(value)) {
      const char* string = JS_ToCString(context, value);
      ui_command_set_string(tag, prop, string);
      JS_FreeCString(context, string);
    } else {
      ui_command_reset(tag, prop);
    }
    JS_FreeValue(context, idValue);
    JS_FreeValue(context, value);
  }
  return JS_UNDEFINED;
}

static JSValue js_set_text(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  const char* text = JS_ToCString(context, argv[1]);
  ui_command_set_text(uint_arg(context, argv[0]), text ? text : "");
  JS_FreeCString(context, text);
  return JS_UNDEFINED;
}

static JSValue js_insert(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  ui_command_insert(uint_arg(context, argv[0]), uint_arg(context, argv[1]), uint_arg(context, argv[2]));
  return JS_UNDEFINED;
}

static JSValue js_remove(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  ui_command_remove(uint_arg(context, argv[0]), uint_arg(context, argv[1]));
  return JS_UNDEFINED;
}

static JSValue js_set_root(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  ui_command_set_root(uint_arg(context, argv[0]));
  return JS_UNDEFINED;
}

static JSValue js_commit(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  ui_command_commit();
  return JS_UNDEFINED;
}

static JSValue js_measure(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  float values[6];
  ui_lock();
  ui_measure(uint_arg(context, argv[0]), values);
  ui_unlock();
  JSValue array = JS_NewArray(context);
  for (uint32_t index = 0; index < 6; index++) JS_SetPropertyUint32(context, array, index, JS_NewFloat64(context, values[index]));
  return array;
}

static JSValue js_focus(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  ui_command_focus(uint_arg(context, argv[0]));
  return JS_UNDEFINED;
}

static JSValue js_scroll_to(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  ui_command_scroll_to(uint_arg(context, argv[0]), number_arg(context, argv[1]), number_arg(context, argv[2]), JS_ToBool(context, argv[3]));
  return JS_UNDEFINED;
}

static JSValue js_show_keyboard(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  const char* title = JS_ToCString(context, argv[1]);
  const char* text = JS_ToCString(context, argv[2]);
  ui_command_show_keyboard(uint_arg(context, argv[0]), title ? title : "", text ? text : "");
  JS_FreeCString(context, title);
  JS_FreeCString(context, text);
  return JS_UNDEFINED;
}

static const JSCFunctionListEntry UI_FUNCTIONS[] = {
  JS_CFUNC_DEF("create", 2, js_create),
  JS_CFUNC_DEF("setProps", 2, js_set_props),
  JS_CFUNC_DEF("setText", 2, js_set_text),
  JS_CFUNC_DEF("insert", 3, js_insert),
  JS_CFUNC_DEF("remove", 2, js_remove),
  JS_CFUNC_DEF("setRoot", 1, js_set_root),
  JS_CFUNC_DEF("commit", 0, js_commit),
  JS_CFUNC_DEF("measure", 1, js_measure),
  JS_CFUNC_DEF("focus", 1, js_focus),
  JS_CFUNC_DEF("scrollTo", 4, js_scroll_to),
  JS_CFUNC_DEF("showKeyboard", 3, js_show_keyboard),
};

void ui_binding_install(JSContext* context) {
  JSValue global = JS_GetGlobalObject(context);
  JSValue object = JS_NewObject(context);
  JS_SetPropertyFunctionList(context, object, UI_FUNCTIONS, sizeof(UI_FUNCTIONS) / sizeof(UI_FUNCTIONS[0]));
  JS_SetPropertyStr(context, global, "__rnxUI", object);
  JS_FreeValue(context, global);
}

static void report_exception(JSContext* context) {
  JSValue exception = JS_GetException(context);
  const char* message = JS_ToCString(context, exception);
  JSValue stack = JS_GetPropertyStr(context, exception, "stack");
  const char* stackText = JS_ToCString(context, stack);
  ui_binding_log(message ? message : "exception", stackText ? stackText : "");
  JS_FreeCString(context, message);
  JS_FreeCString(context, stackText);
  JS_FreeValue(context, stack);
  JS_FreeValue(context, exception);
}

static void call_global(JSContext* context, const char* name, int argc, JSValue* argv) {
  JSValue global = JS_GetGlobalObject(context);
  JSValue function = JS_GetPropertyStr(context, global, name);
  if (JS_IsFunction(context, function)) {
    JSValue result = JS_Call(context, function, global, argc, argv);
    if (JS_IsException(result)) report_exception(context);
    JS_FreeValue(context, result);
  }
  JS_FreeValue(context, function);
  JS_FreeValue(context, global);
  for (int index = 0; index < argc; index++) JS_FreeValue(context, argv[index]);
}

uint32_t ui_binding_dispatch(JSContext* context) {
  uint32_t dispatched = 0;
  UiInput input;
  while (ui_take_input(&input)) {
    JSValue argv[] = {JS_NewInt32(context, input.button), JS_NewBool(context, input.isPressed)};
    call_global(context, "__rnxDispatchInput", 2, argv);
    dispatched++;
  }
  UiEvent event;
  while (ui_take_event(&event)) {
    JSValue values = JS_NewArray(context);
    for (uint32_t index = 0; index < event.valueCount; index++) JS_SetPropertyUint32(context, values, index, JS_NewFloat64(context, event.values[index]));
    JSValue argv[] = {
      JS_NewUint32(context, event.tag),
      JS_NewInt32(context, event.event),
      values,
      JS_NewString(context, event.text ? event.text : ""),
    };
    call_global(context, "__rnxDispatchEvent", 4, argv);
    ui_free_event(&event);
    dispatched++;
  }
  return dispatched;
}

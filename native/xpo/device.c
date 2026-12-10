#include <stdio.h>
#include "xbox.h"
#include "xpo.h"

#define PAGE_SIZE_IN_BYTES 4096.0
#define GAMERTAG_CAPACITY 16
#define XUID_TYPE_ANY 3
#define XNET_CALLER_TITLE 1

static void set_number(JSContext* context, JSValueConst object, const char* name, double value) {
  JS_SetPropertyStr(context, object, name, JS_NewFloat64(context, value));
}

static void set_flag(JSContext* context, JSValueConst object, const char* name, bool value) {
  JS_SetPropertyStr(context, object, name, JS_NewBool(context, value));
}

static JSValue video_mode(JSContext* context) {
  XVIDEO_MODE mode = {0};
  XGetVideoMode(&mode);
  JSValue video = JS_NewObject(context);
  set_number(context, video, "width", mode.DisplayWidth);
  set_number(context, video, "height", mode.DisplayHeight);
  set_number(context, video, "refreshRate", mode.RefreshRate);
  set_number(context, video, "standard", mode.VideoStandard);
  set_flag(context, video, "isInterlaced", mode.IsInterlaced);
  set_flag(context, video, "isWidescreen", mode.IsWideScreen);
  set_flag(context, video, "isHighDefinition", mode.IsHiDef);
  return video;
}

static JSValue js_constants(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  const XBOX_KRNL_VERSION* kernel = __imp_XboxKrnlVersion;
  const XBOX_HARDWARE_INFO* hardware = __imp_XboxHardwareInfo;
  uint32_t systemVersion = XamGetSystemVersion();
  MM_STATISTICS statistics = {.Length = sizeof(MM_STATISTICS)};
  MmQueryStatistics(&statistics);
  char kernelVersion[32];
  snprintf(kernelVersion, sizeof(kernelVersion), "%u.%u.%u.%u", kernel->Major, kernel->Minor, kernel->Build, kernel->Qfe);
  char dashboardVersion[32];
  snprintf(dashboardVersion, sizeof(dashboardVersion), "%u.%u.%u.%u", systemVersion >> 28, (systemVersion >> 24) & 0xF, (systemVersion >> 8) & 0xFFFF, systemVersion & 0xFF);

  JSValue constants = JS_NewObject(context);
  JS_SetPropertyStr(context, constants, "kernelVersion", JS_NewString(context, kernelVersion));
  JS_SetPropertyStr(context, constants, "dashboardVersion", systemVersion ? JS_NewString(context, dashboardVersion) : JS_NULL);
  set_flag(context, constants, "isEmulator", xpo_is_emulator());
  set_number(context, constants, "titleId", XamGetCurrentTitleId());
  set_number(context, constants, "hardwareFlags", hardware->Flags);
  set_number(context, constants, "processorCount", hardware->NumberOfProcessors);
  set_number(context, constants, "totalMemory", statistics.TotalPhysicalPages * PAGE_SIZE_IN_BYTES);
  set_number(context, constants, "language", XGetLanguage());
  set_number(context, constants, "locale", XamGetLocale());
  JS_SetPropertyStr(context, constants, "videoMode", video_mode(context));
  return constants;
}

static JSValue js_user(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  uint32_t userIndex = 0;
  JS_ToUint32(context, &userIndex, argv[0]);
  uint32_t signInState = userIndex < XPO_USER_COUNT ? XamUserGetSigninState(userIndex) : 0;
  char gamertag[GAMERTAG_CAPACITY] = {0};
  uint64_t xuid = 0;
  bool hasGamertag = signInState && XamUserGetName(userIndex, gamertag, sizeof(gamertag)) == 0;
  bool hasXuid = signInState && XamUserGetXUID(userIndex, XUID_TYPE_ANY, &xuid) == 0;
  char xuidText[20];
  snprintf(xuidText, sizeof(xuidText), "%08X%08X", (uint32_t)(xuid >> 32), (uint32_t)xuid);

  JSValue user = JS_NewObject(context);
  set_number(context, user, "signInState", signInState);
  JS_SetPropertyStr(context, user, "gamertag", hasGamertag ? JS_NewString(context, gamertag) : JS_NULL);
  JS_SetPropertyStr(context, user, "xuid", hasXuid ? JS_NewString(context, xuidText) : JS_NULL);
  return user;
}

static JSValue js_free_memory(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  MM_STATISTICS statistics = {.Length = sizeof(MM_STATISTICS)};
  if (MmQueryStatistics(&statistics) < 0) return JS_NewInt32(context, 0);
  return JS_NewFloat64(context, statistics.Title.AvailablePages * PAGE_SIZE_IN_BYTES);
}

static JSValue js_ethernet_link(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  return JS_NewUint32(context, NetDll_XNetGetEthernetLinkStatus(XNET_CALLER_TITLE));
}

void xpo_device_install(JsRuntime* runtime) {
  js_runtime_register_function(runtime, "__xpo", "deviceConstants", js_constants, 0);
  js_runtime_register_function(runtime, "__xpo", "deviceUser", js_user, 1);
  js_runtime_register_function(runtime, "__xpo", "deviceFreeMemory", js_free_memory, 0);
  js_runtime_register_function(runtime, "__xpo", "deviceEthernetLink", js_ethernet_link, 0);
}

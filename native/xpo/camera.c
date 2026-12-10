#include <stdio.h>
#include "xbox.h"
#include "xpo.h"

#define TILT_LIMIT_IN_DEGREES 27

static JSValue js_status(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  XNUI_DEVICE_STATUS device = {0};
  uint32_t result = XamNuiGetDeviceStatus(&device);
  JSValue status = JS_NewObject(context);
  JS_SetPropertyStr(context, status, "isKinectReady", JS_NewBool(context, XamNuiIsDeviceReady() != 0));
  JS_SetPropertyStr(context, status, "kinectResult", JS_NewUint32(context, result));
  JS_SetPropertyStr(context, status, "kinectCameraStatus", JS_NewUint32(context, device.CameraStatus));
  JS_SetPropertyStr(context, status, "kinectTiltStatus", JS_NewUint32(context, device.TiltStatus));
  JS_SetPropertyStr(context, status, "kinectMicStatus", JS_NewUint32(context, device.MicStatus));
  JS_SetPropertyStr(context, status, "kinectStatusBits", JS_NewUint32(context, device.StatusBits));
  JS_SetPropertyStr(context, status, "liveVisionState", JS_NewUint32(context, XUsbcamGetState()));
  return status;
}

static JSValue kinect_error(JSContext* context, const char* action, uint32_t result) {
  char message[96];
  snprintf(message, sizeof(message), "%s failed with HRESULT 0x%08X", action, (unsigned)result);
  return JS_Throw(context, xpo_error(context, "ERR_CAMERA_TILT", message));
}

static JSValue kinect_missing(JSContext* context) {
  return JS_Throw(context, xpo_error(context, "ERR_CAMERA_UNAVAILABLE", "No Kinect sensor is ready"));
}

static JSValue js_tilt(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  if (!XamNuiIsDeviceReady()) return kinect_missing(context);
  int32_t angleInDegrees = 0;
  uint32_t isMoving = 0;
  uint32_t result = XamNuiCameraElevationGetAngle(&angleInDegrees, &isMoving);
  if ((int32_t)result < 0) return kinect_error(context, "XamNuiCameraElevationGetAngle", result);
  JSValue tilt = JS_NewObject(context);
  JS_SetPropertyStr(context, tilt, "angle", JS_NewInt32(context, angleInDegrees));
  JS_SetPropertyStr(context, tilt, "isMoving", JS_NewBool(context, isMoving != 0));
  return tilt;
}

static JSValue js_set_tilt(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  if (!XamNuiIsDeviceReady()) return kinect_missing(context);
  int32_t angleInDegrees = 0;
  JS_ToInt32(context, &angleInDegrees, argv[0]);
  if (angleInDegrees > TILT_LIMIT_IN_DEGREES) angleInDegrees = TILT_LIMIT_IN_DEGREES;
  if (angleInDegrees < -TILT_LIMIT_IN_DEGREES) angleInDegrees = -TILT_LIMIT_IN_DEGREES;
  uint32_t result = XamNuiCameraElevationSetAngle(angleInDegrees);
  if ((int32_t)result < 0) return kinect_error(context, "XamNuiCameraElevationSetAngle", result);
  return JS_NewInt32(context, angleInDegrees);
}

void xpo_camera_install(JsRuntime* runtime) {
  js_runtime_register_function(runtime, "__xpo", "cameraStatus", js_status, 0);
  js_runtime_register_function(runtime, "__xpo", "cameraTilt", js_tilt, 0);
  js_runtime_register_function(runtime, "__xpo", "cameraSetTilt", js_set_tilt, 1);
}

#pragma once

#include <stdint.h>

typedef int32_t NTSTATUS;
typedef void* HANDLE;

typedef struct {
  int64_t QuadPart;
} LARGE_INTEGER;

typedef struct {
  uint16_t wButtons;
  uint8_t bLeftTrigger;
  uint8_t bRightTrigger;
  int16_t sThumbLX;
  int16_t sThumbLY;
  int16_t sThumbRX;
  int16_t sThumbRY;
} XINPUT_GAMEPAD;

typedef struct {
  uint32_t dwPacketNumber;
  XINPUT_GAMEPAD Gamepad;
} XINPUT_STATE;

typedef struct {
  uint16_t wLeftMotorSpeed;
  uint16_t wRightMotorSpeed;
} XINPUT_VIBRATION;

typedef struct {
  uint8_t Type;
  uint8_t SubType;
  uint16_t Flags;
  XINPUT_GAMEPAD Gamepad;
  XINPUT_VIBRATION Vibration;
} XINPUT_CAPABILITIES;

typedef struct {
  uint32_t Status;
  uint32_t InternalLow;
  uint32_t InternalHigh;
  uint32_t InternalContext;
  HANDLE hEvent;
  uint32_t dwCompletionRoutine;
  uint32_t dwCompletionContext;
  uint32_t dwExtendedError;
} XOVERLAPPED;

typedef struct {
  int32_t Type;
  uint8_t Absolute;
  uint8_t Size;
  uint8_t Inserted;
  uint8_t DebugActive;
  int32_t SignalState;
  void* WaitListFlink;
  void* WaitListBlink;
} X_DISPATCHER_HEADER;

typedef struct {
  X_DISPATCHER_HEADER Header;
} X_KEVENT;

typedef struct {
  uint32_t Unknown[7];
} X_RTL_CRITICAL_SECTION;

#define XINPUT_GAMEPAD_DPAD_UP 0x0001
#define XINPUT_GAMEPAD_DPAD_DOWN 0x0002
#define XINPUT_GAMEPAD_DPAD_LEFT 0x0004
#define XINPUT_GAMEPAD_DPAD_RIGHT 0x0008
#define XINPUT_GAMEPAD_START 0x0010
#define XINPUT_GAMEPAD_BACK 0x0020
#define XINPUT_GAMEPAD_LEFT_THUMB 0x0040
#define XINPUT_GAMEPAD_RIGHT_THUMB 0x0080
#define XINPUT_GAMEPAD_LEFT_SHOULDER 0x0100
#define XINPUT_GAMEPAD_RIGHT_SHOULDER 0x0200
#define XINPUT_GAMEPAD_A 0x1000
#define XINPUT_GAMEPAD_B 0x2000
#define XINPUT_GAMEPAD_X 0x4000
#define XINPUT_GAMEPAD_Y 0x8000

#define PAGE_READWRITE 0x04
#define PAGE_NOCACHE 0x200
#define PAGE_WRITECOMBINE 0x400
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_LARGE_PAGES 0x20000000

#define GPU_REGISTERS 0x7FC80000u

uint32_t DbgPrint(const char* format, ...);
NTSTATUS KeDelayExecutionThread(uint32_t processorMode, uint32_t alertable, LARGE_INTEGER* interval);
NTSTATUS NtAllocateVirtualMemory(void** baseAddress, uint32_t* regionSize, uint32_t allocationType, uint32_t protect, uint32_t debugMemory);
void* MmAllocatePhysicalMemoryEx(uint32_t flags, uint32_t size, uint32_t protect, uint32_t minAddress, uint32_t maxAddress, uint32_t alignment);
uint32_t MmGetPhysicalAddress(const void* address);
void MmFreePhysicalMemory(uint32_t type, void* address);
uint32_t KeQueryPerformanceFrequency(void);
void KeQuerySystemTime(LARGE_INTEGER* time);
NTSTATUS ExCreateThread(HANDLE* handle, uint32_t stackSize, uint32_t* threadId, void* xapiStartup, void* startAddress, void* context, uint32_t creationFlags);
uint32_t KeSetAffinityThread(void* thread, uint32_t affinity, uint32_t* previous);
NTSTATUS NtClose(HANDLE handle);
NTSTATUS NtWaitForSingleObjectEx(HANDLE handle, uint32_t waitMode, uint32_t alertable, LARGE_INTEGER* timeout);
NTSTATUS NtCreateEvent(HANDLE* handle, void* objectAttributes, uint32_t eventType, uint32_t initialState);
NTSTATUS NtSetEvent(HANDLE handle, int32_t* previousState);
void RtlInitializeCriticalSection(X_RTL_CRITICAL_SECTION* section);
void RtlEnterCriticalSection(X_RTL_CRITICAL_SECTION* section);
void RtlLeaveCriticalSection(X_RTL_CRITICAL_SECTION* section);
void KeInitializeEvent(X_KEVENT* event, uint32_t type, uint32_t state);
int32_t KeSetEvent(X_KEVENT* event, int32_t increment, uint32_t wait);
NTSTATUS KeWaitForSingleObject(void* object, uint32_t reason, uint32_t mode, uint32_t alertable, LARGE_INTEGER* timeout);

void VdInitializeRingBuffer(uint32_t physicalAddress, uint32_t sizeLog2);
void VdEnableRingBufferRPtrWriteBack(uint32_t physicalAddress, uint32_t blockSizeLog2);
void VdSetGraphicsInterruptCallback(void* callback, void* userData);
uint32_t VdInitializeEngines(uint32_t unknown, void* callback, void* argument, const uint32_t* pfpMicrocode, const uint32_t* meMicrocode);
void VdShutdownEngines(void);
void VdGetSystemCommandBuffer(void* buffer, uint32_t* unknown);
void VdSetSystemCommandBufferGpuIdentifierAddress(volatile uint32_t* address);
void VdSwap(void* ringBufferSlot, const uint32_t* fetchConstant, volatile uint32_t* systemWriteback, uint32_t* systemCommandBuffer, uint32_t systemCommandBufferValue, uint32_t* frontBufferAddress, uint32_t* textureFormat, uint32_t* colorSpace, uint32_t* width, uint32_t* height);

uint32_t XamInputGetState(uint32_t userIndex, uint32_t flags, XINPUT_STATE* state);
uint32_t XamInputSetState(uint32_t userIndex, uint32_t flags, XINPUT_VIBRATION* vibration);
uint32_t XamInputGetCapabilities(uint32_t userIndex, uint32_t flags, XINPUT_CAPABILITIES* capabilities);
void XamLoaderTerminateTitle(void);
uint32_t XamShowKeyboardUI(uint32_t userIndex, uint32_t flags, const uint16_t* defaultText, const uint16_t* title, const uint16_t* description, uint16_t* result, uint32_t maxLength, XOVERLAPPED* overlapped);
uint32_t XGetOverlappedResult(XOVERLAPPED* overlapped, uint32_t* result, uint32_t wait);
uint32_t XamGetOverlappedResult(XOVERLAPPED* overlapped, uint32_t* result, uint32_t wait);

uint32_t KeTlsAlloc(void);
uint32_t KeTlsGetValue(uint32_t index);
uint32_t KeTlsSetValue(uint32_t index, uint32_t value);
NTSTATUS NtYieldExecution(void);
uint32_t RtlTryEnterCriticalSection(X_RTL_CRITICAL_SECTION* section);
NTSTATUS ObReferenceObjectByHandle(HANDLE handle, void* objectType, void** object);
void ObDereferenceObject(void* object);

typedef struct {
  uint16_t Length;
  uint16_t MaximumLength;
  const char* Buffer;
} X_ANSI_STRING;

typedef struct {
  HANDLE RootDirectory;
  X_ANSI_STRING* ObjectName;
  uint32_t Attributes;
} X_OBJECT_ATTRIBUTES;

typedef struct {
  NTSTATUS Status;
  uint32_t Information;
} X_IO_STATUS_BLOCK;

typedef struct {
  LARGE_INTEGER CreationTime;
  LARGE_INTEGER LastAccessTime;
  LARGE_INTEGER LastWriteTime;
  LARGE_INTEGER ChangeTime;
  LARGE_INTEGER AllocationSize;
  LARGE_INTEGER EndOfFile;
  uint32_t FileAttributes;
  uint32_t Padding;
} X_FILE_NETWORK_OPEN_INFORMATION;

typedef struct {
  uint16_t Major;
  uint16_t Minor;
  uint16_t Build;
  uint16_t Qfe;
} XBOX_KRNL_VERSION;

typedef struct {
  uint32_t Flags;
  uint8_t NumberOfProcessors;
  uint8_t PciBridgeRevisionId;
  uint8_t Reserved[6];
  uint16_t BldrMagic;
  uint16_t BldrFlags;
} XBOX_HARDWARE_INFO;

typedef struct {
  uint32_t DisplayWidth;
  uint32_t DisplayHeight;
  uint32_t IsInterlaced;
  uint32_t IsWideScreen;
  uint32_t IsHiDef;
  float RefreshRate;
  uint32_t VideoStandard;
  uint32_t Reserved[5];
} XVIDEO_MODE;

typedef struct {
  uint32_t AvailablePages;
  uint32_t TotalVirtualMemoryBytes;
  uint32_t ReservedVirtualMemoryBytes;
  uint32_t PhysicalPages;
  uint32_t PoolPages;
  uint32_t StackPages;
  uint32_t ImagePages;
  uint32_t HeapPages;
  uint32_t VirtualPages;
  uint32_t PageTablePages;
  uint32_t CachePages;
} MM_STATISTICS_SECTION;

typedef struct {
  uint32_t Length;
  uint32_t TotalPhysicalPages;
  uint32_t KernelPages;
  MM_STATISTICS_SECTION Title;
  MM_STATISTICS_SECTION System;
  uint32_t HighestPhysicalPage;
} MM_STATISTICS;

typedef struct {
  uint32_t BatteryLevel;
  uint32_t BatteryType;
  uint32_t SignalStrength;
  uint32_t DeviceType;
  uint32_t DevicePort;
  uint32_t DeviceVersion;
  int32_t Jumped;
} XINPUT_DEVICE_STATS;

typedef struct {
  uint32_t CameraStatus;
  uint32_t TiltStatus;
  uint32_t MicStatus;
  uint32_t StatusBits;
} XNUI_DEVICE_STATUS;

typedef struct {
  uint32_t ButtonPressed;
  uint32_t Reserved;
} MESSAGEBOX_RESULT;

#define OB_DOS_DEVICES ((HANDLE)0xFFFFFFFD)
#define OBJ_CASE_INSENSITIVE 0x40

#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define SYNCHRONIZE 0x00100000u
#define DELETE 0x00010000u
#define FILE_SHARE_READ 0x01
#define FILE_OPEN 1
#define FILE_OPEN_IF 3
#define FILE_OVERWRITE_IF 5
#define FILE_DIRECTORY_FILE 0x01
#define FILE_SYNCHRONOUS_IO_NONALERT 0x20
#define FILE_NON_DIRECTORY_FILE 0x40
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_DISPOSITION_INFORMATION_CLASS 13
#define FILE_NETWORK_OPEN_INFORMATION_CLASS 34

#define XINPUT_CAPS_VOICE_SUPPORTED 0x0004

#define ERROR_IO_INCOMPLETE 996
#define ERROR_IO_PENDING 997
#define ERROR_CANCELLED 1223

extern const XBOX_KRNL_VERSION* const __imp_XboxKrnlVersion;
extern const XBOX_HARDWARE_INFO* const __imp_XboxHardwareInfo;

NTSTATUS NtCreateFile(HANDLE* handle, uint32_t desiredAccess, X_OBJECT_ATTRIBUTES* attributes, X_IO_STATUS_BLOCK* ioStatus, LARGE_INTEGER* allocationSize, uint32_t fileAttributes, uint32_t shareAccess, uint32_t createDisposition, uint32_t createOptions);
NTSTATUS NtReadFile(HANDLE handle, HANDLE event, void* apcRoutine, void* apcContext, X_IO_STATUS_BLOCK* ioStatus, void* buffer, uint32_t length, LARGE_INTEGER* byteOffset);
NTSTATUS NtWriteFile(HANDLE handle, HANDLE event, void* apcRoutine, void* apcContext, X_IO_STATUS_BLOCK* ioStatus, const void* buffer, uint32_t length, LARGE_INTEGER* byteOffset);
NTSTATUS NtQueryInformationFile(HANDLE handle, X_IO_STATUS_BLOCK* ioStatus, void* information, uint32_t length, uint32_t informationClass);
NTSTATUS NtSetInformationFile(HANDLE handle, X_IO_STATUS_BLOCK* ioStatus, void* information, uint32_t length, uint32_t informationClass);
NTSTATUS NtQueryFullAttributesFile(X_OBJECT_ATTRIBUTES* attributes, X_FILE_NETWORK_OPEN_INFORMATION* information);
NTSTATUS MmQueryStatistics(MM_STATISTICS* statistics);

uint32_t XAudioRegisterRenderDriverClient(uint32_t* callbackAndContext, uint32_t* driver);
uint32_t XAudioUnregisterRenderDriverClient(uint32_t driver);
uint32_t XAudioSubmitRenderDriverFrame(uint32_t driver, const float* samples);

uint32_t XamUserGetName(uint32_t userIndex, char* name, uint32_t nameLength);
uint32_t XamUserGetSigninState(uint32_t userIndex);
uint32_t XamUserGetXUID(uint32_t userIndex, uint32_t typeMask, uint64_t* xuid);
uint32_t XamGetCurrentTitleId(void);
uint32_t XamGetSystemVersion(void);
uint32_t XamGetLocale(void);
uint32_t XGetLanguage(void);
void XGetVideoMode(XVIDEO_MODE* mode);
void VdQueryVideoMode(XVIDEO_MODE* mode);
void VdCallGraphicsNotificationRoutines(uint32_t event, const void* data);
uint32_t NetDll_XNetGetEthernetLinkStatus(uint32_t caller);
uint32_t XamInputGetDeviceStats(uint32_t userIndex, XINPUT_DEVICE_STATS* stats);
uint32_t XamShowMessageBoxUI(uint32_t userIndex, const uint16_t* title, const uint16_t* text, uint32_t buttonCount, const uint16_t** buttons, uint32_t focusButton, uint32_t flags, MESSAGEBOX_RESULT* result, XOVERLAPPED* overlapped);

uint32_t XamVoiceCreate(uint32_t userIndex, uint32_t maxAttachedPackets, void** voice);
uint32_t XamVoiceClose(void* voice);
uint32_t XamVoiceHeadsetPresent(void* voice);
uint32_t XamVoiceGetMicArrayStatus(void);
uint32_t XamNuiGetDeviceStatus(XNUI_DEVICE_STATUS* status);
uint32_t XamNuiIsDeviceReady(void);
uint32_t XamNuiCameraElevationGetAngle(int32_t* angleInDegrees, uint32_t* isMoving);
uint32_t XamNuiCameraElevationSetAngle(int32_t angleInDegrees);
uint32_t XUsbcamGetState(void);
NTSTATUS NtResumeThread(HANDLE handle, uint32_t* suspendCount);

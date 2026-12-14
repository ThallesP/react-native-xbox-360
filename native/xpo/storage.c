#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "xbox.h"
#include "xpo.h"

#define STORAGE_THREAD_STACK (64u * 1024)
#define STORAGE_THREAD_PROCESSOR_MASK (1u << 5)
#define ROOT_CAPACITY 64
#define FILETIME_UNIX_EPOCH 116444736000000000LL
#define STATUS_OBJECT_NAME_NOT_FOUND ((NTSTATUS)0xC0000034)
#define STATUS_OBJECT_PATH_NOT_FOUND ((NTSTATUS)0xC000003A)
#define STATUS_NO_SUCH_FILE ((NTSTATUS)0xC000000F)
#define STATUS_ACCESS_DENIED ((NTSTATUS)0xC0000022)
#define STATUS_NO_MEMORY ((NTSTATUS)0xC0000017)

typedef enum { JOB_READ, JOB_WRITE, JOB_DELETE, JOB_INFO } JobKind;

typedef struct Job Job;

struct Job {
  Job* next;
  JobKind kind;
  char* path;
  char* data;
  uint32_t length;
  NTSTATUS status;
  X_FILE_NETWORK_OPEN_INFORMATION information;
  XpoPromise promise;
};

typedef struct {
  Job* first;
  Job* last;
} JobQueue;

static const char* const jobNames[] = {"read", "write", "delete", "info"};

static JobQueue pendingJobs;
static JobQueue completedJobs;
static X_RTL_CRITICAL_SECTION queueLock;
static X_KEVENT jobEvent;
static bool isThreadStarted;
static bool isRootResolved;
static char root[ROOT_CAPACITY];
static char sharedRoot[ROOT_CAPACITY];

#define SHARED_DIRECTORY "\\Device\\Harddisk0\\Partition1\\rnx"

void xpo_storage_thread_entry(void* context);

static void queue_push(JobQueue* queue, Job* job) {
  job->next = NULL;
  RtlEnterCriticalSection(&queueLock);
  if (queue->last) queue->last->next = job;
  else queue->first = job;
  queue->last = job;
  RtlLeaveCriticalSection(&queueLock);
}

static Job* queue_take(JobQueue* queue) {
  RtlEnterCriticalSection(&queueLock);
  Job* job = queue->first;
  if (job) queue->first = job->next;
  if (!queue->first) queue->last = NULL;
  RtlLeaveCriticalSection(&queueLock);
  return job;
}

static bool is_missing(NTSTATUS status) {
  return status == STATUS_OBJECT_NAME_NOT_FOUND || status == STATUS_OBJECT_PATH_NOT_FOUND || status == STATUS_NO_SUCH_FILE;
}

static NTSTATUS file_open(const char* path, uint32_t access, uint32_t disposition, uint32_t options, HANDLE* handle) {
  uint16_t length = (uint16_t)strlen(path);
  X_ANSI_STRING name = {length, length + 1, path};
  X_OBJECT_ATTRIBUTES attributes = {path[0] == '\\' ? 0 : OB_DOS_DEVICES, &name, OBJ_CASE_INSENSITIVE};
  X_IO_STATUS_BLOCK ioStatus = {0};
  uint32_t fileAttributes = options & FILE_DIRECTORY_FILE ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
  return NtCreateFile(handle, access | SYNCHRONIZE, &attributes, &ioStatus, 0, fileAttributes, FILE_SHARE_READ, disposition, options | FILE_SYNCHRONOUS_IO_NONALERT);
}

static NTSTATUS file_mark_deleted(HANDLE handle) {
  X_IO_STATUS_BLOCK ioStatus = {0};
  uint8_t shouldDelete = 1;
  return NtSetInformationFile(handle, &ioStatus, &shouldDelete, sizeof(shouldDelete), FILE_DISPOSITION_INFORMATION_CLASS);
}

static NTSTATUS job_read(Job* job) {
  HANDLE handle;
  NTSTATUS status = file_open(job->path, GENERIC_READ, FILE_OPEN, FILE_NON_DIRECTORY_FILE, &handle);
  if (status < 0) return status;
  X_IO_STATUS_BLOCK ioStatus = {0};
  status = NtQueryInformationFile(handle, &ioStatus, &job->information, sizeof(job->information), FILE_NETWORK_OPEN_INFORMATION_CLASS);
  uint32_t size = (uint32_t)job->information.EndOfFile.QuadPart;
  job->data = status < 0 ? NULL : malloc(size + 1);
  if (status >= 0 && !job->data) status = STATUS_NO_MEMORY;
  while (status >= 0 && job->length < size) {
    status = NtReadFile(handle, 0, 0, 0, &ioStatus, job->data + job->length, size - job->length, 0);
    if (status >= 0 && ioStatus.Information == 0) break;
    if (status >= 0) job->length += ioStatus.Information;
  }
  NtClose(handle);
  return status;
}

static NTSTATUS job_write(Job* job) {
  HANDLE handle;
  NTSTATUS status = file_open(job->path, GENERIC_WRITE, FILE_OVERWRITE_IF, FILE_NON_DIRECTORY_FILE, &handle);
  if (status < 0) return status;
  uint32_t written = 0;
  while (status >= 0 && written < job->length) {
    X_IO_STATUS_BLOCK ioStatus = {0};
    status = NtWriteFile(handle, 0, 0, 0, &ioStatus, job->data + written, job->length - written, 0);
    if (status >= 0 && ioStatus.Information == 0) status = STATUS_ACCESS_DENIED;
    if (status >= 0) written += ioStatus.Information;
  }
  NtClose(handle);
  return status;
}

static NTSTATUS job_delete(Job* job) {
  HANDLE handle;
  NTSTATUS status = file_open(job->path, DELETE, FILE_OPEN, 0, &handle);
  if (status < 0) return status;
  status = file_mark_deleted(handle);
  NtClose(handle);
  return status;
}

static NTSTATUS job_info(Job* job) {
  HANDLE handle;
  if (file_open(job->path, GENERIC_READ, FILE_OPEN, FILE_NON_DIRECTORY_FILE, &handle) >= 0) {
    X_IO_STATUS_BLOCK ioStatus = {0};
    NTSTATUS status = NtQueryInformationFile(handle, &ioStatus, &job->information, sizeof(job->information), FILE_NETWORK_OPEN_INFORMATION_CLASS);
    NtClose(handle);
    return status;
  }
  uint16_t length = (uint16_t)strlen(job->path);
  X_ANSI_STRING name = {length, length + 1, job->path};
  X_OBJECT_ATTRIBUTES attributes = {job->path[0] == '\\' ? 0 : OB_DOS_DEVICES, &name, OBJ_CASE_INSENSITIVE};
  return NtQueryFullAttributesFile(&attributes, &job->information);
}

static NTSTATUS (*const jobRunners[])(Job* job) = {job_read, job_write, job_delete, job_info};

void xpo_storage_thread(void* context) {
  for (;;) {
    KeWaitForSingleObject(&jobEvent, 0, 1, 0, 0);
    for (Job* job = queue_take(&pendingJobs); job; job = queue_take(&pendingJobs)) {
      job->status = jobRunners[job->kind](job);
      queue_push(&completedJobs, job);
    }
  }
}

static bool is_writable(const char* directory) {
  char path[ROOT_CAPACITY + 24];
  snprintf(path, sizeof(path), "%srnx-write-probe.tmp", directory);
  HANDLE handle;
  if (file_open(path, GENERIC_WRITE | DELETE, FILE_OPEN_IF, FILE_NON_DIRECTORY_FILE, &handle) < 0) return false;
  file_mark_deleted(handle);
  NtClose(handle);
  return true;
}

static bool directory_create_writable(char* directory) {
  size_t length = strlen(directory);
  directory[length - 1] = 0;
  HANDLE handle;
  if (file_open(directory, GENERIC_READ, FILE_OPEN_IF, FILE_DIRECTORY_FILE, &handle) >= 0) NtClose(handle);
  directory[length - 1] = '\\';
  return is_writable(directory);
}

static void root_resolve(void) {
  if (isRootResolved) return;
  isRootResolved = true;
  HANDLE shared;
  if (file_open(SHARED_DIRECTORY, GENERIC_READ, FILE_OPEN_IF, FILE_DIRECTORY_FILE, &shared) >= 0) NtClose(shared);
  char titleDirectory[ROOT_CAPACITY];
  char cacheDirectory[ROOT_CAPACITY];
  snprintf(titleDirectory, sizeof(titleDirectory), SHARED_DIRECTORY "\\%08X\\", XamGetCurrentTitleId());
  snprintf(cacheDirectory, sizeof(cacheDirectory), "cache:\\rnx-%08X\\", XamGetCurrentTitleId());
  if (is_writable("game:\\")) strcpy(root, "game:\\");
  else if (directory_create_writable(titleDirectory)) strcpy(root, titleDirectory);
  else if (directory_create_writable(cacheDirectory)) strcpy(root, cacheDirectory);
  if (is_writable(SHARED_DIRECTORY "\\")) strcpy(sharedRoot, SHARED_DIRECTORY "\\");
  else strcpy(sharedRoot, root);
  DbgPrint("XPO: storage root %s shared %s\n", root[0] ? root : "(no writable device)", sharedRoot[0] ? sharedRoot : "(none)");
}

static bool is_inside(const char* path, const char* directory) {
  return directory[0] && strncasecmp(path, directory, strlen(directory)) == 0;
}

static JSValue js_root(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  root_resolve();
  return JS_NewString(context, root);
}

static JSValue js_shared_root(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  root_resolve();
  return JS_NewString(context, sharedRoot);
}

static JSValue job_start(JSContext* context, JobKind kind, JSValueConst pathValue, JSValueConst dataValue) {
  root_resolve();
  Job* job = calloc(1, sizeof(Job));
  JSValue result = xpo_promise_create(context, &job->promise);
  job->kind = kind;
  const char* path = JS_ToCString(context, pathValue);
  bool isInsideRoot = path && (is_inside(path, root) || is_inside(path, sharedRoot)) && !strstr(path, "..");
  if (!isInsideRoot) {
    xpo_promise_reject(context, &job->promise, root[0] ? "ERR_FILE_OUTSIDE_ROOT" : "ERR_STORAGE_UNAVAILABLE", root[0] ? "The path is outside the title's directory" : "No writable storage device");
    JS_FreeCString(context, path);
    free(job);
    return result;
  }
  job->path = strdup(path);
  JS_FreeCString(context, path);
  if (kind == JOB_WRITE) {
    size_t length = 0;
    const char* data = JS_ToCStringLen(context, &length, dataValue);
    job->data = malloc(length + 1);
    memcpy(job->data, data ? data : "", length);
    job->length = (uint32_t)length;
    JS_FreeCString(context, data);
  }
  if (!isThreadStarted) xpo_thread_start(xpo_storage_thread_entry, STORAGE_THREAD_STACK, STORAGE_THREAD_PROCESSOR_MASK);
  isThreadStarted = true;
  queue_push(&pendingJobs, job);
  KeSetEvent(&jobEvent, 1, 0);
  return result;
}

static JSValue js_read(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  return job_start(context, JOB_READ, argv[0], JS_UNDEFINED);
}

static JSValue js_write(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  return job_start(context, JOB_WRITE, argv[0], argv[1]);
}

static JSValue js_delete(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  return job_start(context, JOB_DELETE, argv[0], JS_UNDEFINED);
}

static JSValue js_info(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  return job_start(context, JOB_INFO, argv[0], JS_UNDEFINED);
}

static JSValue info_value(JSContext* context, const Job* job) {
  bool doesExist = job->status >= 0;
  const X_FILE_NETWORK_OPEN_INFORMATION* information = &job->information;
  JSValue info = JS_NewObject(context);
  JS_SetPropertyStr(context, info, "exists", JS_NewBool(context, doesExist));
  JS_SetPropertyStr(context, info, "isDirectory", JS_NewBool(context, doesExist && (information->FileAttributes & FILE_ATTRIBUTE_DIRECTORY)));
  JS_SetPropertyStr(context, info, "size", JS_NewFloat64(context, doesExist ? (double)information->EndOfFile.QuadPart : 0));
  JS_SetPropertyStr(context, info, "modificationTime", JS_NewFloat64(context, doesExist ? (double)(information->LastWriteTime.QuadPart - FILETIME_UNIX_EPOCH) / 10000.0 : 0));
  return info;
}

static void job_settle(JSContext* context, Job* job) {
  bool isMissing = is_missing(job->status);
  if (job->kind == JOB_INFO && (job->status >= 0 || isMissing)) {
    xpo_promise_resolve(context, &job->promise, info_value(context, job));
  } else if (job->kind == JOB_DELETE && (job->status >= 0 || isMissing)) {
    xpo_promise_resolve(context, &job->promise, JS_NewBool(context, !isMissing));
  } else if (job->status >= 0) {
    xpo_promise_resolve(context, &job->promise, job->kind == JOB_READ ? JS_NewStringLen(context, job->data, job->length) : JS_NewUint32(context, job->length));
  } else {
    char message[96];
    snprintf(message, sizeof(message), "%s failed with NTSTATUS 0x%08X", jobNames[job->kind], (unsigned)job->status);
    const char* code = isMissing ? "ERR_FILE_NOT_FOUND" : job->status == STATUS_ACCESS_DENIED ? "ERR_FILE_ACCESS_DENIED" : "ERR_FILE_IO";
    xpo_promise_reject(context, &job->promise, code, message);
  }
  free(job->path);
  free(job->data);
  free(job);
}

void xpo_storage_install(JsRuntime* runtime) {
  RtlInitializeCriticalSection(&queueLock);
  KeInitializeEvent(&jobEvent, 1, 0);
  js_runtime_register_function(runtime, "__xpo", "storageRoot", js_root, 0);
  js_runtime_register_function(runtime, "__xpo", "storageSharedRoot", js_shared_root, 0);
  js_runtime_register_function(runtime, "__xpo", "storageRead", js_read, 1);
  js_runtime_register_function(runtime, "__xpo", "storageWrite", js_write, 2);
  js_runtime_register_function(runtime, "__xpo", "storageDelete", js_delete, 1);
  js_runtime_register_function(runtime, "__xpo", "storageInfo", js_info, 1);
}

void xpo_storage_frame(JsRuntime* runtime) {
  JSContext* context = js_runtime_context(runtime);
  for (Job* job = queue_take(&completedJobs); job; job = queue_take(&completedJobs)) job_settle(context, job);
}

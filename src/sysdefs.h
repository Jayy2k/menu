// src/sysdefs.h
// The ONLY place SDK headers and SDK prototypes appear.
// VERIFIED against OpenOrbis include/orbis/{Pad.h,VideoOut.h,libkernel.h},
// include/orbis/_types/{pad.h,kernel.h,pthread.h,video.h} - kernel.h and
// libkernel.h read IN FULL; GoldHEN/GoldHEN_Plugins_SDK
// include/{Detour.h,GoldHEN.h,Utilities.h,Common.h}.
// NOT COMPILED.
#pragma once

#include <stdint.h>
#include <stddef.h>

// ---------------------------------------------------------------------------
// GoldHEN Plugin SDK (PS4 / Orbis OS). Installed to
// $(TOOLCHAIN)/include/GoldHEN (VERIFIED install target).
//
// We include Detour.h and GoldHEN.h DIRECTLY, not Common.h or plugin_common.h:
//   - Common.h pulls Utilities.h, which redefines vm_prot_t / VM_PROT_* that
//     <orbis/_types/kernel.h> already defines.
//   - plugin_common.h #defines u8/u16/... as macros and declares Notify(),
//     which would collide with PrxNotify.
//   - plugin_common.h also #includes "git_ver.h", a GENERATED file.
// VERIFIED: attr_public is __attribute__((visibility("default"))) and lives in
// plugin_common.h, so we define PRX_PUBLIC below.
// ---------------------------------------------------------------------------
#if defined(PRX_GOLDHEN_FLAT_INCLUDE)
  #include "Detour.h"
  #include "GoldHEN.h"
#else
  #include <GoldHEN/Detour.h>
  #include <GoldHEN/GoldHEN.h>
#endif

// VERIFIED Detour API:
//   void  Detour_Construct(Detour*, DetourMode);
//   void* Detour_DetourFunction(Detour*, uint64_t FunctionPtr, void* HookPtr);
//   void  Detour_RestoreFunction(Detour*);
//   void  Detour_Destroy(Detour*);
//   DetourMode_x64 = 0, DetourMode_x32 = 1.
// The original is invoked through StubPtr (Detour_Stub macro). The return value
// of Detour_DetourFunction is undocumented; only StubPtr is authoritative.

#define PRX_PUBLIC __attribute__((visibility("default")))
#define PRX_HIDDEN __attribute__((weak)) __attribute__((visibility("hidden")))

// ---------------------------------------------------------------------------
// Pad. VERIFIED present.
// ---------------------------------------------------------------------------
#include <orbis/Pad.h>

// ---------------------------------------------------------------------------
// Kernel. VERIFIED present, read IN FULL. Provides, among others:
//   uint64_t sceKernelGetProcessTime(void);
//   uint64_t sceKernelGetProcessTimeCounter(void);
//   uint64_t sceKernelGetProcessTimeCounterFrequency(void);
//   int32_t  sceKernelQueryMemoryProtection(void*, void**, void**, int32_t*);
//   int32_t  sceKernelVirtualQuery(const void*, int32_t,
//                                  OrbisKernelVirtualQueryInfo*, size_t);
//   int32_t  sceKernelDlsym(int32_t, const char*, void**);
//   int32_t  sceKernelGetModuleList(OrbisKernelModule*, size_t, size_t*);
//   int32_t  sceKernelGetModuleInfo(OrbisKernelModule, OrbisKernelModuleInfo*);
//   int32_t  sceKernelGetModuleInfoFromAddr(void*, uint32_t,
//                                           OrbisKernelModuleInfoEx*);
//   int32_t  sceKernelGetAppInfo(pid_t, OrbisAppInfo*);
//   uint32_t sceKernelLoadStartModule(const char*, size_t, const void*,
//                                     uint32_t, void*, void*);
//   int32_t  sceKernelSendNotificationRequest(int32_t, OrbisNotificationRequest*,
//                                             size_t, int32_t);
//   int32_t  sceKernelUsleep(uint32_t);
//   int32_t  sceKernelGetCpuFrequency(void);
//   scePthreadAttrInit / AttrSetdetachstate / AttrSetstacksize /
//   scePthreadCreate / scePthreadRename  -- ALL declared here, NOT in a
//   separate pthread.h. Types OrbisPthread / OrbisPthreadAttr come from
//   <orbis/_types/pthread.h>, which this header includes.
//
// _types/kernel.h defines, VERIFIED-BY-PASTE:
//   OrbisNotificationRequest (3120) - first 11 fields are int32_t/enum
//   enum OrbisNotificationRequestType { NotificationRequest = 0, ... }
//   OrbisAppInfo  - TitleId[10] is at OFFSET 16 (AppId, mmap_flags,
//                   attributeExe, AppType precede it)
//   OrbisKernelModuleInfo (352), OrbisKernelModuleInfoEx (424),
//   OrbisKernelModuleInfoForUnwind (304, has an anonymous uint32_t; member)
//   OrbisKernelModuleSegmentInfo { void* address; uint32_t size; int32_t prot; }
//   OrbisKernelVirtualQueryInfo { void* start_addr; void* end_addr; off_t offset;
//                                 int32_t prot; int32_t mtype; 5 x unsigned:1;
//                                 char name[32]; }
//   OrbisKernelStat (120, anonymous bitfields), OrbisKernelSwVersion,
//   OrbisKernelUuid, OrbisKernelIovec, struct kevent, OrbisKernelEvent
//   vm_prot_t = unsigned char; VM_PROT_*; ORBIS_KERNEL_PROT_CPU_*/GPU_*
//   ORBIS_KERNEL_MAIN_DMEM_SIZE 0x180000000u
// ---------------------------------------------------------------------------
#include <orbis/libkernel.h>

// ---------------------------------------------------------------------------
// Video out. VERIFIED present.
//
// VideoOut.h includes <orbis/_types/video.h> (NOT _types/video_out.h, 404).
// That file was read IN FULL and defines:
//   #define ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB 0x80002200
//       ^ the ONLY pixel-format define. A8R8G8B8_SRGB, B8G8R8A8_SRGB and
//         A16R16G16B16_FLOAT do NOT exist in OpenOrbis.
//   enum OrbisVideoOutTilingMode { TILE = 0x0, LINEAR = 0x1 };  // ENUM
//   enum OrbisFlipType { ORBIS_VIDEO_OUT_FLIP_VSYNC = 1, _HSYNC = 2 };
//   enum OrbisFlipRate { ORBIS_VIDEO_OUT_FLIP_60HZ = 0, _30HZ = 1, _20HZ = 2 };
//   enum OrbisVideoOutAspectRatio { ORBIS_VIDEO_OUT_ASPECT_RATIO_16_9 = 0x0 };
//   #define ORBIS_VIDEO_USER_MAIN 0xFF
//   #define ORBIS_VIDEO_OUT_BUS_MAIN 0
//   typedef struct OrbisVideoOutBufferAttribute { format, tmode, aspect,
//       width, height, pixelPitch, reserved[2] };              // VERIFIED
//   typedef struct OrbisVideoOutFlipStatus { ... };             // 48 bytes
//   typedef struct OrbisVideoOutResolutionStatus { ... };       // 64 bytes
//
// Do NOT redefine the struct or the tiling names: the tiling names are enum
// constants, so a #define of the same name rewrites the enum declaration.
// ---------------------------------------------------------------------------
#include <orbis/VideoOut.h>

// ---------------------------------------------------------------------------
// OrbisNotificationRequest: ALREADY DEFINED by <orbis/libkernel.h>.
// VERIFIED-BY-PASTE of _types/kernel.h.
//
// NOTE the field types: the first eleven are int32_t (type is an
// enum OrbisNotificationRequestType), NOT uint32_t. Layout is identical.
// Assigning an int to `type` needs the enumerator or a cast - see notify.cpp.
// ---------------------------------------------------------------------------
#ifndef PRX_DEFINE_NOTIFICATION_REQUEST
#define PRX_DEFINE_NOTIFICATION_REQUEST 0
#endif

#if PRX_DEFINE_NOTIFICATION_REQUEST
struct OrbisNotificationRequest {
    int32_t  type;
    int32_t  reqId;
    int32_t  priority;
    int32_t  msgId;
    int32_t  targetId;
    int32_t  userId;
    int32_t  unk1;
    int32_t  unk2;
    int32_t  appId;
    int32_t  errorNum;
    int32_t  unk3;
    unsigned char useIconImageUri;
    char message[1024];
    char iconUri[1024];
    char unk[1024];
};
#endif

// Offsets VERIFIED (0x2C / 0x2D / 0x42D / 0x82D).
static_assert(sizeof(OrbisNotificationRequest) == 3120,
              "OrbisNotificationRequest must be 3120 bytes (0xC30)");
static_assert(offsetof(OrbisNotificationRequest, useIconImageUri) == 44,
              "useIconImageUri @0x2C");
static_assert(offsetof(OrbisNotificationRequest, message) == 45,
              "message @0x2D");
static_assert(offsetof(OrbisNotificationRequest, iconUri) == 1069,
              "iconUri @0x42D");
static_assert(offsetof(OrbisNotificationRequest, unk) == 2093,
              "unk @0x82D");

// VERIFIED microseconds (shadPS4 GetProcessTimeUS, MaxPS4 docs).
#define PRX_TIME_UNIT_US  1

// VERIFIED: 0x2001 is the libkernel module id. INFERRED: usable from a plugin.
// Fallback if dlsym fails: sceKernelLoadStartModule("libkernel.sprx", 0, 0, 0,
// 0, 0) returns a uint32_t module handle (VERIFIED signature).
#define PRX_LIBKERNEL_HANDLE 0x2001

// ---------------------------------------------------------------------------
// Pad masks: VERIFIED identical to enum OrbisPadButton in _types/pad.h.
// ---------------------------------------------------------------------------
#define PRX_PAD_L3       ORBIS_PAD_BUTTON_L3
#define PRX_PAD_R3       ORBIS_PAD_BUTTON_R3
#define PRX_PAD_OPTIONS  ORBIS_PAD_BUTTON_OPTIONS
#define PRX_PAD_UP       ORBIS_PAD_BUTTON_UP
#define PRX_PAD_RIGHT    ORBIS_PAD_BUTTON_RIGHT
#define PRX_PAD_DOWN     ORBIS_PAD_BUTTON_DOWN
#define PRX_PAD_LEFT     ORBIS_PAD_BUTTON_LEFT
#define PRX_PAD_L2       ORBIS_PAD_BUTTON_L2
#define PRX_PAD_R2       ORBIS_PAD_BUTTON_R2
#define PRX_PAD_L1       ORBIS_PAD_BUTTON_L1
#define PRX_PAD_R1       ORBIS_PAD_BUTTON_R1
#define PRX_PAD_TRIANGLE ORBIS_PAD_BUTTON_TRIANGLE
#define PRX_PAD_CIRCLE   ORBIS_PAD_BUTTON_CIRCLE
#define PRX_PAD_CROSS    ORBIS_PAD_BUTTON_CROSS
#define PRX_PAD_SQUARE   ORBIS_PAD_BUTTON_SQUARE
#define PRX_PAD_TOUCH    ORBIS_PAD_BUTTON_TOUCH_PAD

#define PRX_PAD_MAX_ENTRIES ORBIS_PAD_MAX_DATA_NUM   // VERIFIED 0x40

// Stick centre. UNVERIFIED (D6). One named constant.
#define PRX_STICK_CENTER  0x80u

// Detach state for scePthreadAttrSetdetachstate. VERIFIED ORBIS_PTHREAD_DETACHED
// = 0x1 in <orbis/_types/pthread.h>; spelled numerically so a naming difference
// in that header cannot break the build.
#define PRX_PTHREAD_CREATE_DETACHED 1

// NOTE: do NOT define vm_prot_t, VM_PROT_*, OrbisVideoOutBufferAttribute,
// ORBIS_VIDEO_OUT_TILING_MODE_*, or ORBIS_VIDEO_OUT_PIXEL_FORMAT_* -
// the toolchain headers define all of them.
// src/sysdefs.h
// The ONLY place SDK headers and SDK prototypes appear.
// Header names and struct layouts VERIFIED against:
//   OpenOrbis/OpenOrbis-PS4-Toolchain  include/orbis/{Pad.h,VideoOut.h,libkernel.h}
//                                      include/orbis/_types/{pad.h,kernel.h}
//   GoldHEN/GoldHEN_Plugins_SDK        include/{Detour.h,GoldHEN.h}
// NOT COMPILED.
#pragma once

#include <stdint.h>
#include <stddef.h>

// ---------------------------------------------------------------------------
// GoldHEN Plugin SDK.
// Default: headers installed to $(TOOLCHAIN)/include/GoldHEN (VERIFIED install
// target), so use the <GoldHEN/...> form.
// Define PRX_GOLDHEN_FLAT_INCLUDE to include them flat from a repo checkout.
// Do NOT include Common.h / plugin_common.h: they define u8/u32 and Notify.
// ---------------------------------------------------------------------------
#if defined(PRX_GOLDHEN_FLAT_INCLUDE)
  #include "Detour.h"
  #include "GoldHEN.h"
#else
  #include <GoldHEN/Detour.h>   // Detour, DetourMode_x64, Detour_Construct,
                                // Detour_DetourFunction, Detour_RestoreFunction,
                                // Detour_Destroy, Detour_Stub
  #include <GoldHEN/GoldHEN.h>  // sys_sdk_proc_info, struct proc_info (packed)
#endif

// VERIFIED: Detour_Construct returns void; Detour_DetourFunction returns void*.
// VERIFIED: Detour has StubPtr, TrampolinePtr, FunctionPtr, HookPtr, Mode.

// ---------------------------------------------------------------------------
// Pad. VERIFIED present: include/orbis/Pad.h + include/orbis/_types/pad.h
// ---------------------------------------------------------------------------
#include <orbis/Pad.h>

// ---------------------------------------------------------------------------
// Kernel. VERIFIED present: include/orbis/libkernel.h, which pulls in
// include/orbis/_types/kernel.h (OrbisKernelModuleInfo 352,
// OrbisKernelModuleInfoEx 424, OrbisKernelModuleSegmentInfo, VM_PROT_*,
// typedef uint32_t OrbisKernelModule).
// ---------------------------------------------------------------------------
#include <orbis/libkernel.h>

// ---------------------------------------------------------------------------
// Video out. VERIFIED present: include/orbis/VideoOut.h
// It declares sceVideoOutRegisterBuffers / sceVideoOutSubmitFlip, but its own
// comment says the buffer attribute "need[s] to port" - so the struct below is
// still required. VERIFIED absent from the toolchain.
// ---------------------------------------------------------------------------
#include <orbis/VideoOut.h>

struct OrbisVideoOutBufferAttribute {
    int32_t  format;
    int32_t  tmode;
    int32_t  aspect;
    uint32_t width;
    uint32_t height;
    uint32_t pixelPitch;
    uint64_t reserved[2];
};
// Field ORDER is INFERRED from D7. Field COUNT (6 + 2 reserved) is consistent
// with sceVideoOutSetBufferAttribute(void*, 6 x uint32_t) - VERIFIED signature.

// ---------------------------------------------------------------------------
// Notification request.
// Location in the toolchain is UNVERIFIED (libkernel.h was truncated mid-file
// during the fetch). If the build reports "redefinition of
// OrbisNotificationRequest", set PRX_DEFINE_NOTIFICATION_REQUEST to 0.
// ---------------------------------------------------------------------------
#ifndef PRX_DEFINE_NOTIFICATION_REQUEST
#define PRX_DEFINE_NOTIFICATION_REQUEST 1
#endif

#if PRX_DEFINE_NOTIFICATION_REQUEST
struct OrbisNotificationRequest {
    uint32_t type;
    uint32_t reqId;
    uint32_t priority;
    uint32_t msgId;
    int32_t  targetId;
    uint32_t userId;
    uint32_t unk1;
    uint32_t unk2;
    uint32_t appId;
    uint32_t errorNum;
    uint32_t unk3;
    unsigned char useIconImageUri;
    char message[1024];
    char iconUri[1024];
    char unk[1024];
};
static_assert(sizeof(OrbisNotificationRequest) == 3120,
              "OrbisNotificationRequest must be 3120 bytes (D4)");
#endif

#define ORBIS_NOTIFICATION_TYPE_REQUEST 0

// sceKernelSendNotificationRequest / sceKernelGetProcessTime come from
// <orbis/libkernel.h>. If either is undeclared, add the raw prototype here -
// they are listed in D5 verbatim.

// ---------------------------------------------------------------------------
// Pad masks: VERIFIED identical to enum OrbisPadButton in _types/pad.h.
// Aliased so no call site depends on the enum spelling.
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

// Max entries scePadRead may return (VERIFIED: ORBIS_PAD_MAX_DATA_NUM 0x40).
#define PRX_PAD_MAX_ENTRIES ORBIS_PAD_MAX_DATA_NUM

// Stick centre. Still UNVERIFIED (D6). One named constant.
#define PRX_STICK_CENTER  0x80u

// sceKernelGetProcessTime unit. UNVERIFIED. One place.
#define PRX_TIME_UNIT_US  1
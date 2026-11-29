#include <stddef.h>
#include <stdint.h>

#include <orbis/libkernel.h>

static_assert(sizeof(OrbisNotificationRequest) == 0xc30, "PS4 notification ABI");
static_assert(offsetof(OrbisNotificationRequest, message) == 0x2d,
              "PS4 notification message offset");

extern "C" int PrxLoadTestStart(size_t, const void*, void*)
{
    // Initialized writable data avoids requiring a C runtime to zero the buffer.
    static OrbisNotificationRequest request{
        OrbisNotificationRequestType::NotificationRequest,
        0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0,
        "PRX loaded", "", ""
    };

    // Preserve the notification result for a host that captures module status.
    return sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
}

// Virtual Xbox 360 pad driven by OpenXR controller actions.

#include "xr/ViGEmGamepad.h"

#include <windows.h>

#include <ViGEm/Client.h>
#include <ViGEm/Common.h>

#include <cmath>

#include "common/Log.h"

namespace tsv::input {
namespace {

PVIGEM_CLIENT g_client = nullptr;
PVIGEM_TARGET g_pad = nullptr;

short Axis(float value) {
    if (value > 1.0f) value = 1.0f;
    if (value < -1.0f) value = -1.0f;
    return static_cast<short>(value * 32767.0f);
}

BYTE Trigger(float value) {
    if (value < 0.0f) value = 0.0f;
    if (value > 1.0f) value = 1.0f;
    return static_cast<BYTE>(value * 255.0f);
}

}  // namespace

bool Start() {
    if (g_client) {
        return true;
    }
    g_client = vigem_alloc();
    if (!g_client) {
        Log("input: vigem_alloc failed");
        return false;
    }
    const VIGEM_ERROR connect = vigem_connect(g_client);
    if (!VIGEM_SUCCESS(connect)) {
        Log("input: vigem_connect failed (0x%08X); is ViGEmBus installed?",
            static_cast<unsigned>(connect));
        vigem_free(g_client);
        g_client = nullptr;
        return false;
    }
    g_pad = vigem_target_x360_alloc();
    if (!g_pad) {
        Log("input: vigem_target_x360_alloc failed");
        vigem_disconnect(g_client);
        vigem_free(g_client);
        g_client = nullptr;
        return false;
    }
    const VIGEM_ERROR added = vigem_target_add(g_client, g_pad);
    if (!VIGEM_SUCCESS(added)) {
        Log("input: vigem_target_add failed (0x%08X)", static_cast<unsigned>(added));
        vigem_target_free(g_pad);
        g_pad = nullptr;
        vigem_disconnect(g_client);
        vigem_free(g_client);
        g_client = nullptr;
        return false;
    }
    Log("input: virtual Xbox 360 pad connected");
    return true;
}

void Stop() {
    if (g_client && g_pad) {
        vigem_target_remove(g_client, g_pad);
        vigem_target_free(g_pad);
        g_pad = nullptr;
    }
    if (g_client) {
        vigem_disconnect(g_client);
        vigem_free(g_client);
        g_client = nullptr;
    }
}

void Update(const GamepadState& state) {
    if (!g_client || !g_pad) {
        return;
    }
    static GamepadState previous{};
    if (state.a && !previous.a) Log("input: A pressed");
    if (state.b && !previous.b) Log("input: B pressed");
    if (state.x && !previous.x) Log("input: X pressed");
    if (state.y && !previous.y) Log("input: Y pressed");
    if (state.start && !previous.start) Log("input: START pressed");
    previous = state;
    XUSB_REPORT report{};
    if (state.a) report.wButtons |= XUSB_GAMEPAD_A;
    if (state.b) report.wButtons |= XUSB_GAMEPAD_B;
    if (state.x) report.wButtons |= XUSB_GAMEPAD_X;
    if (state.y) report.wButtons |= XUSB_GAMEPAD_Y;
    if (state.start) report.wButtons |= XUSB_GAMEPAD_START;
    if (state.back) report.wButtons |= XUSB_GAMEPAD_BACK;
    if (state.leftShoulder) report.wButtons |= XUSB_GAMEPAD_LEFT_SHOULDER;
    if (state.rightShoulder) report.wButtons |= XUSB_GAMEPAD_RIGHT_SHOULDER;
    report.bLeftTrigger = Trigger(state.leftTrigger);
    report.bRightTrigger = Trigger(state.rightTrigger);
    report.sThumbLX = Axis(state.leftStickX);
    report.sThumbLY = Axis(state.leftStickY);
    report.sThumbRX = Axis(state.rightStickX);
    report.sThumbRY = Axis(state.rightStickY);
    const VIGEM_ERROR error = vigem_target_x360_update(g_client, g_pad, report);
    static bool warned = false;
    if (!VIGEM_SUCCESS(error) && !warned) {
        warned = true;
        Log("input: vigem update failed (0x%08X)", static_cast<unsigned>(error));
    }
}

}  // namespace tsv::input

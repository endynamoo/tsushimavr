#include "launcher/PreGameCalibration.h"

#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <d3d11.h>
#include <dxgi1_4.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "game/AutoCalibrate.h"
#include "game/CalibrationPrompt.h"
#include "game/CalibrationWrite.h"
#include "render/CalibrationPromptImage.h"

namespace tsv::pregame {
namespace {

struct Context {
    std::wstring dir;
    FILE* log = nullptr;
    prompt::StepEnd end = prompt::StepEnd::GaveUp;
};

void Line(Context& c, const char* format, ...) {
    if (!c.log) {
        return;
    }
    SYSTEMTIME t{};
    GetLocalTime(&t);
    std::fprintf(c.log, "%02u:%02u:%02u.%03u ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    std::vfprintf(c.log, format, args);
    va_end(args);
    std::fputc('\n', c.log);
    std::fflush(c.log);
}

bool Ok(Context& c, XrResult result, const char* what) {
    if (XR_SUCCEEDED(result)) {
        return true;
    }
    Line(c, "pregame: %s failed (%d)", what, static_cast<int>(result));
    return false;
}

// hand_offset.txt's first number (grip to wrist, cm), as the mod reads it; 2 without one.
float PalmLength(const std::wstring& dir) {
    std::ifstream file(dir + L"hand_offset.txt");
    float a = 0.0f, b = 0.0f;
    if (file >> a >> b && std::fabs(a) <= 30.0f && std::fabs(b) <= 30.0f) {
        return a;
    }
    return 2.0f;
}

// Everything OpenXR and D3D11 of one run, torn down in reverse by the destructor.
struct Xr {
    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId system = XR_NULL_SYSTEM_ID;
    XrSession session = XR_NULL_HANDLE;
    XrSpace local = XR_NULL_HANDLE;
    XrSpace view = XR_NULL_HANDLE;
    XrSpace stage = XR_NULL_HANDLE;
    XrSpace hand[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
    XrActionSet set = XR_NULL_HANDLE;
    XrAction pose = XR_NULL_HANDLE, grip = XR_NULL_HANDLE, b = XR_NULL_HANDLE,
             haptic = XR_NULL_HANDLE;
    XrPath handPath[2] = {XR_NULL_PATH, XR_NULL_PATH};
    XrSwapchain swapchain = XR_NULL_HANDLE;
    std::vector<XrSwapchainImageD3D11KHR> images;
    bool bgra = false;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;

    ~Xr() {
        if (swapchain) xrDestroySwapchain(swapchain);
        for (XrSpace s : {hand[0], hand[1], stage, view, local}) {
            if (s) xrDestroySpace(s);
        }
        if (set) xrDestroyActionSet(set);
        if (session) xrDestroySession(session);
        if (instance) xrDestroyInstance(instance);
        if (context) context->Release();
        if (device) device->Release();
    }
};

XrPath Path(Xr& xr, const char* text) {
    XrPath path = XR_NULL_PATH;
    xrStringToPath(xr.instance, text, &path);
    return path;
}

bool CreateInstance(Context& c, Xr& xr) {
    uint32_t count = 0;
    if (!Ok(c, xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr),
            "listing the runtime's extensions (no OpenXR runtime?)")) {
        return false;
    }
    std::vector<XrExtensionProperties> extensions(count, {XR_TYPE_EXTENSION_PROPERTIES});
    xrEnumerateInstanceExtensionProperties(nullptr, count, &count, extensions.data());
    bool d3d11 = false;
    for (const XrExtensionProperties& e : extensions) {
        d3d11 = d3d11 || std::strcmp(e.extensionName, XR_KHR_D3D11_ENABLE_EXTENSION_NAME) == 0;
    }
    if (!d3d11) {
        Line(c, "pregame: the runtime has no %s", XR_KHR_D3D11_ENABLE_EXTENSION_NAME);
        return false;
    }
    const char* enabled[] = {XR_KHR_D3D11_ENABLE_EXTENSION_NAME};
    XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
    info.enabledExtensionCount = 1;
    info.enabledExtensionNames = enabled;
    std::snprintf(info.applicationInfo.applicationName, XR_MAX_APPLICATION_NAME_SIZE,
                  "TsushimaVR calibration");
    info.applicationInfo.applicationVersion = 1;
    std::snprintf(info.applicationInfo.engineName, XR_MAX_ENGINE_NAME_SIZE, "TsushimaVR");
    info.applicationInfo.engineVersion = 1;
    info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    if (!Ok(c, xrCreateInstance(&info, &xr.instance), "xrCreateInstance")) {
        return false;
    }
    XrSystemGetInfo system{XR_TYPE_SYSTEM_GET_INFO};
    system.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    return Ok(c, xrGetSystem(xr.instance, &system, &xr.system), "xrGetSystem (no headset?)");
}

bool CreateDevice(Context& c, Xr& xr) {
    PFN_xrGetD3D11GraphicsRequirementsKHR requirements = nullptr;
    if (!Ok(c, xrGetInstanceProcAddr(xr.instance, "xrGetD3D11GraphicsRequirementsKHR",
                                     reinterpret_cast<PFN_xrVoidFunction*>(&requirements)),
            "xrGetD3D11GraphicsRequirementsKHR")) {
        return false;
    }
    XrGraphicsRequirementsD3D11KHR need{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
    if (!Ok(c, requirements(xr.instance, xr.system, &need), "the D3D11 requirements")) {
        return false;
    }
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        Line(c, "pregame: no DXGI factory");
        return false;
    }
    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);
        if (std::memcmp(&desc.AdapterLuid, &need.adapterLuid, sizeof(LUID)) == 0) {
            break;
        }
        adapter->Release();
        adapter = nullptr;
    }
    factory->Release();
    if (!adapter) {
        Line(c, "pregame: the headset's adapter was not found");
        return false;
    }
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0,
                                        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    const HRESULT hr = D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, levels,
                                         4, D3D11_SDK_VERSION, &xr.device, nullptr, &xr.context);
    adapter->Release();
    if (FAILED(hr)) {
        Line(c, "pregame: D3D11CreateDevice failed (0x%08X)", static_cast<unsigned>(hr));
        return false;
    }
    return true;
}

bool CreateSession(Context& c, Xr& xr) {
    XrGraphicsBindingD3D11KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
    binding.device = xr.device;
    XrSessionCreateInfo info{XR_TYPE_SESSION_CREATE_INFO};
    info.next = &binding;
    info.systemId = xr.system;
    if (!Ok(c, xrCreateSession(xr.instance, &info, &xr.session), "xrCreateSession")) {
        return false;
    }
    XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    space.poseInReferenceSpace = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    if (!Ok(c, xrCreateReferenceSpace(xr.session, &space, &xr.local), "the LOCAL space")) {
        return false;
    }
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    if (!Ok(c, xrCreateReferenceSpace(xr.session, &space, &xr.view), "the VIEW space")) {
        return false;
    }
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
    if (XR_FAILED(xrCreateReferenceSpace(xr.session, &space, &xr.stage))) {
        xr.stage = XR_NULL_HANDLE;
        Line(c, "pregame: no STAGE space: the eye height is not measured");
    }

    // The controllers: the grip poses, the grips, B, and the buzz.
    XrActionSetCreateInfo setInfo{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::snprintf(setInfo.actionSetName, XR_MAX_ACTION_SET_NAME_SIZE, "calibration");
    std::snprintf(setInfo.localizedActionSetName, XR_MAX_LOCALIZED_ACTION_SET_NAME_SIZE,
                  "Calibration");
    if (!Ok(c, xrCreateActionSet(xr.instance, &setInfo, &xr.set), "xrCreateActionSet")) {
        return false;
    }
    xr.handPath[0] = Path(xr, "/user/hand/left");
    xr.handPath[1] = Path(xr, "/user/hand/right");
    const auto action = [&](XrActionType type, const char* name, XrAction* out) {
        XrActionCreateInfo a{XR_TYPE_ACTION_CREATE_INFO};
        a.actionType = type;
        std::snprintf(a.actionName, XR_MAX_ACTION_NAME_SIZE, "%s", name);
        std::snprintf(a.localizedActionName, XR_MAX_LOCALIZED_ACTION_NAME_SIZE, "%s", name);
        a.countSubactionPaths = 2;
        a.subactionPaths = xr.handPath;
        return Ok(c, xrCreateAction(xr.set, &a, out), name);
    };
    if (!action(XR_ACTION_TYPE_POSE_INPUT, "hand", &xr.pose) ||
        !action(XR_ACTION_TYPE_FLOAT_INPUT, "grip", &xr.grip) ||
        !action(XR_ACTION_TYPE_BOOLEAN_INPUT, "skip", &xr.b) ||
        !action(XR_ACTION_TYPE_VIBRATION_OUTPUT, "buzz", &xr.haptic)) {
        return false;
    }
    // As the mod: Oculus Touch (other controllers through the runtime's own mapping), and the
    // Index controller, which has the same B and squeeze.
    for (const char* profile : {"/interaction_profiles/oculus/touch_controller",
                                "/interaction_profiles/valve/index_controller"}) {
        const XrActionSuggestedBinding bindings[] = {
            {xr.pose, Path(xr, "/user/hand/left/input/grip/pose")},
            {xr.pose, Path(xr, "/user/hand/right/input/grip/pose")},
            {xr.grip, Path(xr, "/user/hand/left/input/squeeze/value")},
            {xr.grip, Path(xr, "/user/hand/right/input/squeeze/value")},
            {xr.b, Path(xr, "/user/hand/right/input/b/click")},
            {xr.haptic, Path(xr, "/user/hand/left/output/haptic")},
            {xr.haptic, Path(xr, "/user/hand/right/output/haptic")},
        };
        XrInteractionProfileSuggestedBinding suggested{
            XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggested.interactionProfile = Path(xr, profile);
        suggested.suggestedBindings = bindings;
        suggested.countSuggestedBindings = static_cast<uint32_t>(std::size(bindings));
        if (XR_FAILED(xrSuggestInteractionProfileBindings(xr.instance, &suggested))) {
            Line(c, "pregame: no bindings for %s", profile);
        }
    }
    XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach.countActionSets = 1;
    attach.actionSets = &xr.set;
    if (!Ok(c, xrAttachSessionActionSets(xr.session, &attach), "xrAttachSessionActionSets")) {
        return false;
    }
    for (int i = 0; i < 2; ++i) {
        XrActionSpaceCreateInfo a{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        a.action = xr.pose;
        a.subactionPath = xr.handPath[i];
        a.poseInActionSpace = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
        if (!Ok(c, xrCreateActionSpace(xr.session, &a, &xr.hand[i]), "a hand's space")) {
            return false;
        }
    }

    // The panel's image: 512 x 256, written from the CPU each frame it changes.
    uint32_t count = 0;
    xrEnumerateSwapchainFormats(xr.session, 0, &count, nullptr);
    std::vector<int64_t> formats(count);
    xrEnumerateSwapchainFormats(xr.session, count, &count, formats.data());
    int64_t format = 0;
    for (const int64_t want : {static_cast<int64_t>(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB),
                               static_cast<int64_t>(DXGI_FORMAT_B8G8R8A8_UNORM_SRGB),
                               static_cast<int64_t>(DXGI_FORMAT_R8G8B8A8_UNORM),
                               static_cast<int64_t>(DXGI_FORMAT_B8G8R8A8_UNORM)}) {
        for (const int64_t have : formats) {
            if (!format && have == want) format = want;
        }
    }
    if (!format) {
        Line(c, "pregame: no 8-bit RGBA swapchain format");
        return false;
    }
    xr.bgra = format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || format == DXGI_FORMAT_B8G8R8A8_UNORM;
    XrSwapchainCreateInfo chain{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    chain.usageFlags = XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT |
                       XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    chain.format = format;
    chain.sampleCount = 1;
    chain.width = 512;
    chain.height = 256;
    chain.faceCount = 1;
    chain.arraySize = 1;
    chain.mipCount = 1;
    if (!Ok(c, xrCreateSwapchain(xr.session, &chain, &xr.swapchain), "xrCreateSwapchain")) {
        return false;
    }
    xrEnumerateSwapchainImages(xr.swapchain, 0, &count, nullptr);
    xr.images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
    return Ok(c, xrEnumerateSwapchainImages(
                     xr.swapchain, count, &count,
                     reinterpret_cast<XrSwapchainImageBaseHeader*>(xr.images.data())),
              "the swapchain's images");
}

void Buzz(Xr& xr, float strength, int64_t nanoseconds) {
    for (int i = 0; i < 2; ++i) {
        XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};
        info.action = xr.haptic;
        info.subactionPath = xr.handPath[i];
        XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
        vibration.amplitude = strength;
        vibration.duration = nanoseconds;
        vibration.frequency = XR_FREQUENCY_UNSPECIFIED;
        xrApplyHapticFeedback(xr.session, &info,
                              reinterpret_cast<const XrHapticBaseHeader*>(&vibration));
    }
}

bool Located(const XrSpaceLocation& l) {
    return (l.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
           (l.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
}

// One sample of the player at `time`, as the mod's Take(). `bPressed`: B is down now.
autocal::Sample Take(Xr& xr, XrTime time, bool focused, bool* bPressed) {
    autocal::Sample s;
    *bPressed = false;
    XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
    if (XR_SUCCEEDED(xrLocateSpace(xr.view, xr.local, time, &head)) && Located(head)) {
        s.headValid = true;
        s.head[0] = head.pose.position.x;
        s.head[1] = head.pose.position.y;
        s.head[2] = head.pose.position.z;
        s.headQ[0] = head.pose.orientation.x;
        s.headQ[1] = head.pose.orientation.y;
        s.headQ[2] = head.pose.orientation.z;
        s.headQ[3] = head.pose.orientation.w;
    }
    if (focused) {
        const XrActiveActionSet active{xr.set, XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
        sync.countActiveActionSets = 1;
        sync.activeActionSets = &active;
        if (XR_SUCCEEDED(xrSyncActions(xr.session, &sync))) {
            for (int i = 0; i < 2; ++i) {
                XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
                get.action = xr.grip;
                get.subactionPath = xr.handPath[i];
                XrActionStateFloat grip{XR_TYPE_ACTION_STATE_FLOAT};
                s.gripHeld[i] = XR_SUCCEEDED(xrGetActionStateFloat(xr.session, &get, &grip)) &&
                                grip.isActive && grip.currentState > 0.5f;
            }
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
            get.action = xr.b;
            get.subactionPath = xr.handPath[1];
            XrActionStateBoolean b{XR_TYPE_ACTION_STATE_BOOLEAN};
            *bPressed = XR_SUCCEEDED(xrGetActionStateBoolean(xr.session, &get, &b)) &&
                        b.isActive && b.currentState;
        }
        for (int i = 0; i < 2; ++i) {
            XrSpaceLocation hand{XR_TYPE_SPACE_LOCATION};
            if (XR_SUCCEEDED(xrLocateSpace(xr.hand[i], xr.local, time, &hand)) &&
                (hand.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
                s.handValid[i] = true;
                s.hand[i][0] = hand.pose.position.x;
                s.hand[i][1] = hand.pose.position.y;
                s.hand[i][2] = hand.pose.position.z;
            }
        }
    }
    // The eye distance, from the two views.
    XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
    locate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    locate.displayTime = time;
    locate.space = xr.local;
    XrViewState state{XR_TYPE_VIEW_STATE};
    XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    uint32_t count = 0;
    if (XR_SUCCEEDED(xrLocateViews(xr.session, &locate, &state, 2, &count, views)) &&
        count == 2 && (state.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT)) {
        const float d[3] = {views[1].pose.position.x - views[0].pose.position.x,
                            views[1].pose.position.y - views[0].pose.position.y,
                            views[1].pose.position.z - views[0].pose.position.z};
        const float half = 0.5f * std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        s.halfIpdM = half > 0.02f && half < 0.05f ? half : 0.0f;
    }
    if (xr.stage) {
        XrSpaceLocation floor{XR_TYPE_SPACE_LOCATION};
        if (XR_SUCCEEDED(xrLocateSpace(xr.local, xr.stage, time, &floor)) &&
            (floor.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
            s.floorM = floor.pose.position.y;
        }
    }
    return s;
}

// Draws the panel into the swapchain's next image.
bool Paint(Xr& xr, const std::vector<unsigned char>& mask, const prompt::View& view,
           std::vector<unsigned char>& pixels) {
    prompt::ShadePanel(mask.data(), view.done, view.progress, view.alpha, xr.bgra,
                       pixels.data());
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (XR_FAILED(xrAcquireSwapchainImage(xr.swapchain, &acquire, &index))) {
        return false;
    }
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = 100000000;  // 100 ms
    if (XR_FAILED(xrWaitSwapchainImage(xr.swapchain, &wait))) {
        return false;
    }
    xr.context->UpdateSubresource(xr.images[index].texture, 0, nullptr, pixels.data(), 512 * 4,
                                  0);
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    return XR_SUCCEEDED(xrReleaseSwapchainImage(xr.swapchain, &release));
}

void Run(Context& c) {
    Xr xr;
    if (!CreateInstance(c, xr) || !CreateDevice(c, xr) || !CreateSession(c, xr)) {
        return;  // GaveUp: the game starts, and the mod asks in the game
    }
    std::vector<unsigned char> mask(static_cast<size_t>(promptimage::kWidth) * promptimage::kHeight);
    std::vector<unsigned char> pixels(512 * 256 * 4);
    if (!promptimage::Decode(mask.data())) {
        Line(c, "pregame: the panel's image did not decode");
        return;
    }
    const float palm = PalmLength(c.dir);
    const autocal::JinBody jin = autocal::DefaultJin(palm);
    autocal::Session hold;
    prompt::Prompt shown;
    prompt::BeforeGameStep step;
    prompt::Panel panel;
    shown.Request();
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    bool running = false;    // between xrBeginSession and xrEndSession
    bool exiting = false;    // xrRequestExitSession was called
    bool lastB = true;       // a B already down at the start is not a press
    LARGE_INTEGER frequency{}, last{}, began{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&last);
    began = last;
    const auto seconds = [&](const LARGE_INTEGER& from) {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        return static_cast<float>(static_cast<double>(now.QuadPart - from.QuadPart) /
                                  static_cast<double>(frequency.QuadPart));
    };
    LARGE_INTEGER exitAsked{};
    for (;;) {
        // The runtime's events: the session's states.
        XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(xr.instance, &event) == XR_SUCCESS) {
            if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                state = reinterpret_cast<XrEventDataSessionStateChanged*>(&event)->state;
                Line(c, "pregame: session state %d", static_cast<int>(state));
                if (state == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};
                    begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    running = Ok(c, xrBeginSession(xr.session, &begin), "xrBeginSession");
                    if (!running) return;
                } else if (state == XR_SESSION_STATE_STOPPING) {
                    xrEndSession(xr.session);
                    running = false;
                    if (exiting) return;  // ended cleanly
                } else if (state == XR_SESSION_STATE_EXITING ||
                           state == XR_SESSION_STATE_LOSS_PENDING) {
                    return;
                }
            } else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
                return;
            }
            event = {XR_TYPE_EVENT_DATA_BUFFER};
        }
        if (exiting && seconds(exitAsked) > 3.0f) {
            Line(c, "pregame: the runtime did not stop the session in 3 s: torn down");
            return;
        }
        if (!running) {
            if (!exiting && seconds(began) > 15.0f) {
                Line(c, "pregame: the session never became ready in 15 s");
                return;
            }
            Sleep(10);
            continue;
        }
        XrFrameWaitInfo waitInfo{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState frame{XR_TYPE_FRAME_STATE};
        if (!Ok(c, xrWaitFrame(xr.session, &waitInfo, &frame), "xrWaitFrame")) return;
        XrFrameBeginInfo beginInfo{XR_TYPE_FRAME_BEGIN_INFO};
        if (!Ok(c, xrBeginFrame(xr.session, &beginInfo), "xrBeginFrame")) return;
        const float dt = seconds(last);
        QueryPerformanceCounter(&last);

        prompt::View view;
        if (!exiting) {
            const bool focused = state == XR_SESSION_STATE_FOCUSED;
            bool b = false;
            const autocal::Sample sample = Take(xr, frame.predictedDisplayTime, focused, &b);
            const bool asked = shown.Active();
            const autocal::Event held = hold.Update(sample, dt, asked, false, nullptr);
            switch (held) {
                case autocal::Event::Started:
                    Buzz(xr, 0.3f, 40000000);
                    Line(c, "calibrate: holding the T-pose");
                    break;
                case autocal::Event::Second:
                    Buzz(xr, 0.3f, 20000000);
                    break;
                case autocal::Event::Broken:
                    Line(c, "calibrate: let go before the end (%s)",
                         autocal::WhyName(hold.LastWhy()));
                    break;
                case autocal::Event::Finished: {
                    const autocal::Outcome o =
                        autocal::Derive(hold.Result(), jin, false, autocal::Chase());
                    autocal::WriteCalibration(c.dir, o, jin,
                                              [&](const char* line) { Line(c, "%s", line); });
                    Buzz(xr, 1.0f, 300000000);
                    break;
                }
                default:
                    break;
            }
            prompt::Input in;
            in.dt = dt;
            in.inPlay = focused;
            in.skip = b && !lastB;
            lastB = b;
            in.holding = hold.Holding();
            in.progress = hold.Held() / autocal::kHoldAskedS;
            in.finished = held == autocal::Event::Finished && asked;
            const prompt::Event e = shown.Update(in);
            if (e == prompt::Event::Show) {
                if (sample.headValid) {
                    panel = prompt::Place(sample.head, sample.headQ);
                }
                Buzz(xr, 0.5f, 120000000);
            }
            if (e != prompt::Event::None) {
                Line(c, "calibrate: prompt %s", prompt::EventName(e));
            }
            view = shown.view();
            const prompt::StepEnd end = step.Update(dt, shown.phase(), e);
            if (end != prompt::StepEnd::Running) {
                c.end = end;
                Line(c, "pregame: %s after %.1f s",
                     end == prompt::StepEnd::Answered ? "answered" : "gave up", step.Time());
                exiting = true;
                QueryPerformanceCounter(&exitAsked);
                xrRequestExitSession(xr.session);
            }
        }

        XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const XrCompositionLayerBaseHeader* layers[1] = {
            reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad)};
        uint32_t layerCount = 0;
        if (frame.shouldRender && view.visible && view.alpha > 0.0f &&
            Paint(xr, mask, view, pixels)) {
            const float yaw = prompt::QuadYaw(panel);
            quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            quad.space = xr.local;
            quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            quad.subImage.swapchain = xr.swapchain;
            quad.subImage.imageRect = {{0, 0}, {512, 256}};
            quad.pose.orientation = {0.0f, std::sin(0.5f * yaw), 0.0f, std::cos(0.5f * yaw)};
            quad.pose.position = {panel.centre[0], panel.centre[1], panel.centre[2]};
            quad.size = {prompt::kWidth, prompt::kHeight};
            layerCount = 1;
        }
        XrFrameEndInfo endInfo{XR_TYPE_FRAME_END_INFO};
        endInfo.displayTime = frame.predictedDisplayTime;
        endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        endInfo.layerCount = layerCount;
        endInfo.layers = layers;
        if (!Ok(c, xrEndFrame(xr.session, &endInfo), "xrEndFrame")) return;
    }
}

DWORD WINAPI Thread(void* parameter) {
    __try {
        Run(*static_cast<Context*>(parameter));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static_cast<Context*>(parameter)->end = prompt::StepEnd::GaveUp;
    }
    return 0;
}

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

}  // namespace

void BeforeGame(HWND owner, const std::wstring& gameDir, const std::wstring& runtimeJson,
                bool flat, bool safeMode) {
    const bool promptOff = Exists(gameDir + L"no_calibration_prompt.txt");
    DeleteFileW((gameDir + prompt::kMarkerFile).c_str());  // never one from an older start
    if (gameDir.empty() || !prompt::BeforeGame(flat, safeMode, promptOff)) {
        return;
    }
    Context c;
    c.dir = gameDir;
    if (_wfopen_s(&c.log, (gameDir + L"tsushimavr_pregame.log").c_str(), L"w") != 0) {
        c.log = nullptr;
    }
    Line(c, "pregame: calibration before the game (runtime %ls)",
         runtimeJson.empty() ? L"Windows' active one" : runtimeJson.c_str());
    // The runtime the launcher picked, for this process only, put back afterwards.
    wchar_t previous[1024] = {};
    const DWORD had = GetEnvironmentVariableW(L"XR_RUNTIME_JSON", previous, 1024);
    if (!runtimeJson.empty()) {
        SetEnvironmentVariableW(L"XR_RUNTIME_JSON", runtimeJson.c_str());
    }
    wchar_t title[256] = {};
    GetWindowTextW(owner, title, 256);
    SetWindowTextW(owner, L"TsushimaVR: in the headset, stand in a T (B skips)");
    EnableWindow(owner, FALSE);
    HANDLE thread = CreateThread(nullptr, 0, Thread, &c, 0, nullptr);
    if (thread) {
        // Keep the window painted while the headset has the player.
        while (MsgWaitForMultipleObjects(1, &thread, FALSE, INFINITE, QS_ALLINPUT) ==
               WAIT_OBJECT_0 + 1) {
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        CloseHandle(thread);
    } else {
        Line(c, "pregame: no thread");
    }
    EnableWindow(owner, TRUE);
    SetWindowTextW(owner, title);
    if (!runtimeJson.empty()) {
        SetEnvironmentVariableW(L"XR_RUNTIME_JSON",
                                had > 0 && had < 1024 ? previous : nullptr);
    }
    if (c.end == prompt::StepEnd::Answered) {
        std::ofstream marker(gameDir + prompt::kMarkerFile, std::ios::trunc);
        marker << "done or skipped before the game\n";
        Line(c, "pregame: the game starts; no prompt in it (%ls)", prompt::kMarkerFile);
    } else {
        Line(c, "pregame: the game starts; the mod asks in the game");
    }
    // A moment for the runtime to let go of this process's session before the game's.
    Sleep(500);
    if (c.log) {
        std::fclose(c.log);
    }
}

}  // namespace tsv::pregame

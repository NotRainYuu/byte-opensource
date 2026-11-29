#pragma once

#include <Windows.h>
#include <d3d11.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <TextEditor.h>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <atomic>
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include <Roblox/Update/Offsets.hpp>
#include <Roblox/Hyperion/TaskScheduler/TaskScheduler.hpp>
#include <Roblox/Shared/Shared.hpp>
#include <Roblox/Environment/Libraries/Drawing.hpp>
#include <Roblox/Renderer/graphics.hpp>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace RenderHook
{
    static TextEditor Editor;

    inline ID3D11Device* d3d11_device = nullptr;
    inline ID3D11DeviceContext* d3d11_device_context = nullptr;
    inline IDXGISwapChain* d3d11_swap_chain = nullptr;
    inline ID3D11RenderTargetView* m_RenderTargetView = nullptr;
    inline HWND                    WindowHandle = nullptr;

    using PresentFn = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT);
    using ResizeBuffersFn = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);

    inline PresentFn       OriginalPresent = nullptr;
    inline ResizeBuffersFn OriginalResizeBuffers = nullptr;
    inline WNDPROC         OriginalWndProc = nullptr;

    inline uintptr_t* g_originalVTable = nullptr;
    inline uintptr_t* g_shadowVTable = nullptr;

    inline bool  imguiinitialized = false;
    inline bool  renderinterface = false;
    inline float g_dpiScale = 1.0f;
    inline ImGuiID g_dockspaceId = 0;
    inline const char* g_selectedMenuTab = "Editor";
    inline bool g_menuWasVisible = false;

    inline std::chrono::steady_clock::time_point g_injectTime = std::chrono::steady_clock::now();

    inline std::chrono::steady_clock::time_point g_nextLuaBeat{};
    static constexpr int kBeatSeconds = 1;

    // ------------------------------------------------------------------
    // Input gate — the only blocking mechanism for the native game side.
    // ------------------------------------------------------------------
    static const char* k_WantBlockedLine = "local WANT_BLOCKED = true\n";
    static const char* k_WantUnblockedLine = "local WANT_BLOCKED = false\n";

    static const char* k_BlockerBody = R"LUA(
local env = (getgenv and getgenv()) or _G

local INPUT_GATE_VERSION = 2

local state = env.__ByteInternal_input_gate
local staleController =
    state ~= nil and state.version ~= INPUT_GATE_VERSION

if not state then
    state = {
        desired = false,
        blocked = false,
        generation = 0,
        version = INPUT_GATE_VERSION,
    }
    env.__ByteInternal_input_gate = state
else
    state.version = INPUT_GATE_VERSION
end

state.desired = WANT_BLOCKED
state.generation = (state.generation or 0) + 1

local generation = state.generation

local Players = game:GetService("Players")
local ContextActionService = game:GetService("ContextActionService")
local UserInputService = game:GetService("UserInputService")
local CoreGui = game:GetService("CoreGui")

local ACTION_NAME = "__ByteInternal_input_sink"
local SHIELD_NAME = "__ByteInternal_input_shield"
local ACTION_PRIORITY = 2147483647

local sinkInputs = {
    Enum.UserInputType.Keyboard,
    Enum.UserInputType.MouseButton1,
    Enum.UserInputType.MouseButton2,
    Enum.UserInputType.MouseButton3,
    Enum.UserInputType.MouseMovement,
    Enum.UserInputType.MouseWheel,
    Enum.UserInputType.Touch,
    Enum.UserInputType.Gamepad1,
    Enum.UserInputType.Gamepad2,
    Enum.UserInputType.Gamepad3,
    Enum.UserInputType.Gamepad4,
    Enum.UserInputType.Gamepad5,
    Enum.UserInputType.Gamepad6,
    Enum.UserInputType.Gamepad7,
    Enum.UserInputType.Gamepad8,
}

local sinkKeyCodes = Enum.KeyCode:GetEnumItems()
local KEY_ACTION_PREFIX = ACTION_NAME .. "_keys_"
local CORE_KEY_ACTION_PREFIX = ACTION_NAME .. "_core_keys_"
local KEY_CHUNK_SIZE = 32

local function unbindAllKeyActions()
    local chunkCount = math.ceil(#sinkKeyCodes / KEY_CHUNK_SIZE)

    for chunkIndex = 1, chunkCount do
        local suffix = tostring(chunkIndex)

        ContextActionService:UnbindAction(
            KEY_ACTION_PREFIX .. suffix
        )

        pcall(function()
            ContextActionService:UnbindCoreAction(
                CORE_KEY_ACTION_PREFIX .. suffix
            )
        end)
    end
end

local function bindAllKeyActions()
    unbindAllKeyActions()

    local chunkIndex = 0

    for first = 1, #sinkKeyCodes, KEY_CHUNK_SIZE do
        chunkIndex += 1

        local last = math.min(
            first + KEY_CHUNK_SIZE - 1,
            #sinkKeyCodes
        )

        local chunk = table.create(last - first + 1)

        for i = first, last do
            chunk[#chunk + 1] = sinkKeyCodes[i]
        end

        local suffix = tostring(chunkIndex)

        ContextActionService:BindActionAtPriority(
            KEY_ACTION_PREFIX .. suffix,
            function()
                return Enum.ContextActionResult.Sink
            end,
            false,
            ACTION_PRIORITY,
            table.unpack(chunk)
        )

        -- CoreGui uses core actions for things such as Escape.
        -- If the executor identity permits it, sink those at core priority too.
        pcall(function()
            ContextActionService:BindCoreActionAtPriority(
                CORE_KEY_ACTION_PREFIX .. suffix,
                function()
                    return Enum.ContextActionResult.Sink
                end,
                false,
                ACTION_PRIORITY,
                table.unpack(chunk)
            )
        end)
    end
end

local function getPlayer()
    return Players.LocalPlayer
end

local function resolveControlsAndCamera()
    local player = getPlayer()
    if not player then
        return false, false
    end

    local playerScripts = player:FindFirstChild("PlayerScripts")
    local playerModuleScript =
        playerScripts and playerScripts:FindFirstChild("PlayerModule")

    if not playerModuleScript then
        return state.controls ~= nil, state.cameraInput ~= nil
    end

    if not state.controls then
        local moduleOk, playerModule = pcall(require, playerModuleScript)

        if moduleOk and playerModule then
            local controlsOk, controls = pcall(function()
                return playerModule:GetControls()
            end)

            if controlsOk and controls then
                state.controls = controls
            end
        end
    end

    if not state.cameraInput then
        local cameraModule =
            playerModuleScript:FindFirstChild("CameraModule")
        local cameraInputModule =
            cameraModule and cameraModule:FindFirstChild("CameraInput")
        if cameraInputModule then
            local cameraOk, cameraInput =
                pcall(require, cameraInputModule)

            if cameraOk and cameraInput then
                state.cameraInput = cameraInput
            end
        end
    end

    return state.controls ~= nil, state.cameraInput ~= nil
end

local function ensureShield()
    if state.shield and state.shield.Parent then
        return state.shield
    end

    local existing = CoreGui:FindFirstChild(SHIELD_NAME)
    if existing then
        existing:Destroy()
    end

    local shield = Instance.new("ScreenGui")
    shield.Name = SHIELD_NAME
    shield.IgnoreGuiInset = true
    shield.ResetOnSpawn = false
    shield.DisplayOrder = ACTION_PRIORITY
    shield.ZIndexBehavior = Enum.ZIndexBehavior.Global
    shield.Enabled = false

    local blocker = Instance.new("TextButton")
    blocker.Name = "Blocker"
    blocker.Size = UDim2.fromScale(1, 1)
    blocker.Position = UDim2.fromScale(0, 0)
    blocker.BackgroundTransparency = 1
    blocker.Text = ""
    blocker.TextTransparency = 1
    blocker.AutoButtonColor = false
    blocker.Active = true
    blocker.Modal = true
    blocker.Selectable = false
    blocker.ZIndex = ACTION_PRIORITY
    blocker.Parent = shield

    shield.Parent = CoreGui
    state.shield = shield

    return shield
end

local function rememberControlState()
    if state.savedControlEnabled ~= nil then
        return
    end

    state.savedControlEnabled = true

    if state.controls and type(state.controls.GetActiveController) == "function" then
        local ok, controller = pcall(function()
            return state.controls:GetActiveController()
        end)

        if ok and controller and controller.enabled ~= nil then
            state.savedControlEnabled = controller.enabled == true
        end
    end
end

local function rememberCameraState()
    if state.savedCameraEnabled ~= nil then
        return
    end

    state.savedCameraEnabled = true

    if state.cameraInput and type(state.cameraInput.getInputEnabled) == "function" then
        local ok, enabled = pcall(state.cameraInput.getInputEnabled)

        if ok then
            state.savedCameraEnabled = enabled == true
        end
    end
end


local function unlockRobloxCursorOnce()
    if state.cursorUnlocked then
        return
    end

    state.savedMouseIconEnabled = UserInputService.MouseIconEnabled
    state.cursorUnlocked = true

    -- CameraInput is already disabled before this runs.
    -- Roblox stays the only cursor owner while the overlay is open.

    pcall(function()
        UserInputService.MouseBehavior = Enum.MouseBehavior.Default
    end)

    pcall(function()
        UserInputService.MouseIconEnabled = true
    end)
end

local function restoreRobloxCursor()
    if not state.cursorUnlocked then
        return
    end

    state.cursorUnlocked = false

    -- Never restore an old MouseBehavior value here.
    -- Once CameraInput is enabled again, Roblox chooses the correct
    -- Default/LockCenter state itself without a stale recenter operation.
    if state.savedMouseIconEnabled ~= nil then
        pcall(function()
            UserInputService.MouseIconEnabled = state.savedMouseIconEnabled
        end)
    end

    state.savedMouseIconEnabled = nil
end

local function stopCurrentMovement()
    local player = getPlayer()
    local character = player and player.Character
    local humanoid =
        character and character:FindFirstChildOfClass("Humanoid")

    if humanoid then
        pcall(function()
            humanoid:Move(Vector3.zero, false)
        end)
    end
end

local function blockInput()
    local controlsReady, cameraReady =
        resolveControlsAndCamera()

    if not state.blocked then
        rememberControlState()
        rememberCameraState()

        ContextActionService:UnbindAction(ACTION_NAME)
        unbindAllKeyActions()

        ContextActionService:BindActionAtPriority(
            ACTION_NAME,
            function()
                return Enum.ContextActionResult.Sink
            end,
            false,
            ACTION_PRIORITY,
            table.unpack(sinkInputs)
        )

        bindAllKeyActions()

        ensureShield().Enabled = true
        state.blocked = true
    else
        local shield = ensureShield()
        if not shield.Enabled then
            shield.Enabled = true
        end

        -- The host can rebind controls after a device/movement-mode change.
        -- Reasserting Disable() here is cheap and only happens during the
        -- short module-ByteInternal retry period.
    end

    if state.controls then
        pcall(function()
            state.controls:Disable()
        end)
    end

    if state.cameraInput and
        type(state.cameraInput.setInputEnabled) == "function"
    then
        pcall(state.cameraInput.setInputEnabled, false)
    end

    unlockRobloxCursorOnce()
    stopCurrentMovement()

    return controlsReady and cameraReady
end

local function unblockInput()
    -- Remove every input sink first. These are the parts that actually block
    -- input, so clearing them before any other restore work makes the unblock
    -- effectively immediate.

    ContextActionService:UnbindAction(ACTION_NAME)
    unbindAllKeyActions()

    if state.shield and state.shield.Parent then
        state.shield.Enabled = false
    end

    state.blocked = false

    -- Restore Roblox movement/camera after the sinks are already gone.
    if state.controls then
        if staleController then
            pcall(function()
                state.controls:Enable()
            end)
        elseif state.savedControlEnabled == false then
            pcall(function()
                state.controls:Disable()
            end)
        else
            pcall(function()
                state.controls:Enable()
            end)
        end
    end

    if state.cameraInput and
        type(state.cameraInput.setInputEnabled) == "function"
    then
        local enabled = state.savedCameraEnabled

        if staleController or enabled == nil then
            enabled = true
        end

        pcall(state.cameraInput.setInputEnabled, enabled)
    end

    state.savedControlEnabled = nil
    state.savedCameraEnabled = nil

    restoreRobloxCursor()
end

local ok, completeOrError = pcall(function()
    if WANT_BLOCKED then
        return blockInput()
    end

    unblockInput()
    return true
end)

if not ok then
    warn("[ByteInternal/InputGate] sync failed:", completeOrError)
    return
end

-- Usually everything is ready immediately. This worker only exists for the
-- brief join/teleport window where PlayerModule or CameraInput is not present
-- yet. It stops as soon as the required modules resolve or the desired state
-- changes.
if WANT_BLOCKED and not completeOrError then
    task.spawn(function()
        for _ = 1, 40 do
            task.wait(0.25)

            if env.__ByteInternal_input_gate ~= state or
                state.generation ~= generation or
                not state.desired
            then
                return
            end

            local retryOk, complete = pcall(blockInput)

            if retryOk and complete then
                return
            end
        end
    end)
end
)LUA";

    inline std::string BuildBlockerScript(bool wantBlocked)
    {
        std::string s;
        s.reserve(1024 + strlen(k_BlockerBody));
        s.append(wantBlocked ? k_WantBlockedLine : k_WantUnblockedLine);
        s.append(k_BlockerBody);
        return s;
    }

    template<typename T>
    inline void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

    inline void TickLuaBlocker()
    {
        if (!renderinterface || !imguiinitialized)
            return;

        const auto now = std::chrono::steady_clock::now();
        if (now >= g_nextLuaBeat)
        {
            TaskScheduler::SendScript(BuildBlockerScript(true));
            g_nextLuaBeat = now + std::chrono::seconds(kBeatSeconds);
        }
    }

    // The main UI uses ImGui's built-in default font.
    static constexpr float kBaseFontSize = 15.0f;
    static constexpr float kWindowRounding = 3.0f;

    inline void ApplyDarkTheme()
    {
        ImGuiStyle& style = ImGui::GetStyle();

        style.WindowRounding = kWindowRounding;
        style.ChildRounding = 0.0f;
        style.FrameRounding = 0.0f;
        style.PopupRounding = 0.0f;
        style.ScrollbarRounding = 0.0f;
        style.GrabRounding = 0.0f;
        style.TabRounding = 0.0f;

        style.WindowBorderSize = 1.0f;
        style.ChildBorderSize = 1.0f;
        style.PopupBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;
        style.TabBorderSize = 0.0f;

        style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
        style.WindowPadding = ImVec2(3.0f, 3.0f);
        style.FramePadding = ImVec2(4.0f, 1.0f);
        style.ItemSpacing = ImVec2(4.0f, 2.0f);
        style.ItemInnerSpacing = ImVec2(3.0f, 2.0f);
        style.IndentSpacing = 14.0f;
        style.ScrollbarSize = 12.0f;
        style.AntiAliasedLines = true;
        style.AntiAliasedFill = true;

        ImVec4* c = style.Colors;

        // Reference palette: #1b1b1b shell, #252525 editor, #3c3c3c
        // controls, and a restrained #4a4a4a border.
        c[ImGuiCol_WindowBg] = ImVec4(0.106f, 0.106f, 0.106f, 1.00f);
        c[ImGuiCol_ChildBg] = ImVec4(0.145f, 0.145f, 0.145f, 1.00f);
        c[ImGuiCol_PopupBg] = ImVec4(0.090f, 0.090f, 0.090f, 0.98f);
        c[ImGuiCol_MenuBarBg] = ImVec4(0.090f, 0.090f, 0.090f, 1.00f);
        c[ImGuiCol_Border] = ImVec4(0.290f, 0.290f, 0.290f, 0.92f);
        c[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

        // Text.
        c[ImGuiCol_Text] = ImVec4(0.88f, 0.88f, 0.88f, 1.00f);
        c[ImGuiCol_TextDisabled] = ImVec4(0.48f, 0.48f, 0.48f, 1.00f);
        c[ImGuiCol_TextSelectedBg] = ImVec4(0.36f, 0.36f, 0.36f, 0.65f);

        // Frames (inputs, checkboxes, sliders backgrounds).
        c[ImGuiCol_FrameBg] = ImVec4(0.145f, 0.145f, 0.145f, 1.00f);
        c[ImGuiCol_FrameBgHovered] = ImVec4(0.205f, 0.205f, 0.205f, 1.00f);
        c[ImGuiCol_FrameBgActive] = ImVec4(0.245f, 0.245f, 0.245f, 1.00f);

        // Title bar.
        c[ImGuiCol_TitleBg] = ImVec4(0.090f, 0.090f, 0.090f, 1.00f);
        c[ImGuiCol_TitleBgActive] = ImVec4(0.110f, 0.110f, 0.110f, 1.00f);
        c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.075f, 0.075f, 0.075f, 0.90f);

        // Scrollbar.
        c[ImGuiCol_ScrollbarBg] = ImVec4(0.075f, 0.075f, 0.075f, 1.00f);
        c[ImGuiCol_ScrollbarGrab] = ImVec4(0.235f, 0.235f, 0.235f, 1.00f);
        c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.310f, 0.310f, 0.310f, 1.00f);
        c[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.370f, 0.370f, 0.370f, 1.00f);

        // Checks, sliders.
        c[ImGuiCol_CheckMark] = ImVec4(0.78f, 0.78f, 0.78f, 1.00f);
        c[ImGuiCol_SliderGrab] = ImVec4(0.52f, 0.52f, 0.52f, 1.00f);
        c[ImGuiCol_SliderGrabActive] = ImVec4(0.66f, 0.66f, 0.66f, 1.00f);

        // Buttons.
        c[ImGuiCol_Button] = ImVec4(0.235f, 0.235f, 0.235f, 1.00f);
        c[ImGuiCol_ButtonHovered] = ImVec4(0.290f, 0.290f, 0.290f, 1.00f);
        c[ImGuiCol_ButtonActive] = ImVec4(0.200f, 0.200f, 0.200f, 1.00f);

        // Headers (collapsible, selectable rows).
        c[ImGuiCol_Header] = ImVec4(0.18f, 0.18f, 0.18f, 1.00f);
        c[ImGuiCol_HeaderHovered] = ImVec4(0.25f, 0.25f, 0.25f, 1.00f);
        c[ImGuiCol_HeaderActive] = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);

        // Separators.
        c[ImGuiCol_Separator] = ImVec4(0.27f, 0.27f, 0.27f, 1.00f);
        c[ImGuiCol_SeparatorHovered] = ImVec4(0.42f, 0.42f, 0.42f, 1.00f);
        c[ImGuiCol_SeparatorActive] = ImVec4(0.55f, 0.55f, 0.55f, 1.00f);

        // Resize grip.
        c[ImGuiCol_ResizeGrip] = ImVec4(0.25f, 0.25f, 0.25f, 0.60f);
        c[ImGuiCol_ResizeGripHovered] = ImVec4(0.40f, 0.40f, 0.40f, 0.75f);
        c[ImGuiCol_ResizeGripActive] = ImVec4(0.52f, 0.52f, 0.52f, 0.90f);

        // Tabs.
        c[ImGuiCol_Tab] = ImVec4(0.095f, 0.095f, 0.095f, 1.00f);
        c[ImGuiCol_TabHovered] = ImVec4(0.235f, 0.235f, 0.235f, 1.00f);
        c[ImGuiCol_TabActive] = ImVec4(0.165f, 0.165f, 0.165f, 1.00f);
        c[ImGuiCol_TabUnfocused] = ImVec4(0.075f, 0.075f, 0.075f, 1.00f);
        c[ImGuiCol_TabUnfocusedActive] = ImVec4(0.130f, 0.130f, 0.130f, 1.00f);

        c[ImGuiCol_DockingPreview] = ImVec4(0.55f, 0.55f, 0.55f, 0.55f);
        c[ImGuiCol_DockingEmptyBg] = ImVec4(0.075f, 0.075f, 0.075f, 1.00f);

        // Plots.
        c[ImGuiCol_PlotLines] = ImVec4(0.60f, 0.62f, 0.68f, 1.00f);
        c[ImGuiCol_PlotLinesHovered] = ImVec4(0.90f, 0.60f, 0.40f, 1.00f);
        c[ImGuiCol_PlotHistogram] = ImVec4(0.55f, 0.70f, 0.95f, 1.00f);
        c[ImGuiCol_PlotHistogramHovered] = ImVec4(0.70f, 0.82f, 1.00f, 1.00f);

        // Tables.
        c[ImGuiCol_TableHeaderBg] = ImVec4(0.13f, 0.13f, 0.16f, 1.00f);
        c[ImGuiCol_TableBorderStrong] = ImVec4(0.20f, 0.20f, 0.24f, 1.00f);
        c[ImGuiCol_TableBorderLight] = ImVec4(0.15f, 0.15f, 0.18f, 1.00f);
        c[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        c[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.02f);

        // Navigation.
        c[ImGuiCol_NavHighlight] = ImVec4(0.45f, 0.70f, 1.00f, 1.00f);
        c[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
        c[ImGuiCol_NavWindowingDimBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);

        // Misc.
        c[ImGuiCol_DragDropTarget] = ImVec4(0.45f, 0.70f, 1.00f, 0.90f);
        c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.05f, 0.05f, 0.06f, 0.60f);
    }

    inline bool InitImGui()
    {
        ImGui::CreateContext();
        g_dockspaceId = 0;
        g_selectedMenuTab = "Editor";
        g_menuWasVisible = false;

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        io.ConfigDockingNoSplit = true;
        io.ConfigDockingWithShift = false;
        io.ConfigDockingAlwaysTabBar = true;
        io.ConfigWindowsMoveFromTitleBarOnly = true;
        io.IniFilename = nullptr;

        // Query the DPI of the window we're actually rendering into.
        g_dpiScale = (float)GetDpiForWindow(WindowHandle) / 96.0f;
        if (g_dpiScale <= 0.0f) g_dpiScale = 1.0f;
        Drawing::g_dpiScale = g_dpiScale;

        // Apply custom dark theme, then scale every size by DPI.
        ApplyDarkTheme();
        ImGui::GetStyle().ScaleAllSizes(g_dpiScale);

        if (!m_RenderTargetView)
        {
            ID3D11Texture2D* bb = nullptr;
            if (FAILED(d3d11_swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)))
                return false;
            HRESULT hr = d3d11_device->CreateRenderTargetView(bb, nullptr, &m_RenderTargetView);
            bb->Release();
            if (FAILED(hr)) return false;
        }

        if (!ImGui_ImplWin32_Init(WindowHandle)) return false;
        if (!ImGui_ImplDX11_Init(d3d11_device, d3d11_device_context)) return false;

        ImFontConfig fontConfig;
        fontConfig.SizePixels = kBaseFontSize;
        ImFont* font = io.Fonts->AddFontDefault(&fontConfig);
        if (!font) return false;

        io.FontDefault = font;
        for (int i = 0; i < 4; ++i) Drawing::g_Fonts[i] = font;

        // Segoe UI Bold for notifications (1:1 with external GDI+ notification)
        Roblox::graphics::g_NotificationFont = nullptr;
        const float notifFontSize = 25.0f;
        if (GetFileAttributesW(L"C:\\Windows\\Fonts\\segoeuib.ttf") != INVALID_FILE_ATTRIBUTES)
        {
            Roblox::graphics::g_NotificationFont = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeuib.ttf", notifFontSize);
        }
        else if (GetFileAttributesW(L"C:\\Windows\\Fonts\\segoeui.ttf") != INVALID_FILE_ATTRIBUTES)
        {
            Roblox::graphics::g_NotificationFont = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", notifFontSize);
        }
        if (!Roblox::graphics::g_NotificationFont)
            Roblox::graphics::g_NotificationFont = font;

        Editor.SetLanguageDefinition(TextEditor::Lua());
        Editor.SetShowLineNumbers(true);
        Editor.SetShowWhitespaces(true);
        Editor.SetColorizerEnable(true);
        TextEditor::Palette editorPalette = TextEditor::GetDarkPalette();
        editorPalette[(int)TextEditor::PaletteIndex::Background] = IM_COL32(37, 37, 37, 255);
        Editor.SetPalette(editorPalette);
        Editor.SetText("print(\"Hello, world!\")");

        return true;
    }

    // ------------------------------------------------------------------
    // WndProc
    //
    //  - Insert toggles the menu (auto-repeat filtered via lParam bit 30).
    //  - While the menu is open: ImGui gets the message, then mouse input is
    //    swallowed so Roblox never sees the click that lands on our menu.
    // ------------------------------------------------------------------
    inline LRESULT CALLBACK WndProc_Hook(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (msg == WM_KEYDOWN && wParam == VK_INSERT)
        {
            if ((lParam & (1 << 30)) == 0)
            {
                renderinterface = !renderinterface;
                g_nextLuaBeat = {};

                if (!renderinterface)
                    TaskScheduler::SendScript(BuildBlockerScript(false));
            }
            return 0;
        }

        if (renderinterface)
        {
            // Feed ImGui first so widgets still get hover / click / drag.
            if (imguiinitialized)
                ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);

            if (msg == WM_INPUT)
            {
                RAWINPUTHEADER header{};
                UINT size = sizeof(header);
                if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_HEADER,
                    &header, &size, sizeof(RAWINPUTHEADER)) == sizeof(header) &&
                    header.dwType == RIM_TYPEMOUSE)
                {
                    // DefWindowProc performs foreground raw-input cleanup.
                    // Do not forward raw mouse packets to the game's WndProc.
                    return DefWindowProc(hWnd, msg, wParam, lParam);
                }
            }

            if (msg >= WM_NCMOUSEMOVE && msg <= WM_NCXBUTTONDBLCLK)
                return DefWindowProc(hWnd, msg, wParam, lParam);

            // Then swallow mouse input so it never reaches Roblox.
            switch (msg)
            {
            case WM_MOUSEMOVE:
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
            case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP:
            case WM_RBUTTONDBLCLK:
            case WM_MBUTTONDOWN:
            case WM_MBUTTONUP:
            case WM_MBUTTONDBLCLK:
                return 0;
            case WM_XBUTTONDOWN:
            case WM_XBUTTONUP:
            case WM_XBUTTONDBLCLK:
                return TRUE;
            case WM_MOUSELEAVE:
            case WM_MOUSEHOVER:
            case WM_NCMOUSELEAVE:
            case WM_NCMOUSEHOVER:
            case WM_MOUSEWHEEL:
            case WM_MOUSEHWHEEL:
                return 0;
            case WM_SETCURSOR:
                SetCursor(LoadCursor(nullptr, IDC_ARROW));
                return TRUE;
            }
        }

        return CallWindowProc(OriginalWndProc, hWnd, msg, wParam, lParam);
    }

    inline void RenderMenu()
    {
        // A floating node moves with its tab bar and disappears when emptied.
        // Seed the layout once; subsequent undocking is entirely user-owned.
        if (!g_dockspaceId)
        {
            g_dockspaceId = ImGui::DockBuilderAddNode(0, ImGuiDockNodeFlags_NoSplit);
            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            ImGui::DockBuilderSetNodePos(g_dockspaceId,
                ImVec2(viewport->WorkPos.x + 20.0f * g_dpiScale,
                    viewport->WorkPos.y + 20.0f * g_dpiScale));
            ImGui::DockBuilderSetNodeSize(g_dockspaceId,
                ImVec2(580.0f * g_dpiScale, 390.0f * g_dpiScale));
            ImGui::DockBuilderDockWindow("Editor", g_dockspaceId);
            ImGui::DockBuilderDockWindow("Settings", g_dockspaceId);
            ImGui::DockBuilderFinish(g_dockspaceId);
        }
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(9.0f * g_dpiScale, 8.0f * g_dpiScale));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(7.0f * g_dpiScale, 5.0f * g_dpiScale));
        if (ImGui::Begin("Editor", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing))
        {
            const float controlHeight = ImGui::GetFrameHeight() + 3.0f * g_dpiScale;
            const float extraButtonGap = 6.0f * g_dpiScale;
            const float buttonHeight = controlHeight + ImGui::GetStyle().ItemSpacing.y + extraButtonGap;

            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(3.0f * g_dpiScale, 3.0f * g_dpiScale));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 3.0f * g_dpiScale);

            // Use the native TextEditor keyboard handling without completion
            // popups or intercepted Tab/Enter/arrow keys.
            Editor.Render("##TextEditor", ImVec2(0.0f, -buttonHeight), false);
            ImGui::PopStyleVar(2);

            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + extraButtonGap);
            const float buttonWidth = 96.0f * g_dpiScale;
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f * g_dpiScale);

            if (ImGui::Button("Execute", ImVec2(buttonWidth, controlHeight)))
                TaskScheduler::SendScript(Editor.GetText());

            ImGui::SameLine();

            if (ImGui::Button("Clear", ImVec2(buttonWidth, controlHeight)))
                Editor.SetText("");
            ImGui::PopStyleVar();
        }
        ImGui::End();

        ImGui::PopStyleVar(2);
        ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing);
        ImGui::End();

        if (!g_menuWasVisible)
            ImGui::SetWindowFocus(g_selectedMenuTab);
        else
        {
            ImGuiWindow* editor = ImGui::FindWindowByName("Editor");
            ImGuiWindow* settings = ImGui::FindWindowByName("Settings");
            if (editor && settings && editor->DockNode && editor->DockNode == settings->DockNode)
                g_selectedMenuTab = settings->DockTabIsVisible ? "Settings" : "Editor";
        }
    }

    inline HRESULT WINAPI Present_Hook(IDXGISwapChain* sc, UINT si, UINT f)
    {
        if (!imguiinitialized)
        {
            if (InitImGui()) imguiinitialized = true;
            else return OriginalPresent(sc, si, f);
        }

        if (!m_RenderTargetView)
        {
            ID3D11Texture2D* bb = nullptr;
            if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)))
            {
                d3d11_device->CreateRenderTargetView(bb, nullptr, &m_RenderTargetView);
                bb->Release();
            }
            if (!m_RenderTargetView) return OriginalPresent(sc, si, f);
        }

        TickLuaBlocker();

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        Drawing::RenderAll(ImGui::GetBackgroundDrawList());

        Roblox::graphics::InitInternalResources(d3d11_device);
        Roblox::graphics::RenderInternalNotifications(ImGui::GetForegroundDrawList(), ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y);

        if (renderinterface)
            RenderMenu();
        g_menuWasVisible = renderinterface;

        ImGui::Render();

        d3d11_device_context->OMSetRenderTargets(1, &m_RenderTargetView, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        return OriginalPresent(sc, si, f);
    }

    inline HRESULT WINAPI ResizeBuffers_Hook(IDXGISwapChain* sc, UINT bc, UINT w, UINT h, DXGI_FORMAT fmt, UINT fl)
    {
        SafeRelease(m_RenderTargetView);
        return OriginalResizeBuffers(sc, bc, w, h, fmt, fl);
    }

    inline bool StartHook()
    {
        // Preferred path: VisualEngine global -> RenderView.
        uintptr_t visualEngine = *reinterpret_cast<uintptr_t*>(Offsets::Renderer::VisualEngine);
        uintptr_t renderView = visualEngine
            ? *reinterpret_cast<uintptr_t*>(visualEngine + Offsets::Renderer::VisualEngineToRenderView)
            : 0;

        // Fallback for the short window where the VisualEngine pointer has
        // not been initialized yet.
        if (!renderView)
        {
            uintptr_t renderJob = TaskScheduler::GetJobByName("RenderJob");
            if (renderJob)
                renderView = *reinterpret_cast<uintptr_t*>(renderJob + Offsets::RenderView::RenderJobToView);
        }

        if (!renderView) { MessageBoxA(nullptr, "invalid RenderView", "ByteInternal", MB_ICONERROR); return false; }

        uintptr_t dev = *reinterpret_cast<uintptr_t*>(renderView + Offsets::RenderView::ViewToDevice);
        if (!dev) { MessageBoxA(nullptr, "invalid device", "ByteInternal", MB_ICONERROR); return false; }

        d3d11_swap_chain = *reinterpret_cast<IDXGISwapChain**>(dev + Offsets::RenderView::DeviceToSwapChain);
        if (!d3d11_swap_chain) { MessageBoxA(nullptr, "invalid swapchain", "ByteInternal", MB_ICONERROR); return false; }

        DXGI_SWAP_CHAIN_DESC desc;
        if (FAILED(d3d11_swap_chain->GetDesc(&desc))) return false;
        WindowHandle = desc.OutputWindow;

        if (FAILED(d3d11_swap_chain->GetDevice(__uuidof(ID3D11Device), (void**)&d3d11_device))) return false;
        d3d11_device->GetImmediateContext(&d3d11_device_context);

        g_originalVTable = *reinterpret_cast<uintptr_t**>(d3d11_swap_chain);
        g_shadowVTable = new uintptr_t[18];
        memcpy(g_shadowVTable, g_originalVTable, sizeof(uintptr_t) * 18);

        OriginalPresent = reinterpret_cast<PresentFn>(g_originalVTable[8]);
        g_shadowVTable[8] = reinterpret_cast<uintptr_t>(&Present_Hook);

        OriginalResizeBuffers = reinterpret_cast<ResizeBuffersFn>(g_originalVTable[13]);
        g_shadowVTable[13] = reinterpret_cast<uintptr_t>(&ResizeBuffers_Hook);

        *reinterpret_cast<uintptr_t**>(d3d11_swap_chain) = g_shadowVTable;

        OriginalWndProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(WindowHandle, GWLP_WNDPROC, (LONG_PTR)&WndProc_Hook));

        return true;
    }

    inline void Shutdown()
    {
        TaskScheduler::SendScript(BuildBlockerScript(false));

        if (WindowHandle && OriginalWndProc)
        {
            SetWindowLongPtrW(WindowHandle, GWLP_WNDPROC, (LONG_PTR)OriginalWndProc);
            OriginalWndProc = nullptr;
        }

        if (d3d11_swap_chain && g_originalVTable)
        {
            *reinterpret_cast<uintptr_t**>(d3d11_swap_chain) = g_originalVTable;
            g_originalVTable = nullptr;
        }
        delete[] g_shadowVTable;
        g_shadowVTable = nullptr;

        SafeRelease(m_RenderTargetView);
        SafeRelease(d3d11_device_context);
        SafeRelease(d3d11_device);
    }
}

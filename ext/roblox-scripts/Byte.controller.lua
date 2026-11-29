--[[
    Byte v1.0.0 — Da Hood Controller
    keyless, single-file drop-in — powered by the Bit UI library (bundled inline)

    join: https://discord.gg/xbyte

    features:
      Combat: silent aim, sticky aim, magic bullets (orbit grip), no cooldown
      Strafe: ultra-fast RenderStepped strafe, spherical patterns, bullet dodge, c-sync
      Ragebot: aggressive kill-target state machine, respawn re-lock, magic-bullet fused
      Character: cframe walk/fly, noclip, anti-stomp, god mode, void, server offset
      Players: search, spectate, tp, fling (multi-method), auto-fling
      Visuals: fov, esp, boxes, tracers, chams, world overrides
      Misc: auto reload, anti-afk, staff detector, auto shop, chat spy
]]

-- ==========================================================================
-- BIT UI LIBRARY (bundled inline — full Bit v2.0.0)
-- ==========================================================================
local Bit = (function()
    --[[
    ██████╗ ██╗████████╗
    ██╔══██╗██║╚══██╔══╝
    ██████╔╝██║   ██║
    ██╔══██╗██║   ██║
    ██████╔╝██║   ██║
    ╚═════╝ ╚═╝   ╚═╝

    Bit — Roblox UI Library
    Version 2.0.0

    Complete visual rebuild:
      - layered depth (dual-shadow, backdrop wash, soft border highlights)
      - refined typography hierarchy (Black / Bold / Medium / regular)
      - animated tab indicator with slide-between-tabs
      - fluid element states (breathing accent, hover scale, focus underline)
      - richer palettes with deeper backgrounds and gradient accents
      - clean typographic icon set (no emoji)
      - single toggle-key handler on the Window (fixes double-bind bug)
]]

------------------------------------------------------------------------
-- SERVICES
------------------------------------------------------------------------

local Players           = game:GetService("Players")
local UserInputService  = game:GetService("UserInputService")
local ContextActionService = game:GetService("ContextActionService")
local TweenService      = game:GetService("TweenService")
local RunService        = game:GetService("RunService")
local HttpService       = game:GetService("HttpService")
local TextService       = game:GetService("TextService")
local Stats             = game:GetService("Stats")
local CoreGui           = game:GetService("CoreGui")
local Lighting          = game:GetService("Lighting")

local LP = Players.LocalPlayer

------------------------------------------------------------------------
-- LIBRARY TABLE
------------------------------------------------------------------------

local Bit = {}
Bit.__index   = Bit
Bit.Version   = "2.0.0"
Bit.Windows   = {}
Bit.Flags     = {}
Bit.Callbacks = {}
Bit.Themes    = {}
Bit.Notifs    = {}
Bit.Debug     = false

-- Unload registry. Every subsystem (loops, ESP drawings, the keybind bar,
-- the watermark) registers a teardown fn here so a single Unload nukes the
-- entire script — GUIs, connections and render objects — in one shot.
Bit._unloadHooks = {}
Bit._unloaded    = false
function Bit:OnUnload(fn)
    if type(fn) == "function" then table.insert(self._unloadHooks, fn) end
end
function Bit:Unload()
    if self._unloaded then return end
    self._unloaded = true
    -- Run hooks in registration order — the kill-switch (scriptActive = false)
    -- is registered first so every loop halts before its objects are freed.
    for i = 1, #self._unloadHooks do pcall(self._unloadHooks[i]) end
    self._unloadHooks = {}
    -- Safety-net sweep: destroy any ScreenGui / effect this script parented,
    -- so nothing survives a missed hook. Names are all "Bit*" / "Byte*".
    local roots = {}
    pcall(function() if gethui then table.insert(roots, gethui()) end end)
    pcall(function() table.insert(roots, game:GetService("CoreGui")) end)
    pcall(function() table.insert(roots, game:GetService("Lighting")) end)
    pcall(function()
        local lp = game:GetService("Players").LocalPlayer
        local pg = lp and lp:FindFirstChildOfClass("PlayerGui")
        if pg then table.insert(roots, pg) end
    end)
    local kill = { BitWatermark = true, BitNotifs = true, BitBlur = true, ByteKeybindBar = true }
    for _, root in ipairs(roots) do
        pcall(function()
            for _, inst in ipairs(root:GetChildren()) do
                local n = inst.Name
                if kill[n] or n:sub(1, 4) == "Bit_" or n:sub(1, 4) == "Byte" then
                    pcall(function() inst:Destroy() end)
                end
            end
        end)
    end
end

------------------------------------------------------------------------
-- THEMES — richer palettes, layered accents, clean text hierarchy
------------------------------------------------------------------------

Bit.Themes.Midnight = {
    Name          = "Midnight",
    Accent        = Color3.fromRGB(138, 105, 245),
    AccentDim     = Color3.fromRGB(96, 62, 208),
    AccentGlow    = Color3.fromRGB(180, 152, 255),
    AccentDeep    = Color3.fromRGB(56, 24, 138),
    Background    = Color3.fromRGB(10, 8, 18),
    BackgroundAlt = Color3.fromRGB(14, 12, 26),
    Sidebar       = Color3.fromRGB(13, 10, 24),
    SidebarAlt    = Color3.fromRGB(18, 14, 32),
    Card          = Color3.fromRGB(24, 20, 42),
    CardAlt       = Color3.fromRGB(32, 26, 54),
    CardHover     = Color3.fromRGB(42, 34, 70),
    Field         = Color3.fromRGB(18, 15, 34),
    FieldAlt      = Color3.fromRGB(26, 22, 46),
    Border        = Color3.fromRGB(44, 36, 74),
    BorderHi      = Color3.fromRGB(72, 58, 118),
    Text          = Color3.fromRGB(242, 244, 255),
    TextBright    = Color3.fromRGB(255, 255, 255),
    TextDim       = Color3.fromRGB(158, 168, 200),
    TextMute      = Color3.fromRGB(100, 110, 148),
    TextGhost     = Color3.fromRGB(72, 80, 112),
    Success       = Color3.fromRGB(96, 220, 145),
    Warning       = Color3.fromRGB(245, 195, 95),
    Danger        = Color3.fromRGB(248, 100, 118),
    Shadow        = Color3.fromRGB(0, 0, 0),
    Font          = Enum.Font.Gotham,
    FontMedium    = Enum.Font.GothamMedium,
    FontBold      = Enum.Font.GothamBold,
    FontBlack     = Enum.Font.GothamBlack,
    FontMono      = Enum.Font.RobotoMono,
    CornerR       = 12,
    CornerS       = 8,
    CornerXS      = 6,
    ShadowAlpha   = 0.45,
    BlurSize      = 14,
}

Bit.Themes.Neon = {
    Name          = "Neon",
    Accent        = Color3.fromRGB(0, 235, 200),
    AccentDim     = Color3.fromRGB(0, 170, 145),
    AccentGlow    = Color3.fromRGB(80, 255, 225),
    AccentDeep    = Color3.fromRGB(0, 110, 95),
    Background    = Color3.fromRGB(5, 8, 12),
    BackgroundAlt = Color3.fromRGB(8, 12, 18),
    Sidebar       = Color3.fromRGB(8, 13, 18),
    SidebarAlt    = Color3.fromRGB(12, 18, 24),
    Card          = Color3.fromRGB(14, 22, 30),
    CardAlt       = Color3.fromRGB(20, 30, 40),
    CardHover     = Color3.fromRGB(28, 42, 54),
    Field         = Color3.fromRGB(10, 16, 22),
    FieldAlt      = Color3.fromRGB(16, 24, 32),
    Border        = Color3.fromRGB(28, 44, 58),
    BorderHi      = Color3.fromRGB(48, 78, 96),
    Text          = Color3.fromRGB(232, 250, 250),
    TextBright    = Color3.fromRGB(255, 255, 255),
    TextDim       = Color3.fromRGB(140, 175, 180),
    TextMute      = Color3.fromRGB(82, 108, 112),
    TextGhost     = Color3.fromRGB(52, 72, 76),
    Success       = Color3.fromRGB(0, 240, 160),
    Warning       = Color3.fromRGB(255, 220, 100),
    Danger        = Color3.fromRGB(255, 82, 108),
    Shadow        = Color3.fromRGB(0, 0, 0),
    Font          = Enum.Font.Gotham,
    FontMedium    = Enum.Font.GothamMedium,
    FontBold      = Enum.Font.GothamBold,
    FontBlack     = Enum.Font.GothamBlack,
    FontMono      = Enum.Font.RobotoMono,
    CornerR       = 12,
    CornerS       = 8,
    CornerXS      = 6,
    ShadowAlpha   = 0.5,
    BlurSize      = 16,
}

Bit.Themes.Blood = {
    Name          = "Blood",
    Accent        = Color3.fromRGB(240, 68, 92),
    AccentDim     = Color3.fromRGB(175, 40, 62),
    AccentGlow    = Color3.fromRGB(255, 108, 128),
    AccentDeep    = Color3.fromRGB(115, 20, 38),
    Background    = Color3.fromRGB(12, 8, 10),
    BackgroundAlt = Color3.fromRGB(18, 12, 15),
    Sidebar       = Color3.fromRGB(18, 12, 14),
    SidebarAlt    = Color3.fromRGB(24, 16, 20),
    Card          = Color3.fromRGB(28, 20, 24),
    CardAlt       = Color3.fromRGB(38, 28, 34),
    CardHover     = Color3.fromRGB(50, 34, 42),
    Field         = Color3.fromRGB(22, 15, 18),
    FieldAlt      = Color3.fromRGB(30, 22, 26),
    Border        = Color3.fromRGB(52, 34, 42),
    BorderHi      = Color3.fromRGB(80, 52, 62),
    Text          = Color3.fromRGB(248, 240, 240),
    TextBright    = Color3.fromRGB(255, 255, 255),
    TextDim       = Color3.fromRGB(178, 158, 160),
    TextMute      = Color3.fromRGB(118, 96, 100),
    TextGhost     = Color3.fromRGB(76, 62, 66),
    Success       = Color3.fromRGB(120, 220, 140),
    Warning       = Color3.fromRGB(255, 195, 90),
    Danger        = Color3.fromRGB(255, 100, 122),
    Shadow        = Color3.fromRGB(0, 0, 0),
    Font          = Enum.Font.Gotham,
    FontMedium    = Enum.Font.GothamMedium,
    FontBold      = Enum.Font.GothamBold,
    FontBlack     = Enum.Font.GothamBlack,
    FontMono      = Enum.Font.RobotoMono,
    CornerR       = 12,
    CornerS       = 8,
    CornerXS      = 6,
    ShadowAlpha   = 0.5,
    BlurSize      = 14,
}

Bit.Themes.Mono = {
    Name          = "Mono",
    Accent        = Color3.fromRGB(230, 230, 230),
    AccentDim     = Color3.fromRGB(165, 165, 165),
    AccentGlow    = Color3.fromRGB(255, 255, 255),
    AccentDeep    = Color3.fromRGB(120, 120, 120),
    Background    = Color3.fromRGB(8, 8, 8),
    BackgroundAlt = Color3.fromRGB(12, 12, 12),
    Sidebar       = Color3.fromRGB(12, 12, 12),
    SidebarAlt    = Color3.fromRGB(18, 18, 18),
    Card          = Color3.fromRGB(20, 20, 20),
    CardAlt       = Color3.fromRGB(28, 28, 28),
    CardHover     = Color3.fromRGB(38, 38, 38),
    Field         = Color3.fromRGB(16, 16, 16),
    FieldAlt      = Color3.fromRGB(24, 24, 24),
    Border        = Color3.fromRGB(42, 42, 42),
    BorderHi      = Color3.fromRGB(64, 64, 64),
    Text          = Color3.fromRGB(242, 242, 242),
    TextBright    = Color3.fromRGB(255, 255, 255),
    TextDim       = Color3.fromRGB(165, 165, 165),
    TextMute      = Color3.fromRGB(105, 105, 105),
    TextGhost     = Color3.fromRGB(72, 72, 72),
    Success       = Color3.fromRGB(130, 220, 145),
    Warning       = Color3.fromRGB(240, 200, 95),
    Danger        = Color3.fromRGB(232, 98, 112),
    Shadow        = Color3.fromRGB(0, 0, 0),
    Font          = Enum.Font.Gotham,
    FontMedium    = Enum.Font.GothamMedium,
    FontBold      = Enum.Font.GothamBold,
    FontBlack     = Enum.Font.GothamBlack,
    FontMono      = Enum.Font.RobotoMono,
    CornerR       = 10,
    CornerS       = 6,
    CornerXS      = 5,
    ShadowAlpha   = 0.55,
    BlurSize      = 12,
}

Bit.Themes.Dawn = {
    Name          = "Dawn",
    Accent        = Color3.fromRGB(255, 148, 118),
    AccentDim     = Color3.fromRGB(210, 100, 82),
    AccentGlow    = Color3.fromRGB(255, 190, 168),
    AccentDeep    = Color3.fromRGB(150, 60, 42),
    Background    = Color3.fromRGB(20, 15, 22),
    BackgroundAlt = Color3.fromRGB(26, 20, 28),
    Sidebar       = Color3.fromRGB(26, 20, 28),
    SidebarAlt    = Color3.fromRGB(34, 26, 36),
    Card          = Color3.fromRGB(38, 30, 40),
    CardAlt       = Color3.fromRGB(50, 40, 52),
    CardHover     = Color3.fromRGB(62, 50, 64),
    Field         = Color3.fromRGB(30, 24, 32),
    FieldAlt      = Color3.fromRGB(42, 34, 44),
    Border        = Color3.fromRGB(60, 48, 62),
    BorderHi      = Color3.fromRGB(92, 74, 96),
    Text          = Color3.fromRGB(252, 244, 244),
    TextBright    = Color3.fromRGB(255, 255, 255),
    TextDim       = Color3.fromRGB(198, 178, 188),
    TextMute      = Color3.fromRGB(128, 108, 118),
    TextGhost     = Color3.fromRGB(82, 68, 78),
    Success       = Color3.fromRGB(122, 220, 142),
    Warning       = Color3.fromRGB(252, 202, 102),
    Danger        = Color3.fromRGB(244, 104, 116),
    Shadow        = Color3.fromRGB(0, 0, 0),
    Font          = Enum.Font.Gotham,
    FontMedium    = Enum.Font.GothamMedium,
    FontBold      = Enum.Font.GothamBold,
    FontBlack     = Enum.Font.GothamBlack,
    FontMono      = Enum.Font.RobotoMono,
    CornerR       = 12,
    CornerS       = 8,
    CornerXS      = 6,
    ShadowAlpha   = 0.5,
    BlurSize      = 14,
}

------------------------------------------------------------------------
-- ICONS — clean typographic glyphs, no emoji. Cohesive geometric set.
------------------------------------------------------------------------

local ICONS = {
    leaf     = "\u{25C6}",   -- ◆
    farm     = "\u{25C6}",
    eye      = "\u{25C9}",   -- ◉
    visuals  = "\u{25C9}",
    gear     = "\u{25CE}",   -- ◎
    settings = "\u{25CE}",
    star     = "\u{2605}",   -- ★
    home     = "\u{2302}",   -- ⌂
    search   = "\u{2315}",   -- ⌕
    close    = "\u{2715}",   -- ✕
    check    = "\u{2713}",   -- ✓
    min      = "\u{2013}",   -- –
    plus     = "+",
    down     = "\u{25BE}",   -- ▾
    up       = "\u{25B4}",   -- ▴
    right    = "\u{25B8}",   -- ▸
    left     = "\u{25C2}",   -- ◂
    bell     = "\u{25C7}",   -- ◇
    keybind  = "\u{2318}",   -- ⌘
    palette  = "\u{25D0}",   -- ◐
    trash    = "\u{2326}",   -- ⌦
    save     = "\u{25A3}",   -- ▣
    info     = "\u{24D8}",   -- ⓘ
    warning  = "\u{25B3}",   -- △
    success  = "\u{2713}",
    danger   = "\u{2715}",
    circle   = "\u{25CF}",   -- ●
    dot      = "\u{25AA}",   -- ▪
    lock     = "\u{25A4}",   -- ▤
    unlock   = "\u{25A5}",   -- ▥
    user     = "\u{25AE}",   -- ▮
    zap      = "\u{25C6}",   -- ◆
    target   = "\u{2295}",   -- ⊕
    crosshair= "\u{271C}",   -- ✜
    play     = "\u{25B6}",   -- ▶
    pause    = "\u{25AE}\u{25AE}",
    stop     = "\u{25A0}",   -- ■
    box      = "\u{25A2}",   -- ▢
    shield   = "\u{2B22}",   -- ⬢
    world    = "\u{25EF}",   -- ◯
    swords   = "\u{2A2F}",   -- ⨯
    scroll   = "\u{2261}",   -- ≡
    menu     = "\u{2261}",
    grid     = "\u{25A6}",   -- ▦
    layers   = "\u{25A9}",   -- ▩
    filter   = "\u{25BD}",   -- ▽
    add      = "\u{2795}",   -- ➕ (avoided; use +)
    remove   = "\u{2796}",
    sparkle  = "\u{2726}",   -- ✦
    diamond  = "\u{25C7}",
    arrow    = "\u{2192}",   -- →
    dots     = "\u{2807}",   -- ⠇
}
-- override the two above that leak emoji rendering
ICONS.add    = "+"
ICONS.remove = "\u{2212}"    -- −

local function ResolveIcon(id)
    if id == nil then return nil end
    if typeof(id) == "number" then return "rbxassetid://" .. tostring(id) end
    if typeof(id) == "string" then
        if id:sub(1, 13) == "rbxassetid://" or id:sub(1, 11) == "rbxasset://"
        or id:sub(1, 7) == "http://" or id:sub(1, 8) == "https://" then
            return id
        end
        return ICONS[id:lower()] or id
    end
    return nil
end

------------------------------------------------------------------------
-- ENVIRONMENT HELPERS
------------------------------------------------------------------------

local getgui         = (typeof(gethui) == "function") and gethui or nil
local protectgui     = (syn and syn.protect_gui) or (typeof(protect_gui) == "function" and protect_gui) or nil
local writefile_fn   = writefile
local readfile_fn    = readfile
local isfile_fn      = isfile
local makefolder_fn  = makefolder
local isfolder_fn    = isfolder
local listfiles_fn   = listfiles
local delfile_fn     = delfile

local function safeParent(gui)
    if protectgui then pcall(protectgui, gui) end
    if getgui then
        local ok, hui = pcall(getgui)
        if ok and hui then gui.Parent = hui; return end
    end
    local ok = pcall(function() gui.Parent = CoreGui end)
    if ok and gui.Parent == CoreGui then return end
    local pg = LP:FindFirstChildOfClass("PlayerGui")
    if pg then gui.Parent = pg end
end

------------------------------------------------------------------------
-- INSTANCE FACTORY
------------------------------------------------------------------------

local function Create(class, props, children)
    local inst = Instance.new(class)
    if props then
        for k, v in pairs(props) do
            if k ~= "Parent" then inst[k] = v end
        end
        if props.Parent then inst.Parent = props.Parent end
    end
    if children then
        for _, c in ipairs(children) do c.Parent = inst end
    end
    return inst
end

local function Corner(px)
    return Create("UICorner", { CornerRadius = UDim.new(0, px or 8) })
end

local function Stroke(color, thickness, transparency, mode)
    return Create("UIStroke", {
        Color           = color or Color3.new(1, 1, 1),
        Thickness       = thickness or 1,
        Transparency    = transparency or 0,
        ApplyStrokeMode = mode or Enum.ApplyStrokeMode.Border,
    })
end

local function Pad(a, b, c, d)
    return Create("UIPadding", {
        PaddingTop    = UDim.new(0, a or 0),
        PaddingRight  = UDim.new(0, b or a or 0),
        PaddingBottom = UDim.new(0, c or a or 0),
        PaddingLeft   = UDim.new(0, d or b or a or 0),
    })
end

local function ListLayout(padding, align, direction, sort)
    return Create("UIListLayout", {
        Padding             = UDim.new(0, padding or 4),
        HorizontalAlignment = align or Enum.HorizontalAlignment.Left,
        FillDirection       = direction or Enum.FillDirection.Vertical,
        SortOrder           = sort or Enum.SortOrder.LayoutOrder,
    })
end

local function Grid(cellX, cellY, spacingX, spacingY, sort)
    return Create("UIGridLayout", {
        CellSize    = UDim2.fromOffset(cellX, cellY),
        CellPadding = UDim2.fromOffset(spacingX or 6, spacingY or 6),
        SortOrder   = sort or Enum.SortOrder.LayoutOrder,
    })
end

local function Gradient(colors, rotation, transparency)
    return Create("UIGradient", {
        Color        = typeof(colors) == "ColorSequence" and colors or ColorSequence.new(colors),
        Rotation     = rotation or 0,
        Transparency = transparency or NumberSequence.new(0),
    })
end

------------------------------------------------------------------------
-- TWEEN CONSTANTS
------------------------------------------------------------------------

local FAST   = TweenInfo.new(0.14, Enum.EasingStyle.Quad,    Enum.EasingDirection.Out)
local NORM   = TweenInfo.new(0.24, Enum.EasingStyle.Quart,   Enum.EasingDirection.Out)
local SLOW   = TweenInfo.new(0.45, Enum.EasingStyle.Quint,   Enum.EasingDirection.Out)
local SNAP   = TweenInfo.new(0.38, Enum.EasingStyle.Back,    Enum.EasingDirection.Out)
local GLIDE  = TweenInfo.new(0.55, Enum.EasingStyle.Exponential, Enum.EasingDirection.Out)
local SPRING = TweenInfo.new(0.5,  Enum.EasingStyle.Elastic, Enum.EasingDirection.Out, 0, false, 0)

local function Tween(obj, info, props)
    local t = TweenService:Create(obj, info or NORM, props)
    t:Play()
    return t
end

------------------------------------------------------------------------
-- SHADOW — layered soft drop shadow (two passes for depth)
------------------------------------------------------------------------

local SHADOW_IMG = "rbxassetid://5028857084"

local function Shadow(parent, alpha, spread)
    spread = spread or 30
    local outer = Create("ImageLabel", {
        Parent                 = parent,
        Name                   = "ShadowOuter",
        BackgroundTransparency = 1,
        Image                  = SHADOW_IMG,
        ImageTransparency      = (alpha or 0.5) + 0.25,
        ImageColor3            = Color3.new(0, 0, 0),
        ScaleType              = Enum.ScaleType.Slice,
        SliceCenter            = Rect.new(24, 24, 276, 276),
        SliceScale             = 1,
        Size                   = UDim2.new(1, spread * 2, 1, spread * 2),
        Position               = UDim2.new(0, -spread, 0, -spread),
        ZIndex                 = 0,
    })
    local inner = Create("ImageLabel", {
        Parent                 = parent,
        Name                   = "ShadowInner",
        BackgroundTransparency = 1,
        Image                  = SHADOW_IMG,
        ImageTransparency      = alpha or 0.5,
        ImageColor3            = Color3.new(0, 0, 0),
        ScaleType              = Enum.ScaleType.Slice,
        SliceCenter            = Rect.new(24, 24, 276, 276),
        SliceScale             = 1,
        Size                   = UDim2.new(1, 20, 1, 20),
        Position               = UDim2.new(0, -10, 0, -10),
        ZIndex                 = 0,
    })
    return outer, inner
end

------------------------------------------------------------------------
-- RIPPLE — cleaner cubic easing
------------------------------------------------------------------------

local function Ripple(button, color, intensity)
    return button.InputBegan:Connect(function(input)
        if input.UserInputType ~= Enum.UserInputType.MouseButton1
        and input.UserInputType ~= Enum.UserInputType.Touch then return end

        local abs = button.AbsoluteSize
        local pos = button.AbsolutePosition
        local mx, my = input.Position.X - pos.X, input.Position.Y - pos.Y
        local size = math.max(abs.X, abs.Y) * 2

        local ripple = Create("Frame", {
            Parent                 = button,
            BackgroundColor3       = color or Color3.new(1, 1, 1),
            BackgroundTransparency = 1 - (intensity or 0.28),
            Size                   = UDim2.fromOffset(0, 0),
            Position               = UDim2.fromOffset(mx, my),
            AnchorPoint            = Vector2.new(0.5, 0.5),
            BorderSizePixel        = 0,
            ClipsDescendants       = true,
            ZIndex                 = (button.ZIndex or 1) + 1,
        }, { Create("UICorner", { CornerRadius = UDim.new(1, 0) }) })

        Tween(ripple, TweenInfo.new(0.65, Enum.EasingStyle.Cubic, Enum.EasingDirection.Out), {
            Size                    = UDim2.fromOffset(size, size),
            BackgroundTransparency  = 1,
        })
        task.delay(0.7, function() if ripple then ripple:Destroy() end end)
    end)
end

------------------------------------------------------------------------
-- DRAGGABLE
------------------------------------------------------------------------

local function MakeDraggable(handle, target, onEnd)
    local dragging, startInput, startPos
    handle.InputBegan:Connect(function(input)
        if input.UserInputType == Enum.UserInputType.MouseButton1
        or input.UserInputType == Enum.UserInputType.Touch then
            dragging   = true
            startInput = input.Position
            startPos   = target.Position
            input.Changed:Connect(function()
                if input.UserInputState == Enum.UserInputState.End then
                    dragging = false
                    if onEnd then onEnd() end
                end
            end)
        end
    end)
    UserInputService.InputChanged:Connect(function(input)
        if not dragging then return end
        if input.UserInputType == Enum.UserInputType.MouseMovement
        or input.UserInputType == Enum.UserInputType.Touch then
            local d = input.Position - startInput
            target.Position = UDim2.new(
                startPos.X.Scale, startPos.X.Offset + d.X,
                startPos.Y.Scale, startPos.Y.Offset + d.Y
            )
        end
    end)
end

------------------------------------------------------------------------
-- CUSTOM SCROLLBAR STYLING
------------------------------------------------------------------------

local function StyleScroll(sf, theme)
    sf.ScrollBarThickness           = 4
    sf.ScrollBarImageColor3         = theme.Accent
    sf.ScrollBarImageTransparency   = 0.15
    sf.BorderSizePixel              = 0
    sf.CanvasSize                   = UDim2.new()
    sf.AutomaticCanvasSize          = Enum.AutomaticSize.Y
    sf.ScrollingDirection           = Enum.ScrollingDirection.Y
    sf.VerticalScrollBarPosition    = Enum.VerticalScrollBarPosition.Right
    sf.ElasticBehavior              = Enum.ElasticBehavior.WhenScrollable
    sf.TopImage                     = "rbxasset://textures/ui/Scroll/scroll-middle.png"
    sf.MidImage                     = "rbxasset://textures/ui/Scroll/scroll-middle.png"
    sf.BottomImage                  = "rbxasset://textures/ui/Scroll/scroll-middle.png"
end

------------------------------------------------------------------------
-- BLUR BACKDROP
------------------------------------------------------------------------

local sharedBlur
local function GetBlur()
    if sharedBlur and sharedBlur.Parent then return sharedBlur end
    local ok, b = pcall(function()
        local eff = Instance.new("BlurEffect")
        eff.Size = 0
        eff.Name = "BitBlur"
        eff.Parent = Lighting
        return eff
    end)
    if ok then sharedBlur = b; return b end
    return nil
end

------------------------------------------------------------------------
-- CONFIG MANAGER
------------------------------------------------------------------------

local Config = {}
Config.__index = Config

function Config.new(folder)
    local self = setmetatable({}, Config)
    self.Folder = folder or "Bit/Default"
    self.Mem   = getgenv and getgenv() or _G
    self.Mem.__BitConfigs = self.Mem.__BitConfigs or {}
    if isfolder_fn and makefolder_fn then
        local parts = {}
        for p in self.Folder:gmatch("[^/]+") do table.insert(parts, p) end
        local cur = ""
        for _, p in ipairs(parts) do
            cur = (cur == "" and p) or (cur .. "/" .. p)
            if not isfolder_fn(cur) then pcall(makefolder_fn, cur) end
        end
    end
    return self
end

function Config:Path(name) return self.Folder .. "/" .. name .. ".json" end

function Config:List()
    local out = {}
    if listfiles_fn and isfolder_fn and isfolder_fn(self.Folder) then
        for _, f in ipairs(listfiles_fn(self.Folder)) do
            local n = f:match("([^/\\]+)%.json$")
            if n then table.insert(out, n) end
        end
    else
        for k in pairs(self.Mem.__BitConfigs) do
            if k:sub(1, #self.Folder + 1) == self.Folder .. "/" then
                table.insert(out, k:sub(#self.Folder + 2))
            end
        end
    end
    table.sort(out)
    return out
end

function Config:Save(name, data)
    local encoded = HttpService:JSONEncode(data)
    if writefile_fn then
        local ok = pcall(writefile_fn, self:Path(name), encoded)
        if ok then return true end
    end
    self.Mem.__BitConfigs[self.Folder .. "/" .. name] = encoded
    return true
end

function Config:Load(name)
    if isfile_fn and readfile_fn and isfile_fn(self:Path(name)) then
        local ok, raw = pcall(readfile_fn, self:Path(name))
        if ok then
            local ok2, decoded = pcall(HttpService.JSONDecode, HttpService, raw)
            if ok2 then return decoded end
        end
    end
    local raw = self.Mem.__BitConfigs[self.Folder .. "/" .. name]
    if raw then
        local ok, decoded = pcall(HttpService.JSONDecode, HttpService, raw)
        if ok then return decoded end
    end
    return nil
end

function Config:Delete(name)
    if delfile_fn and isfile_fn and isfile_fn(self:Path(name)) then
        pcall(delfile_fn, self:Path(name))
    end
    self.Mem.__BitConfigs[self.Folder .. "/" .. name] = nil
end

------------------------------------------------------------------------
-- NOTIFICATIONS — layered card, animated stripe, accent glow
------------------------------------------------------------------------

local NOTIF_W = 340
local NOTIF_H_MIN = 70

local function ensureNotifRoot()
    if Bit._notifRoot and Bit._notifRoot.Parent then return Bit._notifRoot end
    local sg = Create("ScreenGui", {
        Name           = "BitNotifs",
        ResetOnSpawn   = false,
        IgnoreGuiInset = true,
        ZIndexBehavior = Enum.ZIndexBehavior.Sibling,
        DisplayOrder   = 2147483645,
    })
    safeParent(sg)
    local list = Create("Frame", {
        Parent                 = sg,
        Name                   = "List",
        AnchorPoint            = Vector2.new(1, 0),
        Position               = UDim2.new(1, -20, 0, 20),
        Size                   = UDim2.new(0, NOTIF_W, 1, -40),
        BackgroundTransparency = 1,
    }, {
        ListLayout(12, Enum.HorizontalAlignment.Right, Enum.FillDirection.Vertical),
    })
    Bit._notifRoot = list
    return list
end

function Bit:Notify(opts)
    opts = opts or {}
    local theme = opts.Theme or self._activeTheme or Bit.Themes.Midnight
    local root  = ensureNotifRoot()
    local kind  = opts.Kind or "info"
    local accent = ({
        info    = theme.Accent,
        success = theme.Success,
        warning = theme.Warning,
        danger  = theme.Danger,
        error   = theme.Danger,
    })[kind] or theme.Accent

    local card = Create("Frame", {
        Parent                 = root,
        Name                   = "Notif",
        BackgroundColor3       = theme.Card,
        BorderSizePixel        = 0,
        Size                   = UDim2.new(1, 0, 0, NOTIF_H_MIN),
        AutomaticSize          = Enum.AutomaticSize.Y,
        ClipsDescendants       = true,
        BackgroundTransparency = 1,
    }, {
        Corner(theme.CornerR),
        Stroke(theme.BorderHi, 1, 0.45),
    })
    Shadow(card, theme.ShadowAlpha, 24)

    -- Layered gradient wash
    Create("UIGradient", {
        Parent   = card,
        Color    = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Card),
            ColorSequenceKeypoint.new(1, theme.CardAlt),
        }),
        Rotation = 135,
    })

    -- Accent stripe with glow gradient
    local stripe = Create("Frame", {
        Parent                 = card,
        Name                   = "Stripe",
        BackgroundColor3       = accent,
        BorderSizePixel        = 0,
        Size                   = UDim2.new(0, 3, 1, -18),
        Position               = UDim2.new(0, 10, 0, 9),
        BackgroundTransparency = 1,
    }, {
        Corner(2),
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, accent),
            ColorSequenceKeypoint.new(1, theme.AccentDeep or accent),
        }), 90),
    })

    -- Accent halo (soft glow to the left of stripe)
    local halo = Create("Frame", {
        Parent                 = card,
        BackgroundColor3       = accent,
        BorderSizePixel        = 0,
        Size                   = UDim2.new(0, 40, 1, -20),
        Position               = UDim2.new(0, 6, 0, 10),
        BackgroundTransparency = 0.75,
        ZIndex                 = 1,
    }, { Corner(20) })

    local body = Create("Frame", {
        Parent                 = card,
        BackgroundTransparency = 1,
        Position               = UDim2.new(0, 26, 0, 12),
        Size                   = UDim2.new(1, -40, 1, -24),
        AutomaticSize          = Enum.AutomaticSize.Y,
        ZIndex                 = 2,
    })

    local title = Create("TextLabel", {
        Parent                 = body,
        BackgroundTransparency = 1,
        Font                   = theme.FontBold,
        Text                   = opts.Title or "Notice",
        TextColor3             = theme.TextBright,
        TextSize               = 14,
        TextXAlignment         = Enum.TextXAlignment.Left,
        Size                   = UDim2.new(1, 0, 0, 18),
        TextTransparency       = 1,
    })

    local msg = Create("TextLabel", {
        Parent                 = body,
        BackgroundTransparency = 1,
        Font                   = theme.Font,
        Text                   = opts.Text or "",
        TextColor3             = theme.TextDim,
        TextSize               = 12,
        TextWrapped            = true,
        TextXAlignment         = Enum.TextXAlignment.Left,
        TextYAlignment         = Enum.TextYAlignment.Top,
        Position               = UDim2.new(0, 0, 0, 22),
        Size                   = UDim2.new(1, 0, 0, 30),
        AutomaticSize          = Enum.AutomaticSize.Y,
        TextTransparency       = 1,
    })

    local progress = Create("Frame", {
        Parent                 = card,
        BackgroundColor3       = accent,
        BorderSizePixel        = 0,
        Size                   = UDim2.new(1, 0, 0, 2),
        Position               = UDim2.new(0, 0, 1, -2),
        BackgroundTransparency = 1,
    }, {
        Corner(1),
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, accent),
            ColorSequenceKeypoint.new(1, theme.AccentGlow or accent),
        }), 0),
    })

    -- Slide-in + fade-in
    Tween(card,     NORM, { BackgroundTransparency = 0 })
    Tween(stripe,   NORM, { BackgroundTransparency = 0 })
    Tween(progress, NORM, { BackgroundTransparency = 0 })
    task.delay(0.05, function()
        Tween(title, NORM, { TextTransparency = 0 })
        Tween(msg,   NORM, { TextTransparency = 0 })
    end)

    local duration = opts.Duration or 4
    Tween(progress, TweenInfo.new(duration, Enum.EasingStyle.Linear), {
        Size = UDim2.new(0, 0, 0, 2),
    })

    local dismissed = false
    local function dismiss()
        if dismissed then return end
        dismissed = true
        Tween(card, FAST, {
            BackgroundTransparency = 1,
            Position               = card.Position + UDim2.fromOffset(60, 0),
        })
        Tween(stripe,   FAST, { BackgroundTransparency = 1 })
        Tween(halo,     FAST, { BackgroundTransparency = 1 })
        Tween(progress, FAST, { BackgroundTransparency = 1 })
        Tween(title,    FAST, { TextTransparency = 1 })
        Tween(msg,      FAST, { TextTransparency = 1 })
        task.delay(0.3, function() if card then card:Destroy() end end)
    end
    task.delay(duration, dismiss)

    card.InputBegan:Connect(function(i)
        if i.UserInputType == Enum.UserInputType.MouseButton1
        or i.UserInputType == Enum.UserInputType.Touch then dismiss() end
    end)

    return { Dismiss = dismiss, Frame = card }
end

------------------------------------------------------------------------
-- WINDOW
------------------------------------------------------------------------

local Window = {}
Window.__index = Window

function Bit:CreateWindow(opts)
    return Bit._createWindowImpl(Bit, opts)
end

function Bit._createWindowImpl(_, opts)
    opts = opts or {}
    local theme = Bit.Themes[opts.Theme] or Bit.Themes.Midnight
    Bit._activeTheme = theme

    local size    = opts.Size    or UDim2.fromOffset(780, 520)
    local minSize = opts.MinSize or Vector2.new(620, 420)

    local self = setmetatable({
        Theme       = theme,
        Tabs        = {},
        Elements    = {},
        Flags       = {},
        Themed      = {},
        Opts        = opts,
        Config      = Config.new(opts.Save or "Bit/Default"),
        MinSize     = minSize,
        Toggled     = true,
        _toggleKey  = opts.Toggle,
    }, Window)

    -- ScreenGui root
    local sg = Create("ScreenGui", {
        Name           = "Bit_" .. (opts.Name or "Window"):gsub("%s+", "_"),
        ResetOnSpawn   = false,
        IgnoreGuiInset = true,
        ZIndexBehavior = Enum.ZIndexBehavior.Sibling,
        DisplayOrder   = 2147483644,
    })
    safeParent(sg)
    self.Gui = sg

    -- Root frame
    local root = Create("Frame", {
        Parent           = sg,
        Name             = "Root",
        AnchorPoint      = Vector2.new(0.5, 0.5),
        Position         = UDim2.fromScale(0.5, 0.5),
        Size             = size,
        BackgroundColor3 = theme.Background,
        BorderSizePixel  = 0,
        ClipsDescendants = true,
    }, {
        Corner(theme.CornerR + 4),
        Stroke(theme.BorderHi, 1, 0.4),
    })
    Shadow(root, theme.ShadowAlpha, 40)
    self.Root = root
    table.insert(self.Themed, { obj = root, map = { BackgroundColor3 = "Background" } })

    -- Ambient diagonal gradient wash
    local wash = Create("UIGradient", {
        Parent   = root,
        Color    = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.BackgroundAlt),
            ColorSequenceKeypoint.new(1, theme.Background),
        }),
        Rotation = 135,
    })
    self._wash = wash

    -- Sidebar
    local SIDE_W = 220
    local sidebar = Create("Frame", {
        Parent           = root,
        Name             = "Sidebar",
        BackgroundColor3 = theme.Sidebar,
        BorderSizePixel  = 0,
        Size             = UDim2.new(0, SIDE_W, 1, 0),
    })
    self.Sidebar = sidebar
    table.insert(self.Themed, { obj = sidebar, map = { BackgroundColor3 = "Sidebar" } })

    -- Sidebar gradient wash
    local sideGradient = Create("UIGradient", {
        Parent   = sidebar,
        Color    = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Sidebar),
            ColorSequenceKeypoint.new(1, theme.SidebarAlt),
        }),
        Rotation = 90,
    })
    self._sideGradient = sideGradient

    -- Sidebar right divider (thin accent-tinted line)
    local sideDivider = Create("Frame", {
        Parent           = sidebar,
        BackgroundColor3 = theme.Border,
        BorderSizePixel  = 0,
        Position         = UDim2.new(1, -1, 0, 0),
        Size             = UDim2.new(0, 1, 1, 0),
    }, {
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Border),
            ColorSequenceKeypoint.new(0.5, theme.BorderHi),
            ColorSequenceKeypoint.new(1, theme.Border),
        }), 90),
    })
    table.insert(self.Themed, { obj = sideDivider, map = { BackgroundColor3 = "Border" } })

    -- Sidebar header
    local header = Create("Frame", {
        Parent                 = sidebar,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(0, 0),
        Size                   = UDim2.new(1, 0, 0, 74),
    })

    -- Brand icon: rounded square with layered gradient. If opts.Icon is an
    -- image asset, render that instead of the letter fallback.
    local brandIconResolved = ResolveIcon(opts.Icon)
    local brandIsImage = brandIconResolved and (
        brandIconResolved:sub(1, 4) == "http" or
        brandIconResolved:sub(1, 11) == "rbxassetid:" or
        brandIconResolved:sub(1, 10) == "rbxasset:/"
    )

    local brandIcon = Create("Frame", {
        Parent           = header,
        BackgroundColor3 = theme.Accent,
        BorderSizePixel  = 0,
        Position         = UDim2.fromOffset(18, 20),
        Size             = UDim2.fromOffset(34, 34),
    }, {
        Corner(10),
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.AccentGlow),
            ColorSequenceKeypoint.new(1, theme.AccentDim),
        }), 135),
        Stroke(theme.AccentGlow, 1, 0.5),
    })
    -- Inner highlight (glassy shine)
    Create("Frame", {
        Parent                 = brandIcon,
        BackgroundColor3       = Color3.new(1, 1, 1),
        BackgroundTransparency = 0.85,
        BorderSizePixel        = 0,
        Position               = UDim2.fromOffset(2, 2),
        Size                   = UDim2.new(1, -4, 0.4, 0),
    }, { Corner(8) })

    if brandIsImage then
        Create("ImageLabel", {
            Parent                 = brandIcon,
            BackgroundTransparency = 1,
            AnchorPoint            = Vector2.new(0.5, 0.5),
            Position               = UDim2.fromScale(0.5, 0.5),
            Size                   = UDim2.fromOffset(24, 24),
            Image                  = brandIconResolved,
            ImageColor3            = Color3.new(1, 1, 1),
        })
    else
        Create("TextLabel", {
            Parent                 = brandIcon,
            BackgroundTransparency = 1,
            Size                   = UDim2.fromScale(1, 1),
            Font                   = theme.FontBlack,
            Text                   = (opts.Name or "Bit"):sub(1, 1):upper(),
            TextColor3             = Color3.new(1, 1, 1),
            TextSize               = 17,
        })
    end
    table.insert(self.Themed, { obj = brandIcon, map = { BackgroundColor3 = "Accent" } })

    local title = Create("TextLabel", {
        Parent                 = header,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(64, 18),
        Size                   = UDim2.new(1, -76, 0, 20),
        Font                   = theme.FontBold,
        Text                   = opts.Name or "Window",
        TextColor3             = theme.TextBright,
        TextSize               = 16,
        TextXAlignment         = Enum.TextXAlignment.Left,
    })
    table.insert(self.Themed, { obj = title, map = { TextColor3 = "TextBright" } })
    self._titleLabel = title

    local sub = Create("TextLabel", {
        Parent                 = header,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(64, 38),
        Size                   = UDim2.new(1, -76, 0, 16),
        Font                   = theme.Font,
        Text                   = opts.Sub or "",
        TextColor3             = theme.TextDim,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Left,
    })
    table.insert(self.Themed, { obj = sub, map = { TextColor3 = "TextDim" } })
    self._subLabel = sub

    -- Search bar with focus underline
    local searchBar = Create("Frame", {
        Parent           = sidebar,
        BackgroundColor3 = theme.Field,
        BorderSizePixel  = 0,
        Position         = UDim2.fromOffset(14, 82),
        Size             = UDim2.new(1, -28, 0, 34),
    }, { Corner(theme.CornerS), Stroke(theme.Border, 1, 0.3) })
    table.insert(self.Themed, { obj = searchBar, map = { BackgroundColor3 = "Field" } })

    Create("TextLabel", {
        Parent                 = searchBar,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(12, 0),
        Size                   = UDim2.new(0, 20, 1, 0),
        Font                   = theme.Font,
        Text                   = ICONS.search,
        TextColor3             = theme.TextDim,
        TextSize               = 14,
    })
    local searchBox = Create("TextBox", {
        Parent                 = searchBar,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(36, 0),
        Size                   = UDim2.new(1, -46, 1, 0),
        Font                   = theme.Font,
        PlaceholderText        = "Search",
        PlaceholderColor3      = theme.TextMute,
        Text                   = "",
        TextColor3             = theme.Text,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Left,
        ClearTextOnFocus       = false,
    })
    -- Focus underline
    local searchLine = Create("Frame", {
        Parent           = searchBar,
        BackgroundColor3 = theme.Accent,
        BorderSizePixel  = 0,
        Position         = UDim2.new(0.5, 0, 1, -1),
        AnchorPoint      = Vector2.new(0.5, 0),
        Size             = UDim2.new(0, 0, 0, 1),
    }, { Corner(1) })
    searchBox.Focused:Connect(function()
        Tween(searchLine, NORM, { Size = UDim2.new(1, -8, 0, 1) })
    end)
    searchBox.FocusLost:Connect(function()
        Tween(searchLine, FAST, { Size = UDim2.new(0, 0, 0, 1) })
    end)
    self._searchBox = searchBox


    -- Sidebar tab list scroller
    local tabScroll = Create("ScrollingFrame", {
        Parent                 = sidebar,
        BackgroundTransparency = 1,
        BorderSizePixel        = 0,
        Position               = UDim2.fromOffset(0, 126),
        Size                   = UDim2.new(1, 0, 1, -166),
    })
    StyleScroll(tabScroll, theme)
    tabScroll.ScrollBarThickness = 2
    self._tabScroll = tabScroll

    Create("UIPadding", {
        Parent        = tabScroll,
        PaddingLeft   = UDim.new(0, 12),
        PaddingRight  = UDim.new(0, 12),
        PaddingBottom = UDim.new(0, 8),
    })
    local tabList = ListLayout(4)
    tabList.Parent = tabScroll


    -- Sidebar footer
    local footer = Create("Frame", {
        Parent                 = sidebar,
        BackgroundTransparency = 1,
        Position               = UDim2.new(0, 0, 1, -40),
        Size                   = UDim2.new(1, 0, 0, 40),
    })
    local footTop = Create("Frame", {
        Parent           = footer,
        BackgroundColor3 = theme.Border,
        BorderSizePixel  = 0,
        Size             = UDim2.new(1, -28, 0, 1),
        Position         = UDim2.fromOffset(14, 0),
    })
    table.insert(self.Themed, { obj = footTop, map = { BackgroundColor3 = "Border" } })
    Create("TextLabel", {
        Parent                 = footer,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(14, 0),
        Size                   = UDim2.new(1, -14, 1, 0),
        Font                   = theme.FontMedium,
        Text                   = "Bit " .. Bit.Version,
        TextColor3             = theme.TextGhost,
        TextSize               = 11,
        TextXAlignment         = Enum.TextXAlignment.Left,
    })


    -- Content area
    local content = Create("Frame", {
        Parent                 = root,
        Name                   = "Content",
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(SIDE_W, 0),
        Size                   = UDim2.new(1, -SIDE_W, 1, 0),
    })
    self.Content = content


    -- Top bar
    local top = Create("Frame", {
        Parent                 = content,
        BackgroundTransparency = 1,
        Size                   = UDim2.new(1, 0, 0, 76),
    })
    self._topBar = top

    -- Subtle top divider
    local topDiv = Create("Frame", {
        Parent           = top,
        BackgroundColor3 = theme.Border,
        BorderSizePixel  = 0,
        Position         = UDim2.new(0, 24, 1, -1),
        Size             = UDim2.new(1, -48, 0, 1),
    }, {
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Border),
            ColorSequenceKeypoint.new(0.5, theme.BorderHi),
            ColorSequenceKeypoint.new(1, theme.Border),
        }), 0),
    })
    table.insert(self.Themed, { obj = topDiv, map = { BackgroundColor3 = "Border" } })

    local pageTitle = Create("TextLabel", {
        Parent                 = top,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(28, 16),
        Size                   = UDim2.new(1, -180, 0, 24),
        Font                   = theme.FontBlack,
        Text                   = "",
        TextColor3             = theme.TextBright,
        TextSize               = 20,
        TextXAlignment         = Enum.TextXAlignment.Left,
    })
    table.insert(self.Themed, { obj = pageTitle, map = { TextColor3 = "TextBright" } })
    self._pageTitle = pageTitle

    local pageSub = Create("TextLabel", {
        Parent                 = top,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(28, 44),
        Size                   = UDim2.new(1, -180, 0, 18),
        Font                   = theme.Font,
        Text                   = "",
        TextColor3             = theme.TextDim,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Left,
    })
    table.insert(self.Themed, { obj = pageSub, map = { TextColor3 = "TextDim" } })
    self._pageSub = pageSub

    -- Window controls (close, minimize)
    local function iconBtn(icon, tint)
        local b = Create("TextButton", {
            Parent                 = top,
            BackgroundColor3       = theme.Card,
            BorderSizePixel        = 0,
            Size                   = UDim2.fromOffset(30, 30),
            Font                   = theme.FontBold,
            Text                   = icon,
            TextColor3             = tint or theme.TextDim,
            TextSize               = 14,
            AutoButtonColor        = false,
        }, { Corner(8), Stroke(theme.Border, 1, 0.4) })
        b.MouseEnter:Connect(function() Tween(b, FAST, { BackgroundColor3 = theme.CardHover }) end)
        b.MouseLeave:Connect(function() Tween(b, FAST, { BackgroundColor3 = theme.Card }) end)
        Ripple(b, tint or Color3.new(1, 1, 1))
        return b
    end

    local closeBtn = iconBtn(ICONS.close, theme.Danger)
    closeBtn.Position = UDim2.new(1, -40, 0, 22)
    closeBtn.MouseButton1Click:Connect(function() self:Close() end)

    local minBtn = iconBtn(ICONS.min)
    minBtn.Position = UDim2.new(1, -76, 0, 22)
    minBtn.MouseButton1Click:Connect(function() self:Minimize() end)


    -- Page container
    local pages = Create("Frame", {
        Parent                 = content,
        Name                   = "Pages",
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(0, 76),
        Size                   = UDim2.new(1, 0, 1, -76),
    })
    self.Pages = pages


    -- Resize handle
    local resize = Create("TextButton", {
        Parent                 = root,
        Name                   = "Resize",
        AnchorPoint            = Vector2.new(1, 1),
        Position               = UDim2.new(1, -4, 1, -4),
        Size                   = UDim2.fromOffset(18, 18),
        BackgroundTransparency = 1,
        Text                   = "",
        AutoButtonColor        = false,
        ZIndex                 = 10,
    })
    Create("TextLabel", {
        Parent                 = resize,
        BackgroundTransparency = 1,
        Size                   = UDim2.fromScale(1, 1),
        Font                   = theme.FontBold,
        Text                   = "\u{25E2}",
        TextColor3             = theme.TextGhost,
        TextSize               = 12,
    })
    do
        local resizing, startPos, startSize
        resize.InputBegan:Connect(function(i)
            if i.UserInputType == Enum.UserInputType.MouseButton1
            or i.UserInputType == Enum.UserInputType.Touch then
                resizing  = true
                startPos  = i.Position
                startSize = root.AbsoluteSize
            end
        end)
        UserInputService.InputEnded:Connect(function(i)
            if i.UserInputType == Enum.UserInputType.MouseButton1
            or i.UserInputType == Enum.UserInputType.Touch then
                resizing = false
            end
        end)
        UserInputService.InputChanged:Connect(function(i)
            if not resizing then return end
            if i.UserInputType == Enum.UserInputType.MouseMovement
            or i.UserInputType == Enum.UserInputType.Touch then
                local d = i.Position - startPos
                local newW = math.max(minSize.X, startSize.X + d.X)
                local newH = math.max(minSize.Y, startSize.Y + d.Y)
                root.Size = UDim2.fromOffset(newW, newH)
            end
        end)
    end


    MakeDraggable(top, root)
    MakeDraggable(header, root)


    ----------------------------------------------------------------
    -- Toggle-key binding via ContextActionService.
    -- CAS uses a different input pipeline than UserInputService and
    -- reliably captures keys like RightShift that games hook for
    -- shift-lock. Rebinding is handled through SetToggleKey which
    -- unbinds and re-binds atomically.
    ----------------------------------------------------------------
    self._actionName = "BitToggle_" .. tostring(math.random(1000000, 9999999))
    self:_bindToggleKey(self._toggleKey)

    -- Search filter
    searchBox:GetPropertyChangedSignal("Text"):Connect(function()
        self:_applySearch(searchBox.Text)
    end)


    -- Intro animation (defensive — never lets a tween issue halt construction)
    pcall(function()
        root.Size = UDim2.fromOffset(size.X.Offset * 0.94, size.Y.Offset * 0.94)
        Tween(root, SNAP, { Size = size })
    end)


    -- Blur backdrop (executor may block BlurEffect in some games)
    if opts.Blur ~= false then
        pcall(function()
            local b = GetBlur()
            if b then
                Tween(b, NORM, { Size = theme.BlurSize })
                self._blur = b
            end
        end)
    end


    table.insert(Bit.Windows, self)
    return self
end

------------------------------------------------------------------------
-- WINDOW METHODS
------------------------------------------------------------------------

function Window:SetTitle(title, sub)
    if title then self._titleLabel.Text = title end
    if sub   then self._subLabel.Text   = sub   end
end

function Window:SetPageTitle(title, sub)
    self._pageTitle.Text = title or ""
    self._pageSub.Text   = sub or ""
end

function Window:_bindToggleKey(k)
    if not self._actionName then return end
    -- Always unbind first — safe even if not currently bound.
    pcall(function() ContextActionService:UnbindAction(self._actionName) end)
    if not k or typeof(k) ~= "EnumItem" then return end
    local ok, err = pcall(function()
        ContextActionService:BindActionAtPriority(
            self._actionName,
            function(_, state)
                if state ~= Enum.UserInputState.Begin then
                    return Enum.ContextActionResult.Pass
                end
                if UserInputService:GetFocusedTextBox() then
                    return Enum.ContextActionResult.Pass
                end
                self:Toggle()
                return Enum.ContextActionResult.Sink
            end,
            false,
            3000,  -- High priority — above most game input handlers
            k
        )
    end)
    if not ok then
        -- CAS blocked in this environment. Fall back to UserInputService.
        if self._toggleFallback then self._toggleFallback:Disconnect() end
        self._toggleFallback = UserInputService.InputBegan:Connect(function(i)
            if UserInputService:GetFocusedTextBox() then return end
            if i.KeyCode == k then self:Toggle() end
        end)
    end
end

function Window:SetToggleKey(k)
    if typeof(k) ~= "EnumItem" then return end
    self._toggleKey = k
    if self.Opts then self.Opts.Toggle = k end
    self:_bindToggleKey(k)
end

function Window:Toggle(state)
    if state == nil then state = not self.Toggled end
    self.Toggled = state
    self.Root.Visible = true
    if state then
        Tween(self.Root, SNAP, { Size = self.Opts.Size or self.Root.Size })
        Tween(self.Root, NORM, { BackgroundTransparency = 0 })
        if self._blur then Tween(self._blur, NORM, { Size = self.Theme.BlurSize }) end
    else
        Tween(self.Root, NORM, { BackgroundTransparency = 1 })
        Tween(self.Root, FAST, {
            Size = UDim2.fromOffset(self.Root.AbsoluteSize.X * 0.94, self.Root.AbsoluteSize.Y * 0.94)
        })
        if self._blur then Tween(self._blur, NORM, { Size = 0 }) end
        task.delay(0.3, function() if not self.Toggled then self.Root.Visible = false end end)
    end
end

function Window:Minimize() self:Toggle(false) end

function Window:Close()
    if self._actionName then
        pcall(function() ContextActionService:UnbindAction(self._actionName) end)
    end
    if self._toggleFallback then
        pcall(function() self._toggleFallback:Disconnect() end)
        self._toggleFallback = nil
    end
    if self._blur then Tween(self._blur, NORM, { Size = 0 }) end
    Tween(self.Root, NORM, { BackgroundTransparency = 1 })
    task.delay(0.3, function() self.Gui:Destroy() end)
    for i, w in ipairs(Bit.Windows) do
        if w == self then table.remove(Bit.Windows, i); break end
    end
end

function Window:Destroy()
    -- Unbind the toggle hooks so the interface keybind stops firing.
    if self._actionName then
        pcall(function() ContextActionService:UnbindAction(self._actionName) end)
        self._actionName = nil
    end
    if self._toggleFallback then
        pcall(function() self._toggleFallback:Disconnect() end)
        self._toggleFallback = nil
    end
    if self._blur then pcall(function() self._blur:Destroy() end); self._blur = nil end
    -- Kill the HUD watermark (FPS/Ping panel) and its render loop.
    if self._watermark then pcall(function() self._watermark:Destroy() end); self._watermark = nil end
    for i, w in ipairs(Bit.Windows) do
        if w == self then table.remove(Bit.Windows, i); break end
    end
    if self.Gui then pcall(function() self.Gui:Destroy() end); self.Gui = nil end
    -- Nuke everything else the script created: all loops, the keybind bar,
    -- ESP drawings/highlights, notifications — the whole footprint.
    if Bit.Unload then Bit:Unload() end
end

-- Top-most overlay layer inside the window's ScreenGui. Dropdown popovers are
-- portaled here so they render above every section instead of being painted
-- over by later features (Sibling ZIndex only orders within a parent, so a
-- popover parented to its own row always loses to the rows that follow it).
function Window:_getOverlay()
    if self._overlay and self._overlay.Parent then return self._overlay end
    self._overlay = Create("Frame", {
        Parent                 = self.Gui,
        Name                   = "Overlay",
        BackgroundTransparency = 1,
        Size                   = UDim2.fromScale(1, 1),
        ZIndex                 = 1000,
    })
    return self._overlay
end

function Window:Notify(opts)
    opts = opts or {}
    opts.Theme = self.Theme
    return Bit:Notify(opts)
end

function Window:SetTheme(name)
    local theme = Bit.Themes[name]
    if not theme then return end
    self.Theme = theme
    Bit._activeTheme = theme
    for _, entry in ipairs(self.Themed) do
        for prop, key in pairs(entry.map) do
            if theme[key] ~= nil then
                pcall(function() Tween(entry.obj, NORM, { [prop] = theme[key] }) end)
            end
        end
    end
    if self._wash then
        self._wash.Color = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.BackgroundAlt),
            ColorSequenceKeypoint.new(1, theme.Background),
        })
    end
    if self._sideGradient then
        self._sideGradient.Color = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Sidebar),
            ColorSequenceKeypoint.new(1, theme.SidebarAlt),
        })
    end
    for _, tab in ipairs(self.Tabs) do tab:_repaint(theme) end
    if self._blur then self._blur.Size = theme.BlurSize end
    if self._watermark then self._watermark:_repaint(theme) end
end

function Window:_applySearch(query)
    query = (query or ""):lower()
    for _, tab in ipairs(self.Tabs) do
        local anyMatch = false
        for _, section in ipairs(tab.Sections) do
            local sectionMatch = false
            for _, el in ipairs(section.Elements) do
                local text = (el.Name or ""):lower() .. " " .. (el.Description or ""):lower()
                local hit = query == "" or text:find(query, 1, true) ~= nil
                el.Root.Visible = hit
                if hit then sectionMatch = true end
            end
            section.Root.Visible = sectionMatch or query == ""
            if sectionMatch then anyMatch = true end
        end
        tab.Button.Visible = anyMatch or query == ""
    end
end

------------------------------------------------------------------------
-- WATERMARK / HUD PANEL
------------------------------------------------------------------------

local Watermark = {}
Watermark.__index = Watermark

function Window:AddWatermark(opts)
    opts = opts or {}
    local theme = self.Theme
    local wm = setmetatable({ Window = self, Theme = theme, Rows = {}, Themed = {} }, Watermark)

    local sg = Create("ScreenGui", {
        Name           = "BitWatermark",
        ResetOnSpawn   = false,
        IgnoreGuiInset = true,
        ZIndexBehavior = Enum.ZIndexBehavior.Sibling,
        DisplayOrder   = 2147483643,
    })
    safeParent(sg)
    wm.Gui = sg

    local root = Create("Frame", {
        Parent           = sg,
        Position         = opts.Position or UDim2.fromOffset(24, 24),
        Size             = UDim2.fromOffset(opts.Width or 230, 44),
        AutomaticSize    = Enum.AutomaticSize.Y,
        BackgroundColor3 = theme.Card,
        BorderSizePixel  = 0,
    }, { Corner(theme.CornerR), Stroke(theme.BorderHi, 1, 0.4) })
    Shadow(root, theme.ShadowAlpha, 24)
    wm.Root = root
    table.insert(wm.Themed, { obj = root, map = { BackgroundColor3 = "Card" } })

    -- Layered gradient
    Create("UIGradient", {
        Parent = root,
        Color  = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Card),
            ColorSequenceKeypoint.new(1, theme.CardAlt),
        }),
        Rotation = 135,
    })

    -- Accent top edge (breathing)
    local accentEdge = Create("Frame", {
        Parent           = root,
        BackgroundColor3 = theme.Accent,
        BorderSizePixel  = 0,
        Position         = UDim2.fromOffset(10, 0),
        Size             = UDim2.new(1, -20, 0, 2),
    }, {
        Corner(1),
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.AccentDim),
            ColorSequenceKeypoint.new(0.5, theme.AccentGlow),
            ColorSequenceKeypoint.new(1, theme.AccentDim),
        }), 0),
    })
    table.insert(wm.Themed, { obj = accentEdge, map = { BackgroundColor3 = "Accent" } })

    -- Breathing pulse loop on the edge
    task.spawn(function()
        while root.Parent do
            Tween(accentEdge, TweenInfo.new(1.6, Enum.EasingStyle.Sine, Enum.EasingDirection.InOut),
                { BackgroundTransparency = 0.4 })
            task.wait(1.7)
            Tween(accentEdge, TweenInfo.new(1.6, Enum.EasingStyle.Sine, Enum.EasingDirection.InOut),
                { BackgroundTransparency = 0 })
            task.wait(1.7)
        end
    end)

    Create("UIPadding", {
        Parent        = root,
        PaddingTop    = UDim.new(0, 14),
        PaddingBottom = UDim.new(0, 12),
        PaddingLeft   = UDim.new(0, 14),
        PaddingRight  = UDim.new(0, 14),
    })
    Create("UIListLayout", {
        Parent  = root,
        Padding = UDim.new(0, 5),
    })

    -- Title
    local head = Create("Frame", {
        Parent                 = root,
        BackgroundTransparency = 1,
        Size                   = UDim2.new(1, 0, 0, 20),
        LayoutOrder            = 1,
    })
    Create("TextLabel", {
        Parent                 = head,
        BackgroundTransparency = 1,
        Font                   = theme.FontBlack,
        Text                   = opts.Title or (self.Opts.Name or "Bit"),
        TextColor3             = theme.TextBright,
        TextSize               = 14,
        TextXAlignment         = Enum.TextXAlignment.Left,
        Size                   = UDim2.new(1, 0, 1, 0),
    })
    MakeDraggable(head, root)

    wm._conns = {}

    if opts.ShowFPS ~= false then
        wm:AddRow("FPS", "0")
        wm._conns[#wm._conns + 1] = RunService.RenderStepped:Connect(function(dt)
            if not wm.Root or not wm.Root.Parent then return end
            local fps = math.floor(1 / dt)
            wm:SetRow("FPS", tostring(fps))
        end)
    end
    if opts.ShowPing then
        wm:AddRow("Ping", "0ms")
        task.spawn(function()
            while wm.Root.Parent do
                local ok, val = pcall(function() return Stats.Network.ServerStatsItem["Data Ping"]:GetValue() end)
                if ok then wm:SetRow("Ping", math.floor(val) .. "ms") end
                task.wait(1)
            end
        end)
    end
    if opts.ShowTime then
        wm:AddRow("Time", "--:--:--")
        task.spawn(function()
            while wm.Root.Parent do
                wm:SetRow("Time", os.date("%H:%M:%S"))
                task.wait(1)
            end
        end)
    end

    if opts.Rows then
        for _, r in ipairs(opts.Rows) do
            wm:AddRow(r[1], r[2] or "")
        end
    end

    self._watermark = wm
    return wm
end

function Watermark:AddRow(label, value)
    self._rowCount = (self._rowCount or 0) + 1
    local row = Create("Frame", {
        Parent                 = self.Root,
        BackgroundTransparency = 1,
        Size                   = UDim2.new(1, 0, 0, 16),
        LayoutOrder            = self._rowCount + 1,
    })
    local left = Create("TextLabel", {
        Parent                 = row,
        BackgroundTransparency = 1,
        Font                   = self.Theme.FontMedium,
        Text                   = label,
        TextColor3             = self.Theme.TextDim,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Left,
        Size                   = UDim2.new(0.5, 0, 1, 0),
    })
    local right = Create("TextLabel", {
        Parent                 = row,
        BackgroundTransparency = 1,
        Font                   = self.Theme.FontMono,
        Text                   = value or "",
        TextColor3             = self.Theme.Accent,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Right,
        Position               = UDim2.new(0.5, 0, 0, 0),
        Size                   = UDim2.new(0.5, 0, 1, 0),
    })
    self.Rows[label] = { row = row, left = left, right = right }
    table.insert(self.Themed, { obj = left,  map = { TextColor3 = "TextDim" } })
    table.insert(self.Themed, { obj = right, map = { TextColor3 = "Accent" } })
end

function Watermark:SetRow(label, value)
    local r = self.Rows[label]
    if r then r.right.Text = tostring(value) end
end

function Watermark:_repaint(theme)
    self.Theme = theme
    for _, entry in ipairs(self.Themed) do
        for prop, key in pairs(entry.map) do
            pcall(function() Tween(entry.obj, NORM, { [prop] = theme[key] }) end)
        end
    end
end

function Watermark:Destroy()
    if self._conns then
        for _, c in ipairs(self._conns) do pcall(function() c:Disconnect() end) end
        self._conns = {}
    end
    if self.Gui then pcall(function() self.Gui:Destroy() end) end
    self.Gui = nil
end

------------------------------------------------------------------------
-- TAB — chip icon + animated selection indicator
------------------------------------------------------------------------

local Tab = {}
Tab.__index = Tab

function Window:AddTab(opts)
    opts = opts or {}
    local theme = self.Theme
    local tab = setmetatable({
        Window      = self,
        Theme       = theme,
        Name        = opts.Name or "Tab",
        Description = opts.Description or "",
        Icon        = ResolveIcon(opts.Icon),
        Sections    = {},
        Themed      = {},
    }, Tab)

    -- Sidebar button (chip-style with icon square)
    local btn = Create("TextButton", {
        Parent                 = self._tabScroll,
        BackgroundColor3       = theme.Sidebar,
        BackgroundTransparency = 1,
        BorderSizePixel        = 0,
        Size                   = UDim2.new(1, 0, 0, 42),
        Font                   = theme.Font,
        Text                   = "",
        AutoButtonColor        = false,
        ClipsDescendants       = true,
        LayoutOrder            = #self.Tabs + 1,
    }, { Corner(theme.CornerS) })
    tab.Button = btn

    -- Icon chip (rounded square with the glyph inside)
    local iconChip = Create("Frame", {
        Parent           = btn,
        BackgroundColor3 = theme.Field,
        BorderSizePixel  = 0,
        Position         = UDim2.fromOffset(8, 8),
        Size             = UDim2.fromOffset(26, 26),
    }, { Corner(7), Stroke(theme.Border, 1, 0.4) })
    tab._iconChip = iconChip
    table.insert(tab.Themed, { obj = iconChip, map = { BackgroundColor3 = "Field" } })

    local iconLabel
    if tab.Icon then
        if tab.Icon:sub(1, 4) == "http" or tab.Icon:sub(1, 11) == "rbxassetid:" then
            iconLabel = Create("ImageLabel", {
                Parent                 = iconChip,
                BackgroundTransparency = 1,
                Position               = UDim2.fromOffset(3, 3),
                Size                   = UDim2.fromOffset(20, 20),
                Image                  = tab.Icon,
                ImageColor3            = theme.TextDim,
            })
        else
            iconLabel = Create("TextLabel", {
                Parent                 = iconChip,
                BackgroundTransparency = 1,
                Size                   = UDim2.fromScale(1, 1),
                Font                   = theme.FontBold,
                Text                   = tab.Icon,
                TextColor3             = theme.TextDim,
                TextSize               = 14,
            })
        end
    end
    tab._iconLabel = iconLabel

    local label = Create("TextLabel", {
        Parent                 = btn,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(44, 0),
        Size                   = UDim2.new(1, -56, 1, 0),
        Font                   = theme.FontMedium,
        Text                   = tab.Name,
        TextColor3             = theme.TextDim,
        TextSize               = 13,
        TextXAlignment         = Enum.TextXAlignment.Left,
    })
    tab._label = label

    -- Active indicator (vertical accent bar with glow)
    local indicator = Create("Frame", {
        Parent                 = btn,
        BackgroundColor3       = theme.Accent,
        BorderSizePixel        = 0,
        Position               = UDim2.fromOffset(0, 10),
        Size                   = UDim2.fromOffset(3, 22),
        BackgroundTransparency = 1,
        AnchorPoint            = Vector2.new(0, 0),
    }, {
        Corner(2),
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.AccentGlow),
            ColorSequenceKeypoint.new(1, theme.AccentDim),
        }), 90),
    })
    tab._indicator = indicator

    -- Page frame
    local page = Create("ScrollingFrame", {
        Parent                 = self.Pages,
        BackgroundTransparency = 1,
        BorderSizePixel        = 0,
        Position               = UDim2.fromOffset(0, 0),
        Size                   = UDim2.fromScale(1, 1),
        Visible                = false,
    })
    StyleScroll(page, theme)
    Create("UIPadding", {
        Parent        = page,
        PaddingTop    = UDim.new(0, 4),
        PaddingLeft   = UDim.new(0, 28),
        PaddingRight  = UDim.new(0, 28),
        PaddingBottom = UDim.new(0, 28),
    })
    local layout = ListLayout(14)
    layout.Parent = page
    tab.Page = page

    btn.MouseEnter:Connect(function()
        if self.ActiveTab ~= tab then
            Tween(btn,      FAST, { BackgroundTransparency = 0.85, BackgroundColor3 = theme.CardHover })
            Tween(label,    FAST, { TextColor3 = theme.Text })
            Tween(iconChip, FAST, { BackgroundColor3 = theme.CardAlt })
        end
    end)
    btn.MouseLeave:Connect(function()
        if self.ActiveTab ~= tab then
            Tween(btn,      FAST, { BackgroundTransparency = 1 })
            Tween(label,    FAST, { TextColor3 = theme.TextDim })
            Tween(iconChip, FAST, { BackgroundColor3 = theme.Field })
        end
    end)
    btn.MouseButton1Click:Connect(function() self:SelectTab(tab) end)
    Ripple(btn, theme.Accent, 0.2)

    function tab:_repaint(t)
        tab.Theme = t
        indicator.BackgroundColor3 = t.Accent
        if iconLabel then
            if iconLabel:IsA("ImageLabel") then
                iconLabel.ImageColor3 = (self.Window.ActiveTab == tab) and t.TextBright or t.TextDim
            else
                iconLabel.TextColor3 = (self.Window.ActiveTab == tab) and t.TextBright or t.TextDim
            end
        end
        label.TextColor3 = (self.Window.ActiveTab == tab) and t.TextBright or t.TextDim
        iconChip.BackgroundColor3 = (self.Window.ActiveTab == tab) and t.Accent or t.Field
        for _, entry in ipairs(tab.Themed) do
            for prop, key in pairs(entry.map) do
                pcall(function() Tween(entry.obj, NORM, { [prop] = t[key] }) end)
            end
        end
        for _, s in ipairs(tab.Sections) do s:_repaint(t) end
    end

    table.insert(self.Tabs, tab)
    if not self.ActiveTab then self:SelectTab(tab) end
    return tab
end

function Window:SelectTab(tab)
    local theme = self.Theme
    if self.ActiveTab == tab then return end
    if self.ActiveTab then
        local a = self.ActiveTab
        Tween(a.Button,    FAST, { BackgroundTransparency = 1 })
        Tween(a._label,    FAST, { TextColor3 = theme.TextDim })
        Tween(a._iconChip, FAST, { BackgroundColor3 = theme.Field })
        if a._iconLabel then
            if a._iconLabel:IsA("ImageLabel") then
                Tween(a._iconLabel, FAST, { ImageColor3 = theme.TextDim })
            else
                Tween(a._iconLabel, FAST, { TextColor3 = theme.TextDim })
            end
        end
        Tween(a._indicator, FAST, { BackgroundTransparency = 1, Size = UDim2.fromOffset(3, 8) })
        a.Page.Visible = false
    end
    self.ActiveTab = tab
    tab.Page.Visible = true
    Tween(tab.Button, FAST, { BackgroundTransparency = 0.88, BackgroundColor3 = theme.CardHover })
    Tween(tab._label, FAST, { TextColor3 = theme.TextBright })
    Tween(tab._iconChip, NORM, { BackgroundColor3 = theme.Accent })
    if tab._iconLabel then
        if tab._iconLabel:IsA("ImageLabel") then
            Tween(tab._iconLabel, FAST, { ImageColor3 = theme.TextBright })
        else
            Tween(tab._iconLabel, FAST, { TextColor3 = Color3.new(1, 1, 1) })
        end
    end
    -- Animate indicator: start small, expand to full height
    tab._indicator.Size = UDim2.fromOffset(3, 8)
    tab._indicator.BackgroundTransparency = 0
    Tween(tab._indicator, SNAP, { Size = UDim2.fromOffset(3, 26), Position = UDim2.fromOffset(0, 8) })

    self:SetPageTitle(tab.Name, tab.Description)

    -- Slide-in animation for page content
    tab.Page.CanvasPosition = Vector2.new(0, 0)
    for i, sec in ipairs(tab.Sections) do
        local orig = sec.Root.Position
        sec.Root.Position = orig + UDim2.fromOffset(20, 0)
        task.delay(i * 0.03, function()
            Tween(sec.Root, GLIDE, { Position = orig })
        end)
    end
end

------------------------------------------------------------------------
-- SECTION — refined card with accent header bar
------------------------------------------------------------------------

local Section = {}
Section.__index = Section

function Tab:AddSection(name, opts)
    opts = opts or {}
    local theme = self.Theme
    local section = setmetatable({
        Name        = name,
        Description = opts.Description or "",
        Icon        = ResolveIcon(opts.Icon),
        Tab         = self,
        Elements    = {},
        Themed      = {},
    }, Section)

    local card = Create("Frame", {
        Parent           = self.Page,
        BackgroundColor3 = theme.Card,
        BorderSizePixel  = 0,
        Size             = UDim2.new(1, 0, 0, 60),
        AutomaticSize    = Enum.AutomaticSize.Y,
        ClipsDescendants = false,
    }, { Corner(theme.CornerR), Stroke(theme.Border, 1, 0.5) })
    section.Root = card
    table.insert(section.Themed, { obj = card, map = { BackgroundColor3 = "Card" } })

    -- Subtle diagonal gradient for depth
    Create("UIGradient", {
        Parent = card,
        Color  = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Card),
            ColorSequenceKeypoint.new(1, theme.CardAlt),
        }),
        Rotation = 135,
    })

    Create("UIPadding", {
        Parent        = card,
        PaddingTop    = UDim.new(0, 16),
        PaddingBottom = UDim.new(0, 16),
        PaddingLeft   = UDim.new(0, 16),
        PaddingRight  = UDim.new(0, 16),
    })
    Create("UIListLayout", {
        Parent  = card,
        Padding = UDim.new(0, 10),
    })

    -- Header row
    local header = Create("Frame", {
        Parent                 = card,
        BackgroundTransparency = 1,
        Size                   = UDim2.new(1, 0, 0, 22),
        LayoutOrder            = 0,
    })
    local titleX = 0
    if section.Icon then
        local iconBox = Create("Frame", {
            Parent                 = header,
            BackgroundColor3       = theme.Accent,
            BorderSizePixel        = 0,
            Size                   = UDim2.fromOffset(22, 22),
        }, {
            Corner(6),
            Gradient(ColorSequence.new({
                ColorSequenceKeypoint.new(0, theme.AccentGlow),
                ColorSequenceKeypoint.new(1, theme.AccentDim),
            }), 135),
        })
        if section.Icon:sub(1, 4) == "http" or section.Icon:sub(1, 11) == "rbxassetid:" then
            Create("ImageLabel", {
                Parent = iconBox, BackgroundTransparency = 1,
                Position = UDim2.fromOffset(3, 3), Size = UDim2.fromOffset(16, 16),
                Image = section.Icon, ImageColor3 = Color3.new(1, 1, 1),
            })
        else
            Create("TextLabel", {
                Parent = iconBox, BackgroundTransparency = 1,
                Size = UDim2.fromScale(1, 1), Font = theme.FontBold,
                Text = section.Icon, TextColor3 = Color3.new(1, 1, 1), TextSize = 12,
            })
        end
        table.insert(section.Themed, { obj = iconBox, map = { BackgroundColor3 = "Accent" } })
        titleX = 30
    end

    local title = Create("TextLabel", {
        Parent                 = header,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(titleX, 0),
        Size                   = UDim2.new(1, -titleX, 0, 22),
        Font                   = theme.FontBold,
        Text                   = name,
        TextColor3             = theme.TextBright,
        TextSize               = 14,
        TextXAlignment         = Enum.TextXAlignment.Left,
    })
    table.insert(section.Themed, { obj = title, map = { TextColor3 = "TextBright" } })

    if section.Description ~= "" then
        local desc = Create("TextLabel", {
            Parent                 = card,
            BackgroundTransparency = 1,
            Size                   = UDim2.new(1, 0, 0, 16),
            Font                   = theme.Font,
            Text                   = section.Description,
            TextColor3             = theme.TextDim,
            TextSize               = 12,
            TextXAlignment         = Enum.TextXAlignment.Left,
            LayoutOrder            = 1,
        })
        table.insert(section.Themed, { obj = desc, map = { TextColor3 = "TextDim" } })
    end

    -- Thin accent divider under header
    local divider = Create("Frame", {
        Parent           = card,
        BackgroundColor3 = theme.Border,
        BorderSizePixel  = 0,
        Size             = UDim2.new(1, 0, 0, 1),
        LayoutOrder      = 2,
    }, {
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Border),
            ColorSequenceKeypoint.new(0.15, theme.BorderHi),
            ColorSequenceKeypoint.new(0.85, theme.BorderHi),
            ColorSequenceKeypoint.new(1, theme.Border),
        }), 0),
    })
    table.insert(section.Themed, { obj = divider, map = { BackgroundColor3 = "Border" } })

    function section:_repaint(t)
        for _, entry in ipairs(self.Themed) do
            for prop, key in pairs(entry.map) do
                pcall(function() Tween(entry.obj, NORM, { [prop] = t[key] }) end)
            end
        end
        for _, el in ipairs(self.Elements) do
            if el._repaint then el:_repaint(t) end
        end
    end

    table.insert(self.Sections, section)
    return section
end

------------------------------------------------------------------------
-- ELEMENT BASE ROW
------------------------------------------------------------------------

local function BaseRow(section, opts, height)
    local theme = section.Tab.Theme
    local row = Create("Frame", {
        Parent           = section.Root,
        BackgroundColor3 = theme.Field,
        BorderSizePixel  = 0,
        Size             = UDim2.new(1, 0, 0, height or 44),
        LayoutOrder      = #section.Elements + 3,
    }, { Corner(theme.CornerS), Stroke(theme.Border, 1, 0.55) })

    -- Subtle field gradient
    Create("UIGradient", {
        Parent = row,
        Color  = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Field),
            ColorSequenceKeypoint.new(1, theme.FieldAlt),
        }),
        Rotation = 135,
    })

    Create("UIPadding", {
        Parent      = row,
        PaddingLeft = UDim.new(0, 14), PaddingRight = UDim.new(0, 14),
    })

    local label = Create("TextLabel", {
        Parent                 = row,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(0, 0),
        Size                   = UDim2.new(0.6, 0, 1, 0),
        Font                   = theme.FontMedium,
        Text                   = opts.Name or "",
        TextColor3             = theme.Text,
        TextSize               = 13,
        TextXAlignment         = Enum.TextXAlignment.Left,
        TextYAlignment         = Enum.TextYAlignment.Center,
    })

    return row, label
end

------------------------------------------------------------------------
-- BUTTON — dual-stop gradient, hover glow, shine sweep
------------------------------------------------------------------------

function Section:AddButton(opts)
    opts = opts or {}
    local theme = self.Tab.Theme
    local el = {
        Name        = opts.Name or "Button",
        Description = opts.Description or "",
        Section     = self,
    }
    local row, label = BaseRow(self, opts, 46)
    el.Root = row

    local btn = Create("TextButton", {
        Parent                 = row,
        BackgroundColor3       = theme.Accent,
        BorderSizePixel        = 0,
        AnchorPoint            = Vector2.new(1, 0.5),
        Position               = UDim2.new(1, 0, 0.5, 0),
        Size                   = UDim2.fromOffset(104, 30),
        Font                   = theme.FontBold,
        Text                   = opts.ButtonText or "Run",
        TextColor3             = Color3.new(1, 1, 1),
        TextSize               = 12,
        AutoButtonColor        = false,
        ClipsDescendants       = true,
    }, {
        Corner(theme.CornerS),
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.AccentGlow),
            ColorSequenceKeypoint.new(1, theme.AccentDim),
        }), 90),
        Stroke(theme.AccentGlow, 1, 0.6),
    })

    -- Hover shine sweep (moves left→right on hover)
    local shine = Create("Frame", {
        Parent                 = btn,
        BackgroundColor3       = Color3.new(1, 1, 1),
        BorderSizePixel        = 0,
        BackgroundTransparency = 0.85,
        Size                   = UDim2.new(0, 30, 1, 20),
        Position               = UDim2.new(0, -50, 0, -10),
        Rotation               = 20,
        Visible                = false,
    })

    btn.MouseEnter:Connect(function()
        Tween(btn, FAST, { Size = UDim2.fromOffset(108, 30) })
        shine.Visible = true
        shine.Position = UDim2.new(0, -50, 0, -10)
        Tween(shine, TweenInfo.new(0.5, Enum.EasingStyle.Quart, Enum.EasingDirection.Out),
            { Position = UDim2.new(1, 30, 0, -10) })
        task.delay(0.55, function() shine.Visible = false end)
    end)
    btn.MouseLeave:Connect(function()
        Tween(btn, FAST, { Size = UDim2.fromOffset(104, 30) })
    end)
    btn.MouseButton1Click:Connect(function()
        if opts.Callback then task.spawn(opts.Callback) end
    end)
    Ripple(btn, Color3.new(1, 1, 1), 0.35)

    function el:_repaint(t)
        row.BackgroundColor3 = t.Field
        label.TextColor3     = t.Text
        btn.BackgroundColor3 = t.Accent
    end

    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- TOGGLE — bigger switch with glowing knob dot
------------------------------------------------------------------------

function Section:AddToggle(opts)
    opts = opts or {}
    local theme = self.Tab.Theme
    local state = opts.Default or false
    local el = {
        Name        = opts.Name or "Toggle",
        Description = opts.Description or "",
        Section     = self,
        Flag        = opts.Flag,
    }
    local row, label = BaseRow(self, opts, 46)
    el.Root = row

    local switch = Create("Frame", {
        Parent                 = row,
        AnchorPoint            = Vector2.new(1, 0.5),
        Position               = UDim2.new(1, 0, 0.5, 0),
        Size                   = UDim2.fromOffset(42, 22),
        BackgroundColor3       = theme.Card,
        BorderSizePixel        = 0,
    }, { Corner(11), Stroke(theme.Border, 1, 0.4) })

    local knob = Create("Frame", {
        Parent           = switch,
        BackgroundColor3 = theme.TextDim,
        BorderSizePixel  = 0,
        Size             = UDim2.fromOffset(16, 16),
        Position         = UDim2.fromOffset(3, 3),
    }, { Corner(8) })

    -- Inner dot on knob (visible when on)
    local knobDot = Create("Frame", {
        Parent                 = knob,
        BackgroundColor3       = theme.Accent,
        BorderSizePixel        = 0,
        AnchorPoint            = Vector2.new(0.5, 0.5),
        Position               = UDim2.fromScale(0.5, 0.5),
        Size                   = UDim2.fromOffset(0, 0),
    }, { Corner(3) })

    local hit = Create("TextButton", {
        Parent = switch, Size = UDim2.fromScale(1, 1),
        BackgroundTransparency = 1, Text = "", AutoButtonColor = false,
    })

    local function apply(v, silent)
        state = v
        if v then
            Tween(switch, FAST, { BackgroundColor3 = theme.Accent })
            Tween(knob,   FAST, {
                Position         = UDim2.fromOffset(23, 3),
                BackgroundColor3 = Color3.new(1, 1, 1),
            })
            Tween(knobDot, FAST, { Size = UDim2.fromOffset(6, 6) })
        else
            Tween(switch, FAST, { BackgroundColor3 = theme.Card })
            Tween(knob,   FAST, {
                Position         = UDim2.fromOffset(3, 3),
                BackgroundColor3 = theme.TextDim,
            })
            Tween(knobDot, FAST, { Size = UDim2.fromOffset(0, 0) })
        end
        if el.Flag then Bit.Flags[el.Flag] = v end
        if opts.Callback and not silent then task.spawn(opts.Callback, v) end
    end

    hit.MouseButton1Click:Connect(function() apply(not state) end)
    apply(state, true)

    function el:Set(v) apply(v) end
    function el:Get() return state end
    function el:_repaint(t)
        row.BackgroundColor3    = t.Field
        label.TextColor3        = t.Text
        switch.BackgroundColor3 = state and t.Accent or t.Card
        knob.BackgroundColor3   = state and Color3.new(1, 1, 1) or t.TextDim
        knobDot.BackgroundColor3 = t.Accent
    end

    if el.Flag then Bit.Flags[el.Flag] = state end
    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- SLIDER — thicker track, gradient fill, double-ring knob
------------------------------------------------------------------------

function Section:AddSlider(opts)
    opts = opts or {}
    local theme  = self.Tab.Theme
    local min    = opts.Min or 0
    local max    = opts.Max or 100
    local step   = opts.Step or 1
    local prec   = opts.Precision or 0
    local suffix = opts.Suffix or ""
    local value  = math.clamp(opts.Default or min, min, max)

    local el = {
        Name        = opts.Name or "Slider",
        Description = opts.Description or "",
        Section     = self,
        Flag        = opts.Flag,
    }
    local row, label = BaseRow(self, opts, 60)
    el.Root = row

    local valueLabel = Create("TextLabel", {
        Parent                 = row,
        BackgroundTransparency = 1,
        AnchorPoint            = Vector2.new(1, 0),
        Position               = UDim2.new(1, 0, 0, 10),
        Size                   = UDim2.fromOffset(90, 18),
        Font                   = theme.FontMono,
        Text                   = "",
        TextColor3             = theme.Accent,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Right,
    })
    label.Size          = UDim2.new(1, -100, 0, 20)
    label.TextYAlignment = Enum.TextYAlignment.Top
    label.AnchorPoint   = Vector2.new(0, 0)
    label.Position     = UDim2.fromOffset(0, 10)

    local track = Create("Frame", {
        Parent           = row,
        BackgroundColor3 = theme.Card,
        BorderSizePixel  = 0,
        Position         = UDim2.new(0, 0, 1, -20),
        Size             = UDim2.new(1, 0, 0, 6),
    }, { Corner(3), Stroke(theme.Border, 1, 0.5) })

    local fill = Create("Frame", {
        Parent           = track,
        BackgroundColor3 = theme.Accent,
        BorderSizePixel  = 0,
        Size             = UDim2.new(0, 0, 1, 0),
    }, {
        Corner(3),
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.AccentDeep or theme.AccentDim),
            ColorSequenceKeypoint.new(1, theme.AccentGlow),
        }), 0),
    })

    -- Outer ring
    local knobOuter = Create("Frame", {
        Parent                 = track,
        BackgroundColor3       = theme.Accent,
        BorderSizePixel        = 0,
        AnchorPoint            = Vector2.new(0.5, 0.5),
        Position               = UDim2.new(0, 0, 0.5, 0),
        Size                   = UDim2.fromOffset(18, 18),
        BackgroundTransparency = 0.7,
        ZIndex                 = 2,
    }, { Corner(9) })

    -- Inner knob
    local knob = Create("Frame", {
        Parent           = knobOuter,
        BackgroundColor3 = Color3.new(1, 1, 1),
        BorderSizePixel  = 0,
        AnchorPoint      = Vector2.new(0.5, 0.5),
        Position         = UDim2.fromScale(0.5, 0.5),
        Size             = UDim2.fromOffset(12, 12),
        ZIndex           = 3,
    }, { Corner(6), Stroke(theme.Accent, 2, 0) })

    local hit = Create("TextButton", {
        Parent = track, Text = "", BackgroundTransparency = 1,
        Size = UDim2.new(1, 0, 0, 24), Position = UDim2.new(0, 0, 0.5, -12),
        AutoButtonColor = false, ZIndex = 4,
    })

    local dragging = false

    local function fmt(v)
        if prec == 0 then return tostring(math.floor(v + 0.5)) end
        return string.format("%." .. prec .. "f", v)
    end

    local function apply(v, silent)
        v = math.clamp(v, min, max)
        if step and step > 0 then v = math.floor((v - min) / step + 0.5) * step + min end
        v = math.clamp(v, min, max)
        value = v
        local a = (v - min) / (max - min)
        Tween(fill,      FAST, { Size = UDim2.new(a, 0, 1, 0) })
        Tween(knobOuter, FAST, { Position = UDim2.new(a, 0, 0.5, 0) })
        valueLabel.Text = fmt(v) .. suffix
        if el.Flag then Bit.Flags[el.Flag] = v end
        if opts.Callback and not silent then task.spawn(opts.Callback, v) end
    end

    local function fromPixel(x)
        local abs = track.AbsolutePosition.X
        local w   = track.AbsoluteSize.X
        local a   = math.clamp((x - abs) / math.max(1, w), 0, 1)
        return min + (max - min) * a
    end

    hit.InputBegan:Connect(function(i)
        if i.UserInputType == Enum.UserInputType.MouseButton1
        or i.UserInputType == Enum.UserInputType.Touch then
            dragging = true
            Tween(knobOuter, FAST, { Size = UDim2.fromOffset(22, 22), BackgroundTransparency = 0.5 })
            apply(fromPixel(i.Position.X))
        end
    end)
    UserInputService.InputEnded:Connect(function(i)
        if i.UserInputType == Enum.UserInputType.MouseButton1
        or i.UserInputType == Enum.UserInputType.Touch then
            if dragging then
                Tween(knobOuter, FAST, { Size = UDim2.fromOffset(18, 18), BackgroundTransparency = 0.7 })
            end
            dragging = false
        end
    end)
    UserInputService.InputChanged:Connect(function(i)
        if not dragging then return end
        if i.UserInputType == Enum.UserInputType.MouseMovement
        or i.UserInputType == Enum.UserInputType.Touch then
            apply(fromPixel(i.Position.X))
        end
    end)

    apply(value, true)

    function el:Set(v) apply(v) end
    function el:Get() return value end
    function el:_repaint(t)
        row.BackgroundColor3       = t.Field
        label.TextColor3           = t.Text
        valueLabel.TextColor3      = t.Accent
        track.BackgroundColor3     = t.Card
        fill.BackgroundColor3      = t.Accent
        knobOuter.BackgroundColor3 = t.Accent
        local stroke = knob:FindFirstChildOfClass("UIStroke")
        if stroke then stroke.Color = t.Accent end
    end

    if el.Flag then Bit.Flags[el.Flag] = value end
    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- DROPDOWN (single + multi)
------------------------------------------------------------------------

function Section:AddDropdown(opts)
    opts = opts or {}
    local theme  = self.Tab.Theme
    local items  = opts.Items or {}
    local multi  = opts.Multi == true
    local selected = multi and {} or nil
    if opts.Default then
        if multi and typeof(opts.Default) == "table" then
            for _, v in ipairs(opts.Default) do selected[v] = true end
        elseif not multi then
            selected = opts.Default
        end
    end

    local el = {
        Name        = opts.Name or "Dropdown",
        Description = opts.Description or "",
        Section     = self,
        Flag        = opts.Flag,
        Items       = items,
        Multi       = multi,
    }
    local row, label = BaseRow(self, opts, 46)
    el.Root = row
    local window = self.Tab.Window

    local disp = Create("TextButton", {
        Parent                 = row,
        BackgroundColor3       = theme.Card,
        BorderSizePixel        = 0,
        AnchorPoint            = Vector2.new(1, 0.5),
        Position               = UDim2.new(1, 0, 0.5, 0),
        Size                   = UDim2.fromOffset(180, 30),
        Font                   = theme.Font,
        Text                   = "",
        TextColor3             = theme.Text,
        TextSize               = 12,
        AutoButtonColor        = false,
    }, { Corner(theme.CornerS), Stroke(theme.Border, 1, 0.5) })

    local dispLabel = Create("TextLabel", {
        Parent                 = disp,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(12, 0),
        Size                   = UDim2.new(1, -34, 1, 0),
        Font                   = theme.FontMedium,
        Text                   = "",
        TextColor3             = theme.Text,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Left,
        TextTruncate           = Enum.TextTruncate.AtEnd,
    })

    local arrow = Create("TextLabel", {
        Parent                 = disp,
        BackgroundTransparency = 1,
        AnchorPoint            = Vector2.new(1, 0.5),
        Position               = UDim2.new(1, -10, 0.5, 0),
        Size                   = UDim2.fromOffset(14, 14),
        Font                   = theme.FontBold,
        Text                   = ICONS.down,
        TextColor3             = theme.TextDim,
        TextSize               = 12,
    })

    -- Portaled into the window's top-most Overlay so it draws above every
    -- other section. Position is synced to the display button while open.
    local popover = Create("Frame", {
        Parent           = window:_getOverlay(),
        BackgroundColor3 = theme.Card,
        BorderSizePixel  = 0,
        AnchorPoint      = Vector2.new(1, 0),
        Position         = UDim2.fromOffset(0, 0),
        Size             = UDim2.fromOffset(210, 0),
        Visible          = false,
        ClipsDescendants = true,
        ZIndex           = 1000,
    }, { Corner(theme.CornerS), Stroke(theme.BorderHi, 1, 0.35) })
    Shadow(popover, 0.5, 20)

    local list = Create("ScrollingFrame", {
        Parent                 = popover,
        BackgroundTransparency = 1,
        BorderSizePixel        = 0,
        Size                   = UDim2.fromScale(1, 1),
        ZIndex                 = 21,
    })
    StyleScroll(list, theme)
    Create("UIPadding", { Parent = list, PaddingTop = UDim.new(0, 4), PaddingBottom = UDim.new(0, 4) })
    ListLayout(2).Parent = list

    local function refreshDisplay()
        if multi then
            local keys = {}
            for k, v in pairs(selected) do if v then table.insert(keys, tostring(k)) end end
            table.sort(keys)
            if #keys == 0 then
                dispLabel.Text = opts.Placeholder or "Select..."
                dispLabel.TextColor3 = theme.TextMute
            else
                dispLabel.Text = table.concat(keys, ", ")
                dispLabel.TextColor3 = theme.Text
            end
        else
            if selected then
                dispLabel.Text = tostring(selected)
                dispLabel.TextColor3 = theme.Text
            else
                dispLabel.Text = opts.Placeholder or "Select..."
                dispLabel.TextColor3 = theme.TextMute
            end
        end
    end

    local rows = {}
    local function rebuild()
        for _, r in ipairs(rows) do r:Destroy() end
        table.clear(rows)
        for i, item in ipairs(items) do
            local r = Create("TextButton", {
                Parent                 = list,
                BackgroundColor3       = theme.Card,
                BackgroundTransparency = 1,
                BorderSizePixel        = 0,
                Size                   = UDim2.new(1, 0, 0, 28),
                Font                   = theme.Font,
                Text                   = "",
                AutoButtonColor        = false,
                ZIndex                 = 22,
                LayoutOrder            = i,
            })
            table.insert(rows, r)
            Create("TextLabel", {
                Parent                 = r,
                BackgroundTransparency = 1,
                Position               = UDim2.fromOffset(12, 0),
                Size                   = UDim2.new(1, -32, 1, 0),
                Font                   = theme.FontMedium,
                Text                   = tostring(item),
                TextColor3             = theme.Text,
                TextSize               = 12,
                TextXAlignment         = Enum.TextXAlignment.Left,
                ZIndex                 = 23,
            })
            local mark = Create("TextLabel", {
                Parent                 = r,
                BackgroundTransparency = 1,
                AnchorPoint            = Vector2.new(1, 0.5),
                Position               = UDim2.new(1, -10, 0.5, 0),
                Size                   = UDim2.fromOffset(14, 14),
                Font                   = theme.FontBold,
                Text                   = ICONS.check,
                TextColor3             = theme.Accent,
                TextSize               = 12,
                ZIndex                 = 23,
                Visible                = false,
            })
            local function refreshMark()
                if multi then mark.Visible = selected[item] == true
                else mark.Visible = selected == item end
            end
            refreshMark()

            r.MouseEnter:Connect(function() Tween(r, FAST, { BackgroundTransparency = 0.85, BackgroundColor3 = theme.CardHover }) end)
            r.MouseLeave:Connect(function() Tween(r, FAST, { BackgroundTransparency = 1 }) end)
            r.MouseButton1Click:Connect(function()
                if multi then
                    selected[item] = not selected[item] or nil
                    refreshMark()
                    refreshDisplay()
                    if el.Flag then Bit.Flags[el.Flag] = selected end
                    if opts.Callback then task.spawn(opts.Callback, selected) end
                else
                    selected = item
                    for _, r2 in ipairs(rows) do
                        for _, c in ipairs(r2:GetChildren()) do
                            if c:IsA("TextLabel") and c.Text == ICONS.check then c.Visible = false end
                        end
                    end
                    mark.Visible = true
                    refreshDisplay()
                    if el.Flag then Bit.Flags[el.Flag] = selected end
                    if opts.Callback then task.spawn(opts.Callback, selected) end
                    el:Close()
                end
            end)
        end
    end

    local open = false
    local syncConn
    local function syncPopoverPos()
        local ap, as = disp.AbsolutePosition, disp.AbsoluteSize
        -- AnchorPoint (1,0): top-right corner sits at the display's bottom-right.
        popover.Position = UDim2.fromOffset(ap.X + as.X, ap.Y + as.Y + 8)
        -- Overlay is a sibling of Root, so mirror the window's visibility —
        -- a dropdown left open while the UI is toggled off must hide too.
        if window.Root then popover.Visible = window.Root.Visible end
    end
    local function openMenu()
        open = true
        syncPopoverPos()
        popover.Visible = true
        local h = math.min(6, #items) * 30 + 8
        Tween(popover, NORM, { Size = UDim2.fromOffset(210, h) })
        Tween(arrow,   FAST, { Rotation = 180 })
        Tween(disp,    FAST, { BackgroundColor3 = theme.CardHover })
        -- Glue the popover to the button while the window drags or the page scrolls.
        if syncConn then syncConn:Disconnect() end
        syncConn = RunService.RenderStepped:Connect(function()
            if not open or not disp.Parent then return end
            syncPopoverPos()
        end)
    end
    local function closeMenu()
        open = false
        Tween(popover, FAST, { Size = UDim2.fromOffset(210, 0) })
        Tween(arrow,   FAST, { Rotation = 0 })
        Tween(disp,    FAST, { BackgroundColor3 = theme.Card })
        if syncConn then syncConn:Disconnect(); syncConn = nil end
        task.delay(0.2, function() if not open then popover.Visible = false end end)
    end
    function el:Close() closeMenu() end
    function el:Open() openMenu() end

    disp.MouseButton1Click:Connect(function()
        if open then closeMenu() else openMenu() end
    end)

    UserInputService.InputBegan:Connect(function(i)
        if not open then return end
        if i.UserInputType == Enum.UserInputType.MouseButton1
        or i.UserInputType == Enum.UserInputType.Touch then
            local m = i.Position
            local p1 = disp.AbsolutePosition; local s1 = disp.AbsoluteSize
            local p2 = popover.AbsolutePosition; local s2 = popover.AbsoluteSize
            local i1 = m.X >= p1.X and m.X <= p1.X + s1.X and m.Y >= p1.Y and m.Y <= p1.Y + s1.Y
            local i2 = m.X >= p2.X and m.X <= p2.X + s2.X and m.Y >= p2.Y and m.Y <= p2.Y + s2.Y
            if not i1 and not i2 then closeMenu() end
        end
    end)

    function el:SetItems(new)
        items = new
        el.Items = new
        if multi then
            for k in pairs(selected) do if not table.find(new, k) then selected[k] = nil end end
        else
            if selected and not table.find(new, selected) then selected = nil end
        end
        rebuild()
        refreshDisplay()
    end
    function el:Set(v)
        if multi and typeof(v) == "table" then
            selected = {}
            for _, x in ipairs(v) do selected[x] = true end
        else
            selected = v
        end
        rebuild()
        refreshDisplay()
        if el.Flag then Bit.Flags[el.Flag] = selected end
    end
    function el:Get() return selected end
    function el:_repaint(t)
        row.BackgroundColor3     = t.Field
        label.TextColor3         = t.Text
        disp.BackgroundColor3    = t.Card
        popover.BackgroundColor3 = t.Card
        refreshDisplay()
    end

    rebuild()
    refreshDisplay()
    if el.Flag then Bit.Flags[el.Flag] = selected end
    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- TEXTBOX — animated focus underline
------------------------------------------------------------------------

function Section:AddTextbox(opts)
    opts = opts or {}
    local theme = self.Tab.Theme
    local el = {
        Name        = opts.Name or "Textbox",
        Description = opts.Description or "",
        Section     = self,
        Flag        = opts.Flag,
    }
    local row, label = BaseRow(self, opts, 46)
    el.Root = row

    local field = Create("Frame", {
        Parent           = row,
        BackgroundColor3 = theme.Card,
        BorderSizePixel  = 0,
        AnchorPoint      = Vector2.new(1, 0.5),
        Position         = UDim2.new(1, 0, 0.5, 0),
        Size             = UDim2.fromOffset(190, 30),
    }, { Corner(theme.CornerS), Stroke(theme.Border, 1, 0.5) })
    local stroke = field:FindFirstChildOfClass("UIStroke")

    local box = Create("TextBox", {
        Parent                 = field,
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(12, 0),
        Size                   = UDim2.new(1, -24, 1, 0),
        Font                   = theme.Font,
        PlaceholderText        = opts.Placeholder or "type...",
        PlaceholderColor3      = theme.TextMute,
        Text                   = opts.Default or "",
        TextColor3             = theme.Text,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Left,
        ClearTextOnFocus       = opts.ClearOnFocus == true,
    })

    -- Focus underline (accent hair-line)
    local under = Create("Frame", {
        Parent           = field,
        BackgroundColor3 = theme.Accent,
        BorderSizePixel  = 0,
        Position         = UDim2.new(0.5, 0, 1, -1),
        AnchorPoint      = Vector2.new(0.5, 0),
        Size             = UDim2.new(0, 0, 0, 1),
    }, { Corner(1) })

    box.Focused:Connect(function()
        Tween(stroke, FAST, { Color = theme.Accent, Transparency = 0 })
        Tween(under,  NORM, { Size = UDim2.new(1, -12, 0, 1) })
    end)
    box.FocusLost:Connect(function(enter)
        Tween(stroke, FAST, { Color = theme.Border, Transparency = 0.5 })
        Tween(under,  FAST, { Size = UDim2.new(0, 0, 0, 1) })
        if el.Flag then Bit.Flags[el.Flag] = box.Text end
        if opts.Callback then task.spawn(opts.Callback, box.Text, enter) end
    end)

    function el:Set(v) box.Text = tostring(v) end
    function el:Get() return box.Text end
    function el:_repaint(t)
        row.BackgroundColor3   = t.Field
        label.TextColor3       = t.Text
        field.BackgroundColor3 = t.Card
        box.TextColor3         = t.Text
        box.PlaceholderColor3  = t.TextMute
        under.BackgroundColor3 = t.Accent
    end

    if el.Flag then Bit.Flags[el.Flag] = box.Text end
    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- KEYBIND — cleaner state indication when waiting for input
------------------------------------------------------------------------

function Section:AddKeybind(opts)
    opts = opts or {}
    local theme = self.Tab.Theme
    local key   = opts.Default or Enum.KeyCode.Unknown

    local el = {
        Name        = opts.Name or "Keybind",
        Description = opts.Description or "",
        Section     = self,
        Flag        = opts.Flag,
    }
    local row, label = BaseRow(self, opts, 46)
    el.Root = row

    local btn = Create("TextButton", {
        Parent                 = row,
        BackgroundColor3       = theme.Card,
        BorderSizePixel        = 0,
        AnchorPoint            = Vector2.new(1, 0.5),
        Position               = UDim2.new(1, 0, 0.5, 0),
        Size                   = UDim2.fromOffset(100, 30),
        Font                   = theme.FontMono,
        Text                   = key.Name,
        TextColor3             = theme.Text,
        TextSize               = 12,
        AutoButtonColor        = false,
    }, { Corner(theme.CornerS), Stroke(theme.Border, 1, 0.5) })

    local stroke = btn:FindFirstChildOfClass("UIStroke")
    local waiting = false

    local function setKey(k)
        key = k
        btn.Text = k.Name
        if el.Flag then Bit.Flags[el.Flag] = k end
        if opts.Callback then task.spawn(opts.Callback, k) end
    end

    btn.MouseButton1Down:Connect(function() _G.__ByteRebindWaiting = true end)
    btn.MouseButton1Click:Connect(function()
        if waiting then return end
        waiting = true
        btn.Text = "..."
        Tween(stroke, FAST, { Color = theme.Accent, Transparency = 0 })
        Tween(btn,    FAST, { BackgroundColor3 = theme.Field })
        local c
        c = UserInputService.InputBegan:Connect(function(i, gp)
            if gp then return end
            if i.UserInputType == Enum.UserInputType.Keyboard then
                waiting = false
                c:Disconnect()
                Tween(stroke, FAST, { Color = theme.Border, Transparency = 0.5 })
                Tween(btn,    FAST, { BackgroundColor3 = theme.Card })
                setKey(i.KeyCode)
                task.delay(0.25, function() _G.__ByteRebindWaiting = false end)
            end
        end)
    end)

    -- Legacy OnPress support (fires when the bound key is pressed).
    -- Skip when a text box is focused so typing doesn't trigger it.
    UserInputService.InputBegan:Connect(function(i, gp)
        if gp then return end
        if UserInputService:GetFocusedTextBox() then return end
        if not waiting and i.KeyCode == key and opts.OnPress then
            task.spawn(opts.OnPress)
        end
    end)

    function el:Set(k) setKey(k) end
    function el:Get() return key end
    function el:_repaint(t)
        row.BackgroundColor3 = t.Field
        label.TextColor3     = t.Text
        btn.BackgroundColor3 = t.Card
        btn.TextColor3       = t.Text
    end

    if el.Flag then Bit.Flags[el.Flag] = key end
    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- COLORPICKER
------------------------------------------------------------------------

local function rgbToHsv(c)
    local r, g, b = c.R, c.G, c.B
    local mx, mn = math.max(r, g, b), math.min(r, g, b)
    local h, s, v = 0, 0, mx
    local d = mx - mn
    if mx ~= 0 then s = d / mx end
    if d ~= 0 then
        if mx == r then h = ((g - b) / d) % 6
        elseif mx == g then h = (b - r) / d + 2
        else h = (r - g) / d + 4 end
        h = h / 6
        if h < 0 then h = h + 1 end
    end
    return h, s, v
end

local function toHex(c)
    return string.format("#%02X%02X%02X",
        math.floor(c.R * 255 + 0.5),
        math.floor(c.G * 255 + 0.5),
        math.floor(c.B * 255 + 0.5))
end

local function fromHex(s)
    s = s:gsub("#", "")
    if #s ~= 6 then return nil end
    local r = tonumber(s:sub(1, 2), 16)
    local g = tonumber(s:sub(3, 4), 16)
    local b = tonumber(s:sub(5, 6), 16)
    if not (r and g and b) then return nil end
    return Color3.fromRGB(r, g, b)
end

function Section:AddColorpicker(opts)
    opts = opts or {}
    local theme = self.Tab.Theme
    local color = opts.Default or Color3.new(1, 1, 1)

    local el = {
        Name        = opts.Name or "Color",
        Description = opts.Description or "",
        Section     = self,
        Flag        = opts.Flag,
    }
    local row, label = BaseRow(self, opts, 46)
    el.Root = row

    local hexLabel = Create("TextLabel", {
        Parent                 = row,
        BackgroundTransparency = 1,
        AnchorPoint            = Vector2.new(1, 0.5),
        Position               = UDim2.new(1, -40, 0.5, 0),
        Size                   = UDim2.fromOffset(78, 20),
        Font                   = theme.FontMono,
        Text                   = toHex(color),
        TextColor3             = theme.TextDim,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Right,
    })

    local swatch = Create("TextButton", {
        Parent                 = row,
        BackgroundColor3       = color,
        BorderSizePixel        = 0,
        AnchorPoint            = Vector2.new(1, 0.5),
        Position               = UDim2.new(1, 0, 0.5, 0),
        Size                   = UDim2.fromOffset(32, 22),
        Text                   = "",
        AutoButtonColor        = false,
    }, { Corner(7), Stroke(theme.BorderHi, 1, 0.4) })

    local pop = Create("Frame", {
        Parent           = row,
        BackgroundColor3 = theme.Card,
        BorderSizePixel  = 0,
        AnchorPoint      = Vector2.new(1, 0),
        Position         = UDim2.new(1, 0, 1, 8),
        Size             = UDim2.fromOffset(230, 0),
        Visible          = false,
        ClipsDescendants = true,
        ZIndex           = 50,
    }, { Corner(theme.CornerS), Stroke(theme.BorderHi, 1, 0.4) })
    Shadow(pop, 0.5, 20)

    Create("UIPadding", {
        Parent = pop, PaddingTop = UDim.new(0, 12), PaddingBottom = UDim.new(0, 12),
        PaddingLeft = UDim.new(0, 12), PaddingRight = UDim.new(0, 12),
    })

    local sv = Create("Frame", {
        Parent           = pop,
        BackgroundColor3 = Color3.new(1, 0, 0),
        BorderSizePixel  = 0,
        Size             = UDim2.new(1, 0, 0, 130),
        ZIndex           = 51,
    }, { Corner(7) })
    Create("UIGradient", {
        Parent = sv, Name = "Sat",
        Color  = ColorSequence.new(Color3.new(1, 1, 1), Color3.new(1, 0, 0)),
    })
    local val = Create("Frame", {
        Parent = sv, BackgroundColor3 = Color3.new(0, 0, 0),
        BorderSizePixel = 0, Size = UDim2.fromScale(1, 1), ZIndex = 52,
    }, { Corner(7) })
    Create("UIGradient", {
        Parent = val,
        Color  = ColorSequence.new(Color3.new(0, 0, 0), Color3.new(0, 0, 0)),
        Transparency = NumberSequence.new({
            NumberSequenceKeypoint.new(0, 1),
            NumberSequenceKeypoint.new(1, 0),
        }),
        Rotation = 90,
    })
    local svKnob = Create("Frame", {
        Parent = sv, BackgroundColor3 = Color3.new(1, 1, 1),
        AnchorPoint = Vector2.new(0.5, 0.5), Size = UDim2.fromOffset(12, 12),
        BorderSizePixel = 0, ZIndex = 55,
    }, { Corner(6), Stroke(Color3.new(0, 0, 0), 1, 0) })

    local hue = Create("Frame", {
        Parent           = pop,
        Position         = UDim2.new(0, 0, 0, 140),
        Size             = UDim2.new(1, 0, 0, 14),
        BorderSizePixel  = 0,
        ZIndex           = 51,
    }, { Corner(5) })
    Create("UIGradient", {
        Parent = hue, Color = ColorSequence.new({
            ColorSequenceKeypoint.new(0.00, Color3.new(1, 0, 0)),
            ColorSequenceKeypoint.new(0.17, Color3.new(1, 1, 0)),
            ColorSequenceKeypoint.new(0.33, Color3.new(0, 1, 0)),
            ColorSequenceKeypoint.new(0.50, Color3.new(0, 1, 1)),
            ColorSequenceKeypoint.new(0.67, Color3.new(0, 0, 1)),
            ColorSequenceKeypoint.new(0.83, Color3.new(1, 0, 1)),
            ColorSequenceKeypoint.new(1.00, Color3.new(1, 0, 0)),
        }),
    })
    local hueKnob = Create("Frame", {
        Parent = hue, BackgroundColor3 = Color3.new(1, 1, 1),
        AnchorPoint = Vector2.new(0.5, 0.5), Size = UDim2.fromOffset(4, 20),
        Position = UDim2.new(0, 0, 0.5, 0), BorderSizePixel = 0, ZIndex = 55,
    }, { Corner(2), Stroke(Color3.new(0, 0, 0), 1, 0.5) })

    local hexBox = Create("TextBox", {
        Parent           = pop,
        Position         = UDim2.new(0, 0, 0, 162),
        Size             = UDim2.new(1, 0, 0, 26),
        BackgroundColor3 = theme.Field,
        BorderSizePixel  = 0,
        Font             = theme.FontMono,
        Text             = toHex(color),
        TextColor3       = theme.Text,
        TextSize         = 12,
        ClearTextOnFocus = false,
        ZIndex           = 51,
    }, { Corner(6), Stroke(theme.Border, 1, 0.5) })

    local h, s, v = rgbToHsv(color)

    local function apply(silent)
        sv.BackgroundColor3 = Color3.fromHSV(h, 1, 1)
        color = Color3.fromHSV(h, s, v)
        swatch.BackgroundColor3 = color
        hexLabel.Text = toHex(color)
        if not hexBox:IsFocused() then hexBox.Text = toHex(color) end
        svKnob.Position = UDim2.new(s, 0, 1 - v, 0)
        hueKnob.Position = UDim2.new(h, 0, 0.5, 0)
        if el.Flag then Bit.Flags[el.Flag] = color end
        if opts.Callback and not silent then task.spawn(opts.Callback, color) end
    end

    do
        local dragging
        sv.InputBegan:Connect(function(i)
            if i.UserInputType == Enum.UserInputType.MouseButton1
            or i.UserInputType == Enum.UserInputType.Touch then dragging = true end
        end)
        UserInputService.InputEnded:Connect(function(i)
            if i.UserInputType == Enum.UserInputType.MouseButton1
            or i.UserInputType == Enum.UserInputType.Touch then dragging = false end
        end)
        UserInputService.InputChanged:Connect(function(i)
            if not dragging then return end
            if i.UserInputType == Enum.UserInputType.MouseMovement
            or i.UserInputType == Enum.UserInputType.Touch then
                local p = sv.AbsolutePosition
                local sz = sv.AbsoluteSize
                s = math.clamp((i.Position.X - p.X) / sz.X, 0, 1)
                v = 1 - math.clamp((i.Position.Y - p.Y) / sz.Y, 0, 1)
                apply()
            end
        end)
    end
    do
        local dragging
        hue.InputBegan:Connect(function(i)
            if i.UserInputType == Enum.UserInputType.MouseButton1
            or i.UserInputType == Enum.UserInputType.Touch then dragging = true end
        end)
        UserInputService.InputEnded:Connect(function(i)
            if i.UserInputType == Enum.UserInputType.MouseButton1
            or i.UserInputType == Enum.UserInputType.Touch then dragging = false end
        end)
        UserInputService.InputChanged:Connect(function(i)
            if not dragging then return end
            if i.UserInputType == Enum.UserInputType.MouseMovement
            or i.UserInputType == Enum.UserInputType.Touch then
                local p = hue.AbsolutePosition
                local sz = hue.AbsoluteSize
                h = math.clamp((i.Position.X - p.X) / sz.X, 0, 1)
                apply()
            end
        end)
    end
    hexBox.FocusLost:Connect(function()
        local c = fromHex(hexBox.Text)
        if c then h, s, v = rgbToHsv(c) apply()
        else hexBox.Text = toHex(color) end
    end)

    local open = false
    swatch.MouseButton1Click:Connect(function()
        open = not open
        if open then
            pop.Visible = true
            Tween(pop, NORM, { Size = UDim2.fromOffset(230, 208) })
        else
            Tween(pop, FAST, { Size = UDim2.fromOffset(230, 0) })
            task.delay(0.2, function() if not open then pop.Visible = false end end)
        end
    end)

    UserInputService.InputBegan:Connect(function(i)
        if not open then return end
        if i.UserInputType == Enum.UserInputType.MouseButton1
        or i.UserInputType == Enum.UserInputType.Touch then
            local m = i.Position
            local p1 = swatch.AbsolutePosition; local s1 = swatch.AbsoluteSize
            local p2 = pop.AbsolutePosition;    local s2 = pop.AbsoluteSize
            local i1 = m.X >= p1.X and m.X <= p1.X + s1.X and m.Y >= p1.Y and m.Y <= p1.Y + s1.Y
            local i2 = m.X >= p2.X and m.X <= p2.X + s2.X and m.Y >= p2.Y and m.Y <= p2.Y + s2.Y
            if not i1 and not i2 then
                open = false
                Tween(pop, FAST, { Size = UDim2.fromOffset(230, 0) })
                task.delay(0.2, function() if not open then pop.Visible = false end end)
            end
        end
    end)

    apply(true)

    function el:Set(c) h, s, v = rgbToHsv(c) apply() end
    function el:Get() return color end
    function el:_repaint(t)
        row.BackgroundColor3    = t.Field
        label.TextColor3        = t.Text
        hexLabel.TextColor3     = t.TextDim
        pop.BackgroundColor3    = t.Card
        hexBox.BackgroundColor3 = t.Field
        hexBox.TextColor3       = t.Text
    end

    if el.Flag then Bit.Flags[el.Flag] = color end
    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- LABEL / PARAGRAPH / DIVIDER
------------------------------------------------------------------------

function Section:AddLabel(opts)
    opts = opts or {}
    local theme = self.Tab.Theme
    local el = { Name = opts.Text or "", Section = self }
    local text = Create("TextLabel", {
        Parent                 = self.Root,
        BackgroundTransparency = 1,
        Size                   = UDim2.new(1, 0, 0, 18),
        Font                   = theme.Font,
        Text                   = opts.Text or "",
        TextColor3             = theme.TextDim,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Left,
        TextWrapped            = true,
        AutomaticSize          = Enum.AutomaticSize.Y,
        LayoutOrder            = #self.Elements + 3,
    })
    el.Root = text
    function el:Set(v) text.Text = tostring(v); el.Name = tostring(v) end
    function el:_repaint(t) text.TextColor3 = t.TextDim end
    table.insert(self.Elements, el)
    return el
end

function Section:AddParagraph(opts)
    opts = opts or {}
    local theme = self.Tab.Theme
    local el = { Name = opts.Title or "", Description = opts.Text or "", Section = self }
    local box = Create("Frame", {
        Parent           = self.Root,
        BackgroundColor3 = theme.Field,
        BorderSizePixel  = 0,
        Size             = UDim2.new(1, 0, 0, 48),
        AutomaticSize    = Enum.AutomaticSize.Y,
        LayoutOrder      = #self.Elements + 3,
    }, { Corner(theme.CornerS), Stroke(theme.Border, 1, 0.5) })

    Create("UIGradient", {
        Parent = box,
        Color  = ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Field),
            ColorSequenceKeypoint.new(1, theme.FieldAlt),
        }),
        Rotation = 135,
    })

    Create("UIPadding", {
        Parent = box, PaddingTop = UDim.new(0, 12), PaddingBottom = UDim.new(0, 12),
        PaddingLeft = UDim.new(0, 14), PaddingRight = UDim.new(0, 14),
    })
    Create("UIListLayout", { Parent = box, Padding = UDim.new(0, 6) })
    local title = Create("TextLabel", {
        Parent                 = box,
        BackgroundTransparency = 1,
        Size                   = UDim2.new(1, 0, 0, 18),
        Font                   = theme.FontBold,
        Text                   = opts.Title or "",
        TextColor3             = theme.TextBright,
        TextSize               = 13,
        TextXAlignment         = Enum.TextXAlignment.Left,
    })
    local body = Create("TextLabel", {
        Parent                 = box,
        BackgroundTransparency = 1,
        Size                   = UDim2.new(1, 0, 0, 30),
        Font                   = theme.Font,
        Text                   = opts.Text or "",
        TextColor3             = theme.TextDim,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Left,
        TextYAlignment         = Enum.TextYAlignment.Top,
        TextWrapped            = true,
        AutomaticSize          = Enum.AutomaticSize.Y,
    })
    el.Root = box
    function el:Set(t, b)
        if t then title.Text = t end
        if b then body.Text = b end
    end
    function el:_repaint(t)
        box.BackgroundColor3 = t.Field
        title.TextColor3     = t.TextBright
        body.TextColor3      = t.TextDim
    end
    table.insert(self.Elements, el)
    return el
end

function Section:AddDivider()
    local theme = self.Tab.Theme
    local el = { Name = "", Section = self }
    local line = Create("Frame", {
        Parent           = self.Root,
        BackgroundColor3 = theme.Border,
        BorderSizePixel  = 0,
        Size             = UDim2.new(1, 0, 0, 1),
        LayoutOrder      = #self.Elements + 3,
    }, {
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.Border),
            ColorSequenceKeypoint.new(0.5, theme.BorderHi),
            ColorSequenceKeypoint.new(1, theme.Border),
        }), 0),
    })
    el.Root = line
    function el:_repaint(t) line.BackgroundColor3 = t.Border end
    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- PROGRESS BAR
------------------------------------------------------------------------

function Section:AddProgress(opts)
    opts = opts or {}
    local theme = self.Tab.Theme
    local el = { Name = opts.Name or "Progress", Section = self }
    local row, label = BaseRow(self, opts, 52)
    el.Root = row

    label.Size          = UDim2.new(1, 0, 0, 20)
    label.Position     = UDim2.fromOffset(0, 8)
    label.TextYAlignment = Enum.TextYAlignment.Top
    label.AnchorPoint   = Vector2.new(0, 0)

    local pct = Create("TextLabel", {
        Parent                 = row,
        BackgroundTransparency = 1,
        AnchorPoint            = Vector2.new(1, 0),
        Position               = UDim2.new(1, 0, 0, 8),
        Size                   = UDim2.fromOffset(50, 18),
        Font                   = theme.FontMono,
        Text                   = "0%",
        TextColor3             = theme.Accent,
        TextSize               = 12,
        TextXAlignment         = Enum.TextXAlignment.Right,
    })

    local bar = Create("Frame", {
        Parent           = row,
        BackgroundColor3 = theme.Card,
        BorderSizePixel  = 0,
        Position         = UDim2.new(0, 0, 1, -14),
        Size             = UDim2.new(1, 0, 0, 6),
    }, { Corner(3) })

    local fill = Create("Frame", {
        Parent           = bar,
        BackgroundColor3 = theme.Accent,
        BorderSizePixel  = 0,
        Size             = UDim2.new(0, 0, 1, 0),
    }, {
        Corner(3),
        Gradient(ColorSequence.new({
            ColorSequenceKeypoint.new(0, theme.AccentDim),
            ColorSequenceKeypoint.new(1, theme.AccentGlow),
        }), 0),
    })

    function el:Set(a)
        a = math.clamp(a, 0, 1)
        Tween(fill, NORM, { Size = UDim2.new(a, 0, 1, 0) })
        pct.Text = math.floor(a * 100 + 0.5) .. "%"
    end
    function el:_repaint(t)
        row.BackgroundColor3  = t.Field
        label.TextColor3      = t.Text
        pct.TextColor3        = t.Accent
        bar.BackgroundColor3  = t.Card
        fill.BackgroundColor3 = t.Accent
    end
    if opts.Default then el:Set(opts.Default) end
    table.insert(self.Elements, el)
    return el
end

------------------------------------------------------------------------
-- CONFIG API
------------------------------------------------------------------------

function Window:SaveConfig(name)
    local snap = {}
    for _, tab in ipairs(self.Tabs) do
        for _, section in ipairs(tab.Sections) do
            for _, el in ipairs(section.Elements) do
                if el.Flag and el.Get then
                    local v = el:Get()
                    if typeof(v) == "Color3" then
                        v = { __type = "Color3", R = v.R, G = v.G, B = v.B }
                    elseif typeof(v) == "EnumItem" then
                        v = { __type = "EnumItem", EnumType = tostring(v.EnumType), Name = v.Name }
                    end
                    snap[el.Flag] = v
                end
            end
        end
    end
    return self.Config:Save(name, snap)
end

function Window:LoadConfig(name)
    local snap = self.Config:Load(name)
    if not snap then return false end
    for _, tab in ipairs(self.Tabs) do
        for _, section in ipairs(tab.Sections) do
            for _, el in ipairs(section.Elements) do
                if el.Flag and el.Set and snap[el.Flag] ~= nil then
                    local v = snap[el.Flag]
                    if typeof(v) == "table" and v.__type == "Color3" then
                        v = Color3.new(v.R, v.G, v.B)
                    elseif typeof(v) == "table" and v.__type == "EnumItem" then
                        local et = (v.EnumType:gsub("Enum%.", ""))
                        v = Enum[et] and Enum[et][v.Name] or Enum.KeyCode.Unknown
                    end
                    pcall(function() el:Set(v) end)
                end
            end
        end
    end
    return true
end

function Window:ListConfigs() return self.Config:List() end
function Window:DeleteConfig(name) return self.Config:Delete(name) end

------------------------------------------------------------------------
-- SETTINGS TAB — keybind now uses SetToggleKey via Callback only.
-- No OnPress duplicate handler (fixes the double-toggle bug).
------------------------------------------------------------------------

function Window:AddSettingsTab(name)
    local tab = self:AddTab({ Name = name or "Settings", Icon = "gear", Description = "Window, theme, configs" })

    local win = tab:AddSection("Window", { Description = "Show and hide", Icon = "eye" })
    win:AddKeybind({
        Name    = "Toggle interface",
        Default = self.Opts.Toggle or Enum.KeyCode.RightShift,
        Callback = function(k) self:SetToggleKey(k) end,
    })
    win:AddButton({ Name = "Unload", ButtonText = "Unload", Callback = function() self:Destroy() end })

    local themeSec = tab:AddSection("Theme", { Description = "Every key is live", Icon = "palette" })
    local names = {}
    for k in pairs(Bit.Themes) do table.insert(names, k) end
    table.sort(names)
    themeSec:AddDropdown({
        Name = "Preset", Items = names, Default = self.Theme.Name,
        Callback = function(v) self:SetTheme(v) end,
    })
    themeSec:AddColorpicker({
        Name    = "Accent",
        Default = self.Theme.Accent,
        Callback = function(c)
            self.Theme.Accent = c
            self:SetTheme(self.Theme.Name)
        end,
    })

    local cfg = tab:AddSection("Configs", { Description = "Per game", Icon = "save" })
    local list = self:ListConfigs()
    if #list == 0 then list = { "default" } end
    local dd = cfg:AddDropdown({ Name = "Config", Items = list, Default = list[1] })
    local nameField = cfg:AddTextbox({ Name = "Name", Placeholder = "new config name" })
    cfg:AddButton({ Name = "Create", ButtonText = "Create", Callback = function()
        local n = nameField:Get()
        if n == "" then return end
        self:SaveConfig(n)
        local now = self:ListConfigs()
        dd:SetItems(now)
        self:Notify({ Title = "Saved", Text = "Config '" .. n .. "' created.", Kind = "success" })
    end })
    cfg:AddButton({ Name = "Save", ButtonText = "Save", Callback = function()
        local n = dd:Get() or "default"
        self:SaveConfig(n)
        self:Notify({ Title = "Saved", Text = "Overwrote '" .. n .. "'.", Kind = "success" })
    end })
    cfg:AddButton({ Name = "Load", ButtonText = "Load", Callback = function()
        local n = dd:Get()
        if n and self:LoadConfig(n) then
            self:Notify({ Title = "Loaded", Text = "'" .. n .. "' restored.", Kind = "info" })
        end
    end })
    cfg:AddButton({ Name = "Delete", ButtonText = "Delete", Callback = function()
        local n = dd:Get()
        if not n then return end
        self:DeleteConfig(n)
        local now = self:ListConfigs()
        if #now == 0 then now = { "default" } end
        dd:SetItems(now)
        self:Notify({ Title = "Deleted", Text = "'" .. n .. "' removed.", Kind = "warning" })
    end })
    cfg:AddToggle({ Name = "Load on launch", Flag = "__bit_load_on_launch", Default = false })
    cfg:AddToggle({ Name = "Auto save",      Flag = "__bit_autosave",       Default = true  })

    return tab
end

------------------------------------------------------------------------
-- RETURN
------------------------------------------------------------------------

return Bit

end)()

-- ==========================================================================
-- SERVICES
-- ==========================================================================
local Players            = game:GetService("Players")
local RunService         = game:GetService("RunService")
local UserInputService   = game:GetService("UserInputService")
local ReplicatedStorage  = game:GetService("ReplicatedStorage")
local Lighting           = game:GetService("Lighting")
local StarterGui         = game:GetService("StarterGui")
local TextChatService    = game:GetService("TextChatService")
local LogService         = game:GetService("LogService")
local Stats              = game:GetService("Stats")
local TeleportService    = game:GetService("TeleportService")
local VirtualUser        = game:GetService("VirtualUser")
local VirtualInputManager = game:GetService("VirtualInputManager")
local ContextActionService = game:GetService("ContextActionService")

local LocalPlayer = Players.LocalPlayer
local Camera      = workspace.CurrentCamera

-- ==========================================================================
-- STATE
-- ==========================================================================
local scriptActive     = true
local StickyTarget     = nil     -- current locked HRP (targeting)
local StickyPlayer     = nil     -- current locked player object
local selectedPlayer   = nil     -- manually selected via search
local SpectateTarget   = nil     -- manual spectate override

-- Character binding
local character, humanoid, rootPart

local function bindCharacter(newChar)
    character = newChar
    humanoid  = newChar:WaitForChild("Humanoid", 5)
    rootPart  = newChar:WaitForChild("HumanoidRootPart", 5)
end

if LocalPlayer.Character then bindCharacter(LocalPlayer.Character) end
LocalPlayer.CharacterAdded:Connect(bindCharacter)

-- ==========================================================================
-- GAME MODULES
-- ==========================================================================
local gunHandler
pcall(function()
    gunHandler = require(ReplicatedStorage:WaitForChild("Modules"):WaitForChild("GunHandler"))
end)

-- ==========================================================================
-- HELPERS
-- ==========================================================================
local function safeGetHRP(char)
    if not char then return nil end
    return char:FindFirstChild("HumanoidRootPart")
end

local function safeGetHum(char)
    if not char then return nil end
    return char:FindFirstChildOfClass("Humanoid") or char:FindFirstChild("Humanoid")
end

local function getPlayer(searchStr)
    if not searchStr or searchStr == "" then return nil end
    local s = searchStr:lower()
    for _, p in ipairs(Players:GetPlayers()) do
        if p ~= LocalPlayer then
            if p.Name:lower():find(s, 1, true) or p.DisplayName:lower():find(s, 1, true) then
                return p
            end
        end
    end
    return nil
end

local function getPing()
    local ok, ms = pcall(function()
        return Stats.Network.ServerStatsItem["Data Ping"]:GetValue()
    end)
    if ok and ms then return ms end
    return 50
end

local function IsValidTarget(hrp)
    if not hrp or not hrp.Parent then return false end
    local char = hrp.Parent
    local hum  = safeGetHum(char)
    if not hum or hum.Health <= 0 then return false end
    local plr = Players:GetPlayerFromCharacter(char)
    if not plr then return false end
    if plr.Character ~= char then return false end
    return true
end

local function GetEquippedWeapons()
    local out = {}
    if not character then return out end
    for _, v in ipairs(character:GetChildren()) do
        if v:IsA("Tool") and v:FindFirstChild("RemoteEvent") and v:FindFirstChild("Handle") then
            table.insert(out, v)
        end
    end
    return out
end

local function GetAnyValidWeapon()
    if not character then return nil end
    for _, v in ipairs(character:GetChildren()) do
        if v:IsA("Tool") and v:FindFirstChild("RemoteEvent") and v:FindFirstChild("Handle") then return v end
    end
    local bp = LocalPlayer:FindFirstChild("Backpack")
    if not bp then return nil end
    for _, v in ipairs(bp:GetChildren()) do
        if v:IsA("Tool") and v:FindFirstChild("RemoteEvent") and v:FindFirstChild("Handle") then return v end
    end
    return nil
end

local function notify(title, text, duration, kind)
    pcall(function()
        Bit:Notify({
            Title    = title or "Byte",
            Text     = text or "",
            Duration = duration or 3,
            Kind     = kind,
        })
    end)
end

-- FastSignal-ish shim for optional exploit globals
local fireclickdetector = fireclickdetector or function(cd) cd:Emit(1) end
local getconnections     = getconnections
local setreadonly        = setreadonly or function() end


-- ==========================================================================
-- WINDOW + ELEMENT REGISTRY
-- ==========================================================================
-- ByteEls maps Flag name -> Bit element, so we can programmatically call :Set()
-- and have the UI reflect the change (not just the underlying Bit.Flags dict).
local ByteEls = {}
local function registerEl(flagName, el)
    if flagName and el then ByteEls[flagName] = el end
    return el
end
local function SetFlag(flagName, value)
    local el = ByteEls[flagName]
    if el and el.Set then
        pcall(function() el:Set(value) end)
    else
        Bit.Flags[flagName] = value
    end
end

local Window = Bit:CreateWindow({
    Name   = "Byte",
    Sub    = "da hood — discord.gg/xbyte",
    Theme  = "Midnight",
    Size   = UDim2.fromOffset(860, 560),
    Toggle = Enum.KeyCode.RightShift,
    Save   = "Byte/Controller",
    Blur   = true,
})

local Watermark = Window:AddWatermark({
    Title    = "Byte",
    ShowFPS  = true,
    ShowPing = true,
    ShowTime = true,
    Rows     = { { "Target", "none" }, { "State", "idle" } },
})

-- Live target/state updates
task.spawn(function()
    while task.wait(0.5) do
        if not Watermark then break end
        local target = (StickyPlayer and StickyPlayer.DisplayName)
                    or (selectedPlayer and selectedPlayer.DisplayName)
                    or "none"
        pcall(function() Watermark:SetRow("Target", target) end)

        local state = "idle"
        if Bit.Flags.AutoKill  then state = "auto-kill"
        elseif Bit.Flags.KillOnce then state = "killing"
        elseif Bit.Flags.Strafe   then state = "strafing"
        elseif Bit.Flags.Void     then state = "void"
        elseif Bit.Flags.GodMode  then state = "god" end
        pcall(function() Watermark:SetRow("State", state) end)
    end
end)

-- ==========================================================================
-- FLAGS (mirrors Bit.Flags so we can read state anywhere without capturing
-- element references. Every toggle/slider/dropdown with a Flag = "X" writes
-- its value to Bit.Flags["X"] automatically.)
-- ==========================================================================
local F = Bit.Flags

-- Convenience readers with defaults
local function flag(name, default)
    local v = F[name]
    if v == nil then return default end
    return v
end

-- ==========================================================================
-- TABS
-- ==========================================================================
local CombatTab    = Window:AddTab({ Name = "Combat",    Icon = "target",  Description = "silent aim, magic bullets, no cooldown" })
local StrafeTab    = Window:AddTab({ Name = "Strafe",    Icon = "swords",  Description = "ultra strafe, c-sync, bullet dodge" })
local RagebotTab   = Window:AddTab({ Name = "Ragebot",   Icon = "zap",     Description = "auto kill, retaliate, spam" })
local CharacterTab = Window:AddTab({ Name = "Character", Icon = "shield",  Description = "movement, god mode, void, offset" })
local PlayersTab   = Window:AddTab({ Name = "Players",   Icon = "star",    Description = "search, spectate, kill, fling" })
local VisualsTab   = Window:AddTab({ Name = "Visuals",   Icon = "eye",     Description = "esp, chams, world overrides" })
local MiscTab      = Window:AddTab({ Name = "Misc",      Icon = "bell",    Description = "auto shop, staff detector, chat spy" })

-- ==========================================================================
-- COMBAT TAB
-- ==========================================================================
do
    local aimSec = CombatTab:AddSection("Silent Aim", { Description = "hitbox redirect on shoot", Icon = "target" })

    aimSec:AddToggle({
        Name    = "Enable Silent Aim",
        Default = false,
        Flag    = "SilentAim",
    })

    aimSec:AddToggle({
        Name    = "Sticky Aim (target lock)",
        Default = false,
        Flag    = "StickyAim",
    })

    aimSec:AddSlider({
        Name    = "FOV Radius",
        Min     = 10, Max = 800, Default = 350, Step = 5,
        Flag    = "FovRadius",
    })

    aimSec:AddToggle({
        Name    = "Draw FOV Circle",
        Default = true,
        Flag    = "FovVisible",
    })

    aimSec:AddColorpicker({
        Name    = "FOV Color",
        Default = Color3.fromRGB(180, 152, 255),
        Flag    = "FovColor",
    })

    aimSec:AddDropdown({
        Name    = "Aim Part",
        Items   = { "HumanoidRootPart", "Head", "UpperTorso", "Torso" },
        Default = "HumanoidRootPart",
        Flag    = "AimPart",
    })

    aimSec:AddToggle({
        Name    = "Target View (spectate lock)",
        Default = false,
        Flag    = "TargetView",
    })

    local magSec = CombatTab:AddSection("Magic Bullets", { Description = "orbit-grip hit routing", Icon = "zap" })

    magSec:AddToggle({
        Name    = "Enable Magic Bullets",
        Default = false,
        Flag    = "MagicBullets",
    })

    magSec:AddSlider({
        Name    = "Safe Distance (studs)",
        Min     = 2, Max = 21, Default = 15, Step = 1,
        Flag    = "MagicSafeDist",
    })

    magSec:AddSlider({
        Name    = "Orbit Speed",
        Min     = 1, Max = 30, Default = 6, Step = 1,
        Flag    = "MagicOrbitSpeed",
    })

    local cdSec = CombatTab:AddSection("No Cooldown", { Description = "removes weapon fire delay", Icon = "gear" })

    cdSec:AddToggle({
        Name    = "Enable No Cooldown",
        Default = false,
        Flag    = "NoCooldown",
    })

    cdSec:AddToggle({
        Name    = "Reset ShootingCooldown value",
        Description = "writes weapon.ShootingCooldown = 0",
        Default = true,
        Flag    = "NoCooldownValue",
    })

    local visSec = CombatTab:AddSection("Aim Visuals", { Description = "highlight and tracer to target", Icon = "eye" })

    visSec:AddToggle({
        Name    = "Highlight Target",
        Default = false,
        Flag    = "HighlightTarget",
    })

    visSec:AddColorpicker({
        Name    = "Highlight Fill",
        Default = Color3.fromRGB(180, 50, 220),
        Flag    = "HighlightFill",
    })

    visSec:AddColorpicker({
        Name    = "Highlight Outline",
        Default = Color3.fromRGB(255, 255, 255),
        Flag    = "HighlightOutline",
    })

    visSec:AddToggle({
        Name    = "Tracer to Target",
        Default = false,
        Flag    = "TracerTarget",
    })

    visSec:AddColorpicker({
        Name    = "Tracer Color",
        Default = Color3.fromRGB(180, 152, 255),
        Flag    = "TracerColor",
    })
end


-- ==========================================================================
-- STRAFE TAB
-- ==========================================================================
do
    local strSec = StrafeTab:AddSection("Strafe Engine", { Description = "renderstepped, no delay, spherical", Icon = "swords" })

    strSec:AddToggle({
        Name    = "Enable Strafe",
        Default = false,
        Flag    = "Strafe",
    })

    strSec:AddDropdown({
        Name    = "Pattern",
        Items   = { "Orbit", "Spherical Chaos", "Zigzag", "Cross", "Figure-8" },
        Default = "Spherical Chaos",
        Flag    = "StrafePattern",
    })

    strSec:AddSlider({
        Name    = "Speed",
        Min     = 50, Max = 2000, Default = 800, Step = 10,
        Flag    = "StrafeSpeed",
    })

    strSec:AddSlider({
        Name    = "Horizontal Radius",
        Min     = 3, Max = 20, Default = 12, Step = 1,
        Flag    = "StrafeRadX",
    })

    strSec:AddSlider({
        Name    = "Vertical Radius",
        Min     = -10, Max = 20, Default = 6, Step = 1,
        Flag    = "StrafeRadY",
    })

    strSec:AddSlider({
        Name    = "Depth Radius (fwd/back)",
        Min     = 0, Max = 15, Default = 5, Step = 1,
        Flag    = "StrafeRadZ",
    })

    strSec:AddDivider()

    strSec:AddToggle({
        Name    = "Anti-Void Hard Clamp",
        Description = "never let Y drop below -400",
        Default = true,
        Flag    = "StrafeAntiVoid",
    })

    strSec:AddToggle({
        Name    = "Ping-Adaptive Prediction",
        Default = true,
        Flag    = "StrafeAutoPredict",
    })

    strSec:AddSlider({
        Name    = "Base Prediction (s)",
        Min     = 0, Max = 0.6, Default = 0.15, Step = 0.01,
        Flag    = "StrafeBasePredict",
    })

    strSec:AddDivider()

    strSec:AddToggle({
        Name    = "Strafe Rapid Fire",
        Description = "spam all equipped weapons every frame",
        Default = false,
        Flag    = "StrafeRapid",
    })

    strSec:AddToggle({
        Name    = "Face Predicted Target",
        Default = true,
        Flag    = "StrafeFaceTarget",
    })

    strSec:AddDivider()

    strSec:AddToggle({
        Name    = "Strafe View (spectate)",
        Default = false,
        Flag    = "StrafeView",
    })

    local syncSec = StrafeTab:AddSection("C-Sync", { Description = "server sees strafe, client sees you walking normal", Icon = "shield" })

    syncSec:AddToggle({
        Name    = "Enable Client Desync",
        Description = "when strafing, your local camera + character stay at your real walking position",
        Default = false,
        Flag    = "CSync",
    })

    syncSec:AddSlider({
        Name    = "Local Walk Speed",
        Min     = 16, Max = 300, Default = 60, Step = 2,
        Flag    = "CSyncSpeed",
    })

    syncSec:AddToggle({
        Name    = "Camera Follows Local (not strafe)",
        Default = true,
        Flag    = "CSyncCamLocal",
    })

    local dodgeSec = StrafeTab:AddSection("Bullet Dodge", { Description = "auto-offset perpendicular to nearest enemy aim vector", Icon = "shield" })

    dodgeSec:AddToggle({
        Name    = "Enable Bullet Dodge",
        Default = false,
        Flag    = "BulletDodge",
    })

    dodgeSec:AddSlider({
        Name    = "Dodge Force (studs offset)",
        Min     = 1, Max = 20, Default = 8, Step = 1,
        Flag    = "DodgeForce",
    })

    dodgeSec:AddSlider({
        Name    = "Trigger Distance",
        Min     = 20, Max = 200, Default = 80, Step = 5,
        Flag    = "DodgeDist",
    })

    dodgeSec:AddToggle({
        Name    = "Dodge Only Armed Enemies",
        Default = true,
        Flag    = "DodgeArmedOnly",
    })
end


-- ==========================================================================
-- RAGEBOT TAB
-- ==========================================================================
do
    local rbSec = RagebotTab:AddSection("Auto Kill", { Description = "aggressive chase-shoot-stomp state machine", Icon = "zap" })

    rbSec:AddToggle({
        Name    = "Kill Target (once)",
        Default = false,
        Flag    = "KillOnce",
    })

    rbSec:AddToggle({
        Name    = "Auto-Kill Target (loop)",
        Description = "re-locks target every respawn until disabled",
        Default = false,
        Flag    = "AutoKill",
    })

    rbSec:AddSlider({
        Name    = "Chase Range (studs)",
        Min     = 5, Max = 50, Default = 15, Step = 1,
        Flag    = "ChaseRange",
    })

    rbSec:AddSlider({
        Name    = "Stomp Delay (s)",
        Min     = 0.05, Max = 0.5, Default = 0.15, Step = 0.01,
        Flag    = "StompDelay",
    })

    rbSec:AddToggle({
        Name    = "Auto-Equip Best Weapon",
        Default = true,
        Flag    = "AutoEquipBest",
    })

    rbSec:AddToggle({
        Name    = "Multi-Weapon Burst",
        Description = "activates every equipped weapon simultaneously per frame",
        Default = true,
        Flag    = "MultiBurst",
    })

    rbSec:AddToggle({
        Name    = "Wait Out ForceField",
        Default = true,
        Flag    = "WaitFF",
    })

    rbSec:AddToggle({
        Name    = "Return to Origin on Stop",
        Default = true,
        Flag    = "ReturnOrigin",
    })

    local retSec = RagebotTab:AddSection("Retaliation", { Description = "auto-target on damage", Icon = "target" })

    retSec:AddToggle({
        Name    = "Auto Retaliate on Hit",
        Default = false,
        Flag    = "Retaliate",
    })

    retSec:AddDropdown({
        Name    = "Retaliate Mode",
        Items   = { "Kill Once", "Auto-Kill Forever", "Fling" },
        Default = "Kill Once",
        Flag    = "RetaliateMode",
    })

    retSec:AddSlider({
        Name    = "Min Damage Threshold",
        Min     = 1, Max = 100, Default = 5, Step = 1,
        Flag    = "RetaliateThreshold",
    })

    local antiSec = RagebotTab:AddSection("Anti-Stomp", { Description = "auto-reset before k.o. save tools", Icon = "shield" })

    antiSec:AddToggle({
        Name    = "Enable Anti-Stomp",
        Default = false,
        Flag    = "AntiStomp",
    })

    antiSec:AddToggle({
        Name    = "Save Tools on Reset",
        Default = true,
        Flag    = "AntiStompSaveTools",
    })

    antiSec:AddSlider({
        Name    = "Trigger HP",
        Min     = 5, Max = 50, Default = 15, Step = 1,
        Flag    = "AntiStompHP",
    })
end

-- ==========================================================================
-- CHARACTER TAB
-- ==========================================================================
do
    local moveSec = CharacterTab:AddSection("Movement", { Description = "cframe-based, no velocity", Icon = "world" })

    moveSec:AddToggle({
        Name    = "CFrame Walk",
        Default = false,
        Flag    = "CFrameWalk",
    })

    moveSec:AddSlider({
        Name    = "Walk Speed",
        Min     = 16, Max = 400, Default = 60, Step = 2,
        Flag    = "WalkSpeed",
    })

    moveSec:AddDivider()

    moveSec:AddToggle({
        Name    = "CFrame Fly",
        Default = false,
        Flag    = "CFrameFly",
    })

    moveSec:AddSlider({
        Name    = "Fly Speed",
        Min     = 16, Max = 600, Default = 80, Step = 2,
        Flag    = "FlySpeed",
    })

    moveSec:AddDivider()

    moveSec:AddToggle({
        Name    = "Noclip",
        Default = false,
        Flag    = "Noclip",
    })

    moveSec:AddToggle({
        Name    = "Infinite Jump",
        Default = false,
        Flag    = "InfJump",
    })

    moveSec:AddToggle({
        Name    = "Spinbot",
        Default = false,
        Flag    = "Spinbot",
    })

    moveSec:AddSlider({
        Name    = "Spin Speed",
        Min     = 1, Max = 200, Default = 60, Step = 1,
        Flag    = "SpinSpeed",
    })

    local godSec = CharacterTab:AddSection("God Mode", { Description = "unkillable — wipes damage modules, locks health", Icon = "shield" })

    godSec:AddToggle({
        Name    = "Enable God Mode",
        Description = "resets on toggle, wipes damage relay scripts",
        Default = false,
        Flag    = "GodMode",
    })

    godSec:AddDropdown({
        Name    = "Method",
        Items   = { "Module Wipe + Health Lock", "Void Desync", "Combined (recommended)" },
        Default = "Combined (recommended)",
        Flag    = "GodMethod",
    })

    godSec:AddToggle({
        Name    = "Nullify BodyEffects",
        Description = "kills K.O, Downed, Punched, Stunned every frame",
        Default = true,
        Flag    = "GodNullifyBE",
    })

    godSec:AddToggle({
        Name    = "Force Max Health",
        Default = true,
        Flag    = "GodMaxHealth",
    })

    godSec:AddToggle({
        Name    = "Fling Immunity (massless parts)",
        Default = true,
        Flag    = "GodMassless",
    })

    godSec:AddToggle({
        Name    = "Emergency Void on HP < 10",
        Default = true,
        Flag    = "GodEmergencyVoid",
    })

    local voidSec = CharacterTab:AddSection("Void Desync", { Description = "server-side unhittable via cframe overload", Icon = "world" })

    voidSec:AddToggle({
        Name    = "Enable Void",
        Default = false,
        Flag    = "Void",
    })

    voidSec:AddDropdown({
        Name    = "Auto Void Trigger",
        Items   = { "Off", "When Strafing", "When Ragebotting", "Always" },
        Default = "Off",
        Flag    = "AutoVoid",
    })

    local offSec = CharacterTab:AddSection("Server Offset", { Description = "hitbox desync via cframe pitch/yaw", Icon = "gear" })

    offSec:AddToggle({
        Name    = "Enable Offset Desync",
        Default = false,
        Flag    = "Offset",
    })

    offSec:AddSlider({ Name = "X Offset", Min = -100, Max = 100, Default = 0, Step = 1, Flag = "OffX" })
    offSec:AddSlider({ Name = "Y Offset", Min = -100, Max = 100, Default = 0, Step = 1, Flag = "OffY" })
    offSec:AddSlider({ Name = "Z Offset", Min = -100, Max = 100, Default = 0, Step = 1, Flag = "OffZ" })
end


-- ==========================================================================
-- PLAYERS TAB
-- ==========================================================================
local searchBox
do
    local pSec = PlayersTab:AddSection("Player Manager", { Description = "search, spectate, tp, kill, fling", Icon = "star" })

    searchBox = pSec:AddTextbox({
        Name        = "Search Player",
        Placeholder = "username or display name",
        Callback    = function(text)
            local p = getPlayer(text)
            if p then
                selectedPlayer = p
                notify("Selected", p.DisplayName .. " (@" .. p.Name .. ")", 2, "success")
            elseif text ~= "" then
                notify("Not Found", "no match for '" .. text .. "'", 2, "warn")
            end
        end,
    })

    pSec:AddButton({
        Name = "Spectate Target", ButtonText = "Spectate",
        Callback = function()
            if SpectateTarget == selectedPlayer and selectedPlayer then
                SpectateTarget = nil
                if humanoid then Camera.CameraSubject = humanoid end
                notify("Unspectated", "", 2)
            elseif selectedPlayer and selectedPlayer.Character and safeGetHum(selectedPlayer.Character) then
                SpectateTarget = selectedPlayer
                Camera.CameraSubject = safeGetHum(selectedPlayer.Character)
                notify("Spectating", selectedPlayer.DisplayName, 2, "success")
            else
                notify("Invalid", "target has no live character", 2, "warn")
            end
        end,
    })

    pSec:AddButton({
        Name = "Teleport To Target", ButtonText = "Teleport",
        Callback = function()
            local tHRP = selectedPlayer and safeGetHRP(selectedPlayer.Character)
            if tHRP and rootPart then
                rootPart.Velocity = Vector3.zero
                rootPart.RotVelocity = Vector3.zero
                rootPart.CFrame = tHRP.CFrame * CFrame.new(0, 0, 3)
            else
                notify("Missing", "target or self has no hrp", 2, "warn")
            end
        end,
    })

    pSec:AddDivider()

    local weaponList = { "Double Barrel", "Revolver", "LMG", "Rifle", "Tac Shotgun", "Shotgun",
                         "Silencer", "SMG", "P90", "Deagle", "AK47", "DrumGun", "Glock",
                         "AUG", "AR", "Knife", "Bat" }

    pSec:AddDropdown({
        Name    = "Weapons to Auto-Equip",
        Items   = weaponList,
        Multi   = true,
        Default = {},
        Flag    = "AutoEquipList",
    })

    pSec:AddDivider()

    pSec:AddToggle({
        Name    = "Fling Target",
        Default = false,
        Flag    = "FlingOnce",
    })

    pSec:AddToggle({
        Name    = "Auto-Fling Target (loop)",
        Default = false,
        Flag    = "AutoFling",
    })

    pSec:AddDropdown({
        Name    = "Fling Method",
        Items   = { "Velocity Slam", "CFrame Chain", "Angular Overload", "Combined" },
        Default = "Combined",
        Flag    = "FlingMethod",
    })

    pSec:AddDivider()

    pSec:AddButton({
        Name = "Stop All & Restore", ButtonText = "Stop All",
        Callback = function()
            if F.KillOnce  then SetFlag("KillOnce",  false) end
            if F.AutoKill  then SetFlag("AutoKill",  false) end
            if F.FlingOnce then SetFlag("FlingOnce", false) end
            if F.AutoFling then SetFlag("AutoFling", false) end
            notify("Stopped", "all actions halted", 2)
        end,
    })
end

-- ==========================================================================
-- VISUALS TAB
-- ==========================================================================
do
    local espSec = VisualsTab:AddSection("Player ESP", { Description = "billboard info per player", Icon = "eye" })

    espSec:AddToggle({ Name = "Enable ESP",       Default = false, Flag = "ESP" })
    espSec:AddColorpicker({ Name = "ESP Color",   Default = Color3.fromRGB(255, 255, 255), Flag = "ESPColor" })
    espSec:AddToggle({ Name = "Show Names",       Default = true,  Flag = "ESPNames" })
    espSec:AddDropdown({ Name = "Name Type",      Items = { "Display Name", "Username" }, Default = "Display Name", Flag = "ESPNameType" })
    espSec:AddToggle({ Name = "Show Distance",    Default = true,  Flag = "ESPDist" })
    espSec:AddToggle({ Name = "Show Health",      Default = true,  Flag = "ESPHealth" })

    local advSec = VisualsTab:AddSection("Advanced ESP", { Description = "boxes, tracers, chams", Icon = "target" })

    advSec:AddToggle({ Name = "2D Boxes",         Default = false, Flag = "Boxes" })
    advSec:AddColorpicker({ Name = "Box Color",   Default = Color3.fromRGB(255, 255, 255), Flag = "BoxColor" })
    advSec:AddToggle({ Name = "Tracers",          Default = false, Flag = "Tracers" })
    advSec:AddColorpicker({ Name = "Tracer Color", Default = Color3.fromRGB(255, 255, 255), Flag = "TracerCol" })
    advSec:AddDropdown({ Name = "Tracer Origin",  Items = { "Bottom", "Center", "Mouse" }, Default = "Bottom", Flag = "TracerOrigin" })
    advSec:AddToggle({ Name = "Chams (wallhack)", Default = false, Flag = "Chams" })
    advSec:AddColorpicker({ Name = "Cham Fill",   Default = Color3.fromRGB(180, 50, 220), Flag = "ChamsFill" })
    advSec:AddColorpicker({ Name = "Cham Outline", Default = Color3.fromRGB(255, 255, 255), Flag = "ChamsOutline" })

    local wSec = VisualsTab:AddSection("World", { Description = "lighting, fog, materials", Icon = "world" })

    wSec:AddToggle({ Name = "FullBright",              Default = false, Flag = "FullBright" })
    wSec:AddToggle({ Name = "Disable Fog",             Default = false, Flag = "NoFog" })
    wSec:AddToggle({ Name = "Disable Global Shadows",  Default = false, Flag = "NoShadows" })
    wSec:AddToggle({ Name = "Override Time",           Default = false, Flag = "OverrideTime" })
    wSec:AddSlider({ Name = "Time of Day",             Min = 0, Max = 24, Default = 14, Step = 1, Flag = "TimeOfDay" })
    wSec:AddToggle({ Name = "Override Brightness",     Default = false, Flag = "OverrideBright" })
    wSec:AddSlider({ Name = "Brightness",              Min = 0, Max = 10, Default = 2, Step = 0.1, Flag = "Brightness" })

    local camSec = VisualsTab:AddSection("Camera & FPS", { Description = "zoom, textures, particles, xray", Icon = "eye" })

    camSec:AddToggle({ Name = "Infinite Zoom",         Default = false, Flag = "InfZoom" })
    camSec:AddToggle({ Name = "Remove Textures",       Default = false, Flag = "NoTex" })
    camSec:AddToggle({ Name = "No Blur / SunRays",     Default = false, Flag = "NoBlur" })
    camSec:AddToggle({ Name = "No Particles",          Default = false, Flag = "NoPart" })
    camSec:AddToggle({ Name = "X-Ray Walls",           Default = false, Flag = "XRay" })
end

-- ==========================================================================
-- MISC TAB
-- ==========================================================================
do
    local wpSec = MiscTab:AddSection("Weapons", { Description = "auto reload, restock", Icon = "gear" })

    wpSec:AddToggle({ Name = "Auto Reload on Empty",    Default = false, Flag = "AutoReload" })
    wpSec:AddToggle({ Name = "Auto Restock Ammo",       Default = false, Flag = "AutoRestock" })
    wpSec:AddSlider({ Name = "Restock Threshold",       Min = 0, Max = 500, Default = 20, Step = 5, Flag = "RestockAt" })
    wpSec:AddSlider({ Name = "Target Ammo Amount",      Min = 10, Max = 1000, Default = 150, Step = 10, Flag = "TargetAmmo" })

    local shopSec = MiscTab:AddSection("Auto Shop", { Description = "buy weapons, food, armor on respawn", Icon = "save" })

    local weaponList = { "Double Barrel", "Revolver", "LMG", "Rifle", "Tac Shotgun", "Shotgun",
                         "Silencer", "SMG", "P90", "Deagle", "AK47", "DrumGun", "Glock",
                         "AUG", "AR", "Knife", "Bat" }
    local foodList = { "Taco", "Hamburger", "Chicken", "Pizza", "Cranberry", "Lettuce", "Popcorn" }
    local armorList = { "Fire Armor", "High Armor", "Medium Armor" }

    shopSec:AddDropdown({ Name = "Weapon", Items = weaponList, Default = "AK47", Flag = "ShopWeapon" })
    shopSec:AddButton({ Name = "Buy Weapon + Ammo", ButtonText = "Buy",
        Callback = function() _G.ByteBuyItem("Weapons", flag("ShopWeapon", "AK47"), false) end })
    shopSec:AddToggle({ Name = "Auto Buy Weapon on Respawn", Default = false, Flag = "AutoBuyWeapon" })

    shopSec:AddDivider()

    shopSec:AddDropdown({ Name = "Food", Items = foodList, Default = "Hamburger", Flag = "ShopFood" })
    shopSec:AddButton({ Name = "Buy Food", ButtonText = "Buy",
        Callback = function() _G.ByteBuyItem("Food", flag("ShopFood", "Hamburger"), false) end })
    shopSec:AddToggle({ Name = "Auto Buy Food on Respawn", Default = false, Flag = "AutoBuyFood" })

    shopSec:AddDivider()

    shopSec:AddDropdown({ Name = "Armor", Items = armorList, Default = "High Armor", Flag = "ShopArmor" })
    shopSec:AddButton({ Name = "Buy Armor", ButtonText = "Buy",
        Callback = function() _G.ByteBuyItem("Armor", flag("ShopArmor", "High Armor"), false) end })
    shopSec:AddToggle({ Name = "Auto Buy Armor on Respawn", Default = false, Flag = "AutoBuyArmor" })

    local afkSec = MiscTab:AddSection("Client", { Description = "anti-afk, rejoin", Icon = "bell" })

    afkSec:AddToggle({ Name = "Anti-AFK", Default = false, Flag = "AntiAFK" })
    afkSec:AddButton({
        Name = "Rejoin Server", ButtonText = "Rejoin",
        Callback = function()
            local ok = pcall(function()
                if #Players:GetPlayers() <= 1 then
                    LocalPlayer:Kick("\nRejoining...")
                    task.wait()
                    TeleportService:Teleport(game.PlaceId, LocalPlayer)
                else
                    TeleportService:TeleportToPlaceInstance(game.PlaceId, game.JobId, LocalPlayer)
                end
            end)
            if not ok then notify("Rejoin failed", "teleport blocked", 3, "warn") end
        end,
    })

    local staffSec = MiscTab:AddSection("Staff Detector", { Description = "scan for group members", Icon = "shield" })

    staffSec:AddToggle({ Name = "Enable Staff Detector", Default = false, Flag = "StaffDetect" })
    staffSec:AddSlider({ Name = "Group ID", Min = 1, Max = 100000000, Default = 10604500, Step = 1, Flag = "StaffGroup" })
    staffSec:AddDropdown({ Name = "Action", Items = { "Notify Me", "Kick Me" }, Default = "Notify Me", Flag = "StaffAction" })

    local chatSec = MiscTab:AddSection("Chat Spy", { Description = "log hidden messages", Icon = "scroll" })

    chatSec:AddToggle({ Name = "Enable Chat Spy", Default = false, Flag = "ChatSpy" })
    chatSec:AddToggle({ Name = "Log System / Server Messages", Default = false, Flag = "ChatSpyLog" })
end

-- Settings tab last
Window:AddSettingsTab("Settings")

-- ==========================================================================
-- KEYBIND MANAGER
-- ==========================================================================
local KeybindManager = {
    binds     = {},   -- [label] = entry
    order     = {},   -- ordered labels
    keyMap    = {},   -- [KeyCode] = { entry, ... }
    listeners = {},
}

function KeybindManager:register(entry)
    if self.binds[entry.label] then
        for k, v in pairs(entry) do self.binds[entry.label][k] = v end
    else
        self.binds[entry.label] = entry
        table.insert(self.order, entry.label)
    end
    self:rebuildKeyMap()
    self:notifyChange()
end

function KeybindManager:rebind(label, newKey)
    local e = self.binds[label]
    if not e then return end
    e.key = newKey
    self:rebuildKeyMap()
    self:notifyChange()
end

function KeybindManager:rebuildKeyMap()
    self.keyMap = {}
    for _, label in ipairs(self.order) do
        local e = self.binds[label]
        if e and e.key and e.key ~= Enum.KeyCode.Unknown then
            self.keyMap[e.key] = self.keyMap[e.key] or {}
            table.insert(self.keyMap[e.key], e)
        end
    end
end

function KeybindManager:onChange(fn) table.insert(self.listeners, fn) end
function KeybindManager:notifyChange()
    for _, fn in ipairs(self.listeners) do pcall(fn) end
end

function KeybindManager:fire(keyCode)
    local list = self.keyMap[keyCode]
    if not list then return end
    for _, e in ipairs(list) do
        if e.flag then
            local cur = Bit.Flags[e.flag]
            if type(cur) == "boolean" then
                SetFlag(e.flag, not cur)
                notify(e.label, (not cur) and "on" or "off", 1.2,
                    (not cur) and "success" or "info")
            end
        end
        if e.action then pcall(e.action) end
    end
end

-- Global input dispatcher. Skip if a text box is focused or a rebind capture
-- is in progress (the AddKeybind picker sets _G.__ByteRebindWaiting).
UserInputService.InputBegan:Connect(function(input, gp)
    if gp then return end
    if not scriptActive then return end
    if _G.__ByteRebindWaiting then return end
    if UserInputService:GetFocusedTextBox() then return end
    if input.UserInputType == Enum.UserInputType.Keyboard then
        KeybindManager:fire(input.KeyCode)
    end
end)

-- ==========================================================================
-- KEYBIND BAR — separate ScreenGui, own DisplayOrder, own lifecycle
-- ==========================================================================
local KeybindBar = { visible = true, minimized = false, rows = {} }

do
    local theme = Window.Theme

    local sg = Instance.new("ScreenGui")
    sg.Name           = "ByteKeybindBar"
    sg.ResetOnSpawn   = false
    sg.IgnoreGuiInset = true
    sg.ZIndexBehavior = Enum.ZIndexBehavior.Sibling
    sg.DisplayOrder   = 2147483642
    pcall(function()
        if syn and syn.protect_gui then syn.protect_gui(sg) end
    end)
    if gethui then
        local ok, hui = pcall(gethui)
        if ok and hui then sg.Parent = hui end
    end
    if not sg.Parent then
        local ok = pcall(function() sg.Parent = CoreGui end)
        if not ok or sg.Parent ~= CoreGui then
            sg.Parent = LocalPlayer:FindFirstChildOfClass("PlayerGui")
        end
    end
    KeybindBar.Gui = sg

    local root = Instance.new("Frame")
    root.Name             = "Root"
    root.Parent           = sg
    root.Position         = UDim2.fromOffset(24, 300)
    root.Size             = UDim2.fromOffset(240, 44)
    root.AutomaticSize    = Enum.AutomaticSize.Y
    root.BackgroundColor3 = theme.Card
    root.BorderSizePixel  = 0
    KeybindBar.Root = root

    local corner = Instance.new("UICorner")
    corner.CornerRadius = UDim.new(0, theme.CornerR)
    corner.Parent = root

    local stroke = Instance.new("UIStroke")
    stroke.Color        = theme.BorderHi
    stroke.Thickness    = 1
    stroke.Transparency = 0.4
    stroke.Parent       = root

    local shadow = Instance.new("ImageLabel")
    shadow.BackgroundTransparency = 1
    shadow.Image             = "rbxassetid://5028857084"
    shadow.ImageTransparency = 0.7
    shadow.ImageColor3       = Color3.new(0, 0, 0)
    shadow.ScaleType         = Enum.ScaleType.Slice
    shadow.SliceCenter       = Rect.new(24, 24, 276, 276)
    shadow.Size              = UDim2.new(1, 48, 1, 48)
    shadow.Position          = UDim2.new(0, -24, 0, -24)
    shadow.ZIndex            = 0
    shadow.Parent            = root

    local grad = Instance.new("UIGradient")
    grad.Color = ColorSequence.new({
        ColorSequenceKeypoint.new(0, theme.Card),
        ColorSequenceKeypoint.new(1, theme.CardAlt),
    })
    grad.Rotation = 135
    grad.Parent   = root

    local accentEdge = Instance.new("Frame")
    accentEdge.Parent           = root
    accentEdge.BackgroundColor3 = theme.Accent
    accentEdge.BorderSizePixel  = 0
    accentEdge.Position         = UDim2.fromOffset(10, 0)
    accentEdge.Size             = UDim2.new(1, -20, 0, 2)
    local ec = Instance.new("UICorner"); ec.CornerRadius = UDim.new(0, 1); ec.Parent = accentEdge
    local eg = Instance.new("UIGradient")
    eg.Color = ColorSequence.new({
        ColorSequenceKeypoint.new(0,   theme.AccentDim),
        ColorSequenceKeypoint.new(0.5, theme.AccentGlow),
        ColorSequenceKeypoint.new(1,   theme.AccentDim),
    })
    eg.Parent = accentEdge

    -- Header row (drag anchor + title + minimize btn)
    local header = Instance.new("Frame")
    header.Parent                 = root
    header.BackgroundTransparency = 1
    header.Position               = UDim2.fromOffset(0, 4)
    header.Size                   = UDim2.new(1, 0, 0, 30)

    local title = Instance.new("TextLabel")
    title.Parent                 = header
    title.BackgroundTransparency = 1
    title.Position               = UDim2.fromOffset(14, 0)
    title.Size                   = UDim2.new(1, -80, 1, 0)
    title.Font                   = theme.FontBlack
    title.Text                   = "Keybinds"
    title.TextColor3             = theme.TextBright
    title.TextSize               = 14
    title.TextXAlignment         = Enum.TextXAlignment.Left

    local subtitle = Instance.new("TextLabel")
    subtitle.Parent                 = header
    subtitle.BackgroundTransparency = 1
    subtitle.Position               = UDim2.fromOffset(14, 16)
    subtitle.Size                   = UDim2.new(1, -80, 0, 12)
    subtitle.Font                   = theme.Font
    subtitle.Text                   = "0 bound"
    subtitle.TextColor3             = theme.TextMute
    subtitle.TextSize               = 10
    subtitle.TextXAlignment         = Enum.TextXAlignment.Left
    KeybindBar.Subtitle = subtitle

    local minBtn = Instance.new("TextButton")
    minBtn.Parent            = header
    minBtn.AnchorPoint       = Vector2.new(1, 0.5)
    minBtn.Position          = UDim2.new(1, -8, 0.5, 0)
    minBtn.Size              = UDim2.fromOffset(22, 22)
    minBtn.BackgroundColor3  = theme.Field
    minBtn.BorderSizePixel   = 0
    minBtn.Font              = theme.FontBold
    minBtn.Text              = "\u{2013}"
    minBtn.TextColor3        = theme.TextDim
    minBtn.TextSize          = 14
    minBtn.AutoButtonColor   = false
    local mc = Instance.new("UICorner"); mc.CornerRadius = UDim.new(0, 6); mc.Parent = minBtn

    local divider = Instance.new("Frame")
    divider.Parent           = root
    divider.BackgroundColor3 = theme.Border
    divider.BorderSizePixel  = 0
    divider.Position         = UDim2.fromOffset(14, 36)
    divider.Size             = UDim2.new(1, -28, 0, 1)

    local rowsContainer = Instance.new("Frame")
    rowsContainer.Parent                 = root
    rowsContainer.BackgroundTransparency = 1
    rowsContainer.Position               = UDim2.fromOffset(0, 42)
    rowsContainer.Size                   = UDim2.new(1, 0, 0, 0)
    rowsContainer.AutomaticSize          = Enum.AutomaticSize.Y
    KeybindBar.RowsContainer = rowsContainer

    local padding = Instance.new("UIPadding")
    padding.PaddingLeft   = UDim.new(0, 12)
    padding.PaddingRight  = UDim.new(0, 12)
    padding.PaddingBottom = UDim.new(0, 10)
    padding.Parent = rowsContainer

    local layout = Instance.new("UIListLayout")
    layout.Padding    = UDim.new(0, 3)
    layout.SortOrder  = Enum.SortOrder.LayoutOrder
    layout.Parent     = rowsContainer

    -- Draggable via header (skip drag if user is on the minimize btn)
    do
        local dragging, startInput, startPos
        header.InputBegan:Connect(function(input)
            if input.UserInputType == Enum.UserInputType.MouseButton1
            or input.UserInputType == Enum.UserInputType.Touch then
                -- ignore clicks in the minimize button region
                if input.Position.X > (header.AbsolutePosition.X + header.AbsoluteSize.X - 40) then return end
                dragging   = true
                startInput = input.Position
                startPos   = root.Position
                input.Changed:Connect(function()
                    if input.UserInputState == Enum.UserInputState.End then dragging = false end
                end)
            end
        end)
        UserInputService.InputChanged:Connect(function(input)
            if not dragging then return end
            if input.UserInputType == Enum.UserInputType.MouseMovement
            or input.UserInputType == Enum.UserInputType.Touch then
                local d = input.Position - startInput
                root.Position = UDim2.new(
                    startPos.X.Scale, startPos.X.Offset + d.X,
                    startPos.Y.Scale, startPos.Y.Offset + d.Y
                )
            end
        end)
    end

    function KeybindBar:setMinimized(v)
        self.minimized = v
        rowsContainer.Visible = not v
        divider.Visible = not v
        minBtn.Text = v and "+" or "\u{2013}"
    end
    function KeybindBar:toggleMinimize() self:setMinimized(not self.minimized) end
    function KeybindBar:setVisible(v) self.visible = v; root.Visible = v end
    function KeybindBar:toggleVisible() self:setVisible(not self.visible) end

    minBtn.MouseButton1Click:Connect(function() KeybindBar:toggleMinimize() end)

    local function ensureRow(label)
        local r = KeybindBar.rows[label]
        if r then return r end
        r = {}

        r.frame = Instance.new("Frame")
        r.frame.Parent                 = rowsContainer
        r.frame.BackgroundTransparency = 1
        r.frame.Size                   = UDim2.new(1, 0, 0, 16)
        r.frame.LayoutOrder            = #KeybindManager.order

        r.dot = Instance.new("Frame")
        r.dot.Parent           = r.frame
        r.dot.BackgroundColor3 = theme.TextMute
        r.dot.BorderSizePixel  = 0
        r.dot.Position         = UDim2.fromOffset(0, 6)
        r.dot.Size             = UDim2.fromOffset(5, 5)
        local dc = Instance.new("UICorner"); dc.CornerRadius = UDim.new(1, 0); dc.Parent = r.dot

        r.label = Instance.new("TextLabel")
        r.label.Parent                 = r.frame
        r.label.BackgroundTransparency = 1
        r.label.Position               = UDim2.fromOffset(12, 0)
        r.label.Size                   = UDim2.new(1, -80, 1, 0)
        r.label.Font                   = theme.FontMedium
        r.label.Text                   = label
        r.label.TextColor3             = theme.TextDim
        r.label.TextSize               = 11
        r.label.TextXAlignment         = Enum.TextXAlignment.Left
        r.label.TextTruncate           = Enum.TextTruncate.AtEnd

        r.key = Instance.new("TextLabel")
        r.key.Parent           = r.frame
        r.key.BackgroundColor3 = theme.Field
        r.key.BorderSizePixel  = 0
        r.key.AnchorPoint      = Vector2.new(1, 0.5)
        r.key.Position         = UDim2.new(1, 0, 0.5, 0)
        r.key.Size             = UDim2.fromOffset(66, 14)
        r.key.Font             = theme.FontMono
        r.key.Text             = ""
        r.key.TextColor3       = theme.Accent
        r.key.TextSize         = 10
        local kc = Instance.new("UICorner"); kc.CornerRadius = UDim.new(0, 4); kc.Parent = r.key

        KeybindBar.rows[label] = r
        return r
    end

    function KeybindBar:refresh()
        local shown = 0
        for _, label in ipairs(KeybindManager.order) do
            local e = KeybindManager.binds[label]
            local r = ensureRow(label)
            local hasKey = e.key and e.key ~= Enum.KeyCode.Unknown
            if hasKey then
                r.frame.Visible = true
                r.key.Text = e.key.Name
                shown = shown + 1
                local isOn
                if e.flag then
                    local v = Bit.Flags[e.flag]
                    if type(v) == "boolean" then isOn = v end
                end
                if isOn == true then
                    r.dot.BackgroundColor3 = theme.Success
                    r.label.TextColor3 = theme.Text
                elseif isOn == false then
                    r.dot.BackgroundColor3 = theme.TextMute
                    r.label.TextColor3 = theme.TextDim
                else
                    r.dot.BackgroundColor3 = theme.Accent
                    r.label.TextColor3 = theme.TextDim
                end
            else
                r.frame.Visible = false
            end
        end
        subtitle.Text = shown .. " bound"
    end

    KeybindManager:onChange(function() KeybindBar:refresh() end)

    -- Poll to keep on/off dots in sync with flag changes made elsewhere
    task.spawn(function()
        while KeybindBar.Gui and KeybindBar.Gui.Parent do
            KeybindBar:refresh()
            task.wait(0.25)
        end
    end)
end

-- ==========================================================================
-- KEYBINDS TAB
-- ==========================================================================
local KeybindsTab = Window:AddTab({
    Name        = "Keybinds",
    Icon        = "keybind",
    Description = "bind any feature to a key — toggle without clicking",
})

local function BindToggle(section, label, flagName, defaultKey, category)
    local el = section:AddKeybind({
        Name     = label,
        Default  = defaultKey or Enum.KeyCode.Unknown,
        Callback = function(k) KeybindManager:rebind(label, k) end,
    })
    KeybindManager:register({
        label    = label,
        key      = defaultKey or Enum.KeyCode.Unknown,
        category = category,
        flag     = flagName,
        isToggle = true,
    })
    return el
end
local function BindAction(section, label, actionFn, defaultKey, category)
    local el = section:AddKeybind({
        Name     = label,
        Default  = defaultKey or Enum.KeyCode.Unknown,
        Callback = function(k) KeybindManager:rebind(label, k) end,
    })
    KeybindManager:register({
        label    = label,
        key      = defaultKey or Enum.KeyCode.Unknown,
        category = category,
        action   = actionFn,
    })
    return el
end

-- INTERFACE
do
    local sec = KeybindsTab:AddSection("Interface", {
        Description = "window, bar, panic — never leaves you stuck",
        Icon        = "gear",
    })
    BindAction(sec, "Toggle UI",         function() Window:Toggle() end,        Enum.KeyCode.RightShift,  "Interface")
    BindAction(sec, "Minimize UI",       function() Window:Minimize() end,      Enum.KeyCode.RightControl,"Interface")
    BindAction(sec, "Show UI",           function() Window:Toggle(true) end,    Enum.KeyCode.Unknown,     "Interface")
    BindAction(sec, "Toggle Keybind Bar",function() KeybindBar:toggleVisible() end, Enum.KeyCode.RightAlt,"Interface")
    BindAction(sec, "Minimize Bar",      function() KeybindBar:toggleMinimize() end,Enum.KeyCode.Unknown, "Interface")
    BindAction(sec, "PANIC (stop all)", function()
        local killList = {
            "SilentAim","StickyAim","MagicBullets","NoCooldown",
            "Strafe","StrafeRapid","BulletDodge","CSync",
            "KillOnce","AutoKill","FlingOnce","AutoFling","Retaliate",
            "CFrameFly","CFrameWalk","Noclip","Spinbot","Void","Offset",
        }
        for _, f in ipairs(killList) do
            if F[f] then SetFlag(f, false) end
        end
        notify("PANIC", "all combat + movement disabled", 2, "warn")
    end, Enum.KeyCode.End, "Interface")
end

-- COMBAT
do
    local sec = KeybindsTab:AddSection("Combat", { Description="silent aim, magic, cooldown, visuals", Icon="target" })
    BindToggle(sec, "Silent Aim",       "SilentAim",       Enum.KeyCode.F1,      "Combat")
    BindToggle(sec, "Sticky Aim",       "StickyAim",       Enum.KeyCode.Unknown, "Combat")
    BindToggle(sec, "FOV Circle",       "FovVisible",      Enum.KeyCode.Unknown, "Combat")
    BindToggle(sec, "Target View",      "TargetView",      Enum.KeyCode.Unknown, "Combat")
    BindToggle(sec, "Magic Bullets",    "MagicBullets",    Enum.KeyCode.F2,      "Combat")
    BindToggle(sec, "No Cooldown",      "NoCooldown",      Enum.KeyCode.F3,      "Combat")
    BindToggle(sec, "Highlight Target", "HighlightTarget", Enum.KeyCode.Unknown, "Combat")
    BindToggle(sec, "Tracer to Target", "TracerTarget",    Enum.KeyCode.Unknown, "Combat")
end

-- STRAFE
do
    local sec = KeybindsTab:AddSection("Strafe", { Description="strafe engine, sync, dodge", Icon="swords" })
    BindToggle(sec, "Strafe",            "Strafe",           Enum.KeyCode.F4,      "Strafe")
    BindToggle(sec, "Strafe Rapid Fire", "StrafeRapid",      Enum.KeyCode.Unknown, "Strafe")
    BindToggle(sec, "Face Target",       "StrafeFaceTarget", Enum.KeyCode.Unknown, "Strafe")
    BindToggle(sec, "Strafe View",       "StrafeView",       Enum.KeyCode.Unknown, "Strafe")
    BindToggle(sec, "C-Sync",            "CSync",            Enum.KeyCode.F5,      "Strafe")
    BindToggle(sec, "Bullet Dodge",      "BulletDodge",      Enum.KeyCode.F6,      "Strafe")
end

-- RAGEBOT
do
    local sec = KeybindsTab:AddSection("Ragebot", { Description="kill, auto-kill, retaliate, fling, anti-stomp", Icon="zap" })
    BindToggle(sec, "Kill Target (once)","KillOnce",  Enum.KeyCode.F7,      "Ragebot")
    BindToggle(sec, "Auto-Kill (loop)",  "AutoKill",  Enum.KeyCode.F8,      "Ragebot")
    BindToggle(sec, "Retaliate on Hit",  "Retaliate", Enum.KeyCode.Unknown, "Ragebot")
    BindToggle(sec, "Anti-Stomp",        "AntiStomp", Enum.KeyCode.Unknown, "Ragebot")
    BindToggle(sec, "Fling Target",      "FlingOnce", Enum.KeyCode.Unknown, "Ragebot")
    BindToggle(sec, "Auto-Fling",        "AutoFling", Enum.KeyCode.Unknown, "Ragebot")
end

-- CHARACTER
do
    local sec = KeybindsTab:AddSection("Character", { Description="movement, god, void, offset", Icon="shield" })
    BindToggle(sec, "CFrame Walk",   "CFrameWalk", Enum.KeyCode.Unknown, "Character")
    BindToggle(sec, "CFrame Fly",    "CFrameFly",  Enum.KeyCode.F,       "Character")
    BindToggle(sec, "Noclip",        "Noclip",     Enum.KeyCode.N,       "Character")
    BindToggle(sec, "Infinite Jump", "InfJump",    Enum.KeyCode.Unknown, "Character")
    BindToggle(sec, "Spinbot",       "Spinbot",    Enum.KeyCode.Unknown, "Character")
    BindToggle(sec, "God Mode",      "GodMode",    Enum.KeyCode.G,       "Character")
    BindToggle(sec, "Void Desync",   "Void",       Enum.KeyCode.V,       "Character")
    BindToggle(sec, "Offset Desync", "Offset",     Enum.KeyCode.Unknown, "Character")
end

-- VISUALS
do
    local sec = KeybindsTab:AddSection("Visuals", { Description="esp, boxes, tracers, chams, world", Icon="eye" })
    BindToggle(sec, "ESP",             "ESP",        Enum.KeyCode.Unknown, "Visuals")
    BindToggle(sec, "2D Boxes",        "Boxes",      Enum.KeyCode.Unknown, "Visuals")
    BindToggle(sec, "Tracers",         "Tracers",    Enum.KeyCode.Unknown, "Visuals")
    BindToggle(sec, "Chams",           "Chams",      Enum.KeyCode.Unknown, "Visuals")
    BindToggle(sec, "FullBright",      "FullBright", Enum.KeyCode.B,       "Visuals")
    BindToggle(sec, "No Fog",          "NoFog",      Enum.KeyCode.Unknown, "Visuals")
    BindToggle(sec, "No Shadows",      "NoShadows",  Enum.KeyCode.Unknown, "Visuals")
    BindToggle(sec, "Infinite Zoom",   "InfZoom",    Enum.KeyCode.Unknown, "Visuals")
    BindToggle(sec, "X-Ray Walls",     "XRay",       Enum.KeyCode.X,       "Visuals")
end

-- MISC
do
    local sec = KeybindsTab:AddSection("Misc", { Description="reload, restock, afk, chat spy", Icon="bell" })
    BindToggle(sec, "Auto Reload",    "AutoReload",  Enum.KeyCode.Unknown, "Misc")
    BindToggle(sec, "Auto Restock",   "AutoRestock", Enum.KeyCode.Unknown, "Misc")
    BindToggle(sec, "Anti-AFK",       "AntiAFK",     Enum.KeyCode.Unknown, "Misc")
    BindToggle(sec, "Staff Detector", "StaffDetect", Enum.KeyCode.Unknown, "Misc")
    BindToggle(sec, "Chat Spy",       "ChatSpy",     Enum.KeyCode.Unknown, "Misc")
end

-- HELP
do
    local sec = KeybindsTab:AddSection("How keybinds work", { Description="tips", Icon="info" })
    sec:AddParagraph({
        Title = "Quick reference",
        Text  = "Click a keybind box then press any key to rebind. "
             .. "Rows set to Unknown are unbound and won't fire.\n\n"
             .. "Toggle-flag binds flip on/off; action binds run once. "
             .. "The floating Keybind Bar shows every bound feature with a "
             .. "live state dot (green = ON, dim = OFF).\n\n"
             .. "The Bar lives in its own layer — pressing Toggle UI hides "
             .. "only the main window. Use Toggle Keybind Bar (default "
             .. "RightAlt) to hide the bar itself, or its \u{2013} button "
             .. "to just minimize it.",
    })
end

-- Auto-register every element that has a Flag — walk the tab/section/element tree.
-- This lets SetFlag(name, value) update the visual state, not just the flag dict.
for _, tab in ipairs(Window.Tabs) do
    for _, sec in ipairs(tab.Sections or {}) do
        for _, el in ipairs(sec.Elements or {}) do
            if el.Flag then registerEl(el.Flag, el) end
        end
    end
end


-- ==========================================================================
-- SPOOF SHOT (GunHandler shim + spoofed hit routing)
-- ==========================================================================
local function PerformSpoofShot(weapon, targetPos)
    if not weapon or not weapon.Parent then return end
    local handle = weapon:FindFirstChild("Handle")
    local remoteEvent = weapon:FindFirstChild("RemoteEvent")
    local mainEvent = ReplicatedStorage:FindFirstChild("MainEvent")
    if not handle or not remoteEvent or not mainEvent or not gunHandler then
        pcall(function() weapon:Activate() end)
        return
    end

    local set_identity = setidentity or setthreadcontext or setthreadidentity or function() end
    local get_identity = getidentity or getthreadcontext or function() return 7 end
    local current_id = get_identity()

    pcall(function() set_identity(2) end)
    local mod
    pcall(function() mod = getrenv().require(ReplicatedStorage.Modules.GunHandler) end)
    mod = mod or gunHandler

    local muzzlePos = (handle.CFrame * CFrame.new(-1, 0.4, 0)).Position
    local def = weapon:FindFirstChild("Default")
    if def and def:FindFirstChild("Mesh") and def.Mesh:FindFirstChild("Muzzle") then
        muzzlePos = def.Mesh.Muzzle.WorldPosition
    end

    local range = weapon:FindFirstChild("Range") and weapon.Range.Value or 100

    pcall(function() remoteEvent:FireServer("Shoot") end)
    local v17, v18, v19
    local ok = pcall(function()
        v17, v18, v19 = mod.shoot({
            ["Shooter"]      = character,
            ["Handle"]       = handle,
            ["ForcedOrigin"] = muzzlePos,
            ["AimPosition"]  = targetPos,
            ["BeamColor"]    = Color3.new(1, 0.545, 0.149),
            ["Range"]        = range,
        })
    end)
    pcall(function() set_identity(current_id) end)

    if ok and v17 then
        pcall(function() mainEvent:FireServer("ShootGun", handle, muzzlePos, v17, v18, v19) end)
        pcall(function() remoteEvent:FireServer() end)
    else
        pcall(function() weapon:Activate() end)
    end
end

-- ==========================================================================
-- DRAWINGS
-- ==========================================================================
local FOVCircle = Drawing.new("Circle")
FOVCircle.Thickness = 1.5
FOVCircle.Filled = false
FOVCircle.Visible = false

local TargetTracer = Drawing.new("Line")
TargetTracer.Thickness = 1.5
TargetTracer.Visible = false

local TargetHighlight = Instance.new("Highlight")
TargetHighlight.FillTransparency = 0.5
TargetHighlight.OutlineTransparency = 0
TargetHighlight.Enabled = false
do
    local ok, parent = pcall(function() return (gethui and gethui()) or game:GetService("CoreGui") end)
    TargetHighlight.Parent = (ok and parent) or workspace
end

-- ==========================================================================
-- TARGET SEARCH
-- ==========================================================================
local function ChooseAimPart(char)
    if not char then return nil end
    local part = flag("AimPart", "HumanoidRootPart")
    local p = char:FindFirstChild(part)
    return p or char:FindFirstChild("HumanoidRootPart") or char:FindFirstChild("Head")
end

local function FindTargetInFOV()
    local radius = flag("FovRadius", 350)
    local closestDist = radius
    local closest = nil
    local mousePos = UserInputService:GetMouseLocation()

    for _, p in ipairs(Players:GetPlayers()) do
        if p ~= LocalPlayer and p.Character then
            local aim = ChooseAimPart(p.Character)
            if aim and IsValidTarget(aim) then
                local sp, on = Camera:WorldToViewportPoint(aim.Position)
                if on then
                    local d = (Vector2.new(sp.X, sp.Y) - mousePos).Magnitude
                    if d < closestDist then
                        closestDist = d
                        closest = aim
                    end
                end
            end
        end
    end
    return closest
end

local function GetClosestTarget()
    -- Ragebot lock takes priority over silent aim
    if (flag("KillOnce", false) or flag("AutoKill", false)) and selectedPlayer then
        StickyPlayer = selectedPlayer
    end

    if flag("StickyAim", false) then
        if StickyPlayer then
            if not StickyPlayer.Parent then
                StickyPlayer, StickyTarget = nil, nil
                return nil
            end
            local aim = ChooseAimPart(StickyPlayer.Character)
            if IsValidTarget(aim) then
                StickyTarget = aim
                return aim
            end
            StickyTarget = nil
            return nil
        else
            local aim = FindTargetInFOV()
            if aim and aim.Parent then
                StickyPlayer = Players:GetPlayerFromCharacter(aim.Parent)
            end
            StickyTarget = aim
            return aim
        end
    end

    StickyPlayer = nil
    StickyTarget = nil
    return FindTargetInFOV()
end

-- ==========================================================================
-- GUNHANDLER HOOKS
-- ==========================================================================
local oldShoot, oldGetCanShoot
if gunHandler then
    pcall(function() setreadonly(gunHandler, false) end)
    oldShoot = gunHandler.shoot
    oldGetCanShoot = gunHandler.getCanShoot

    gunHandler.shoot = function(args, ...)
        if scriptActive and flag("SilentAim", false) and type(args) == "table" and args.AimPosition then
            local tgt = GetClosestTarget()
            if tgt then args.AimPosition = tgt.Position end
        end
        return oldShoot(args, ...)
    end

    gunHandler.getCanShoot = function(...)
        if scriptActive and flag("NoCooldown", false) then return true end
        return oldGetCanShoot(...)
    end
end

-- ==========================================================================
-- NO COOLDOWN VALUE PATCH
-- ==========================================================================
local origCooldowns = {}
local function applyNoCD(tool)
    if not (tool and tool:IsA("Tool")) then return end
    local cd = tool:FindFirstChild("ShootingCooldown")
    if cd then
        origCooldowns[tool] = origCooldowns[tool] or cd.Value
        cd.Value = 0
    end
end
local function restoreCD(tool)
    if not (tool and tool:IsA("Tool")) then return end
    local cd = tool:FindFirstChild("ShootingCooldown")
    if cd and origCooldowns[tool] then cd.Value = origCooldowns[tool] end
end

if LocalPlayer:FindFirstChild("Backpack") then
    LocalPlayer.Backpack.ChildAdded:Connect(function(c)
        task.wait(0.1)
        if flag("NoCooldown", false) and flag("NoCooldownValue", true) then applyNoCD(c) end
    end)
end


-- ==========================================================================
-- SHARED DESYNC STATE
-- ==========================================================================
-- localCFrame / localVelocity: what the CLIENT thinks it is at (for c-sync and desync restore).
-- writing to root.CFrame in Heartbeat = server sees that.
-- writing to root.CFrame in RenderStepped BEFORE render = client sees that.
-- combined = server sees strafe/void, client sees walking normal.
local localCFrame, localVelocity
local isSpamVoiding = false
local strafeTheta   = 0
local strafePhi     = 0
local strafeZig     = 1
local originalVoidPos, originalOffsetPos, originalKillPos

-- ==========================================================================
-- BULLET DODGE — compute perpendicular offset from nearest enemy aim vector
-- ==========================================================================
local function ComputeBulletDodgeOffset(myPos)
    if not flag("BulletDodge", false) then return Vector3.zero end
    local trigDist = flag("DodgeDist", 80)
    local armedOnly = flag("DodgeArmedOnly", true)
    local force = flag("DodgeForce", 8)

    local dangerVec = Vector3.zero
    for _, p in ipairs(Players:GetPlayers()) do
        if p ~= LocalPlayer and p.Character then
            local hrp = safeGetHRP(p.Character)
            if hrp then
                local d = (hrp.Position - myPos).Magnitude
                if d < trigDist then
                    local armed = false
                    for _, t in ipairs(p.Character:GetChildren()) do
                        if t:IsA("Tool") then armed = true break end
                    end
                    if (not armedOnly) or armed then
                        -- Enemy aim direction: from their HRP toward their look
                        local look = hrp.CFrame.LookVector
                        -- The perpendicular direction (in horizontal plane) to their aim
                        local perp = Vector3.new(-look.Z, 0, look.X).Unit
                        -- Weight by 1/distance so closer enemies dominate
                        local w = 1 / math.max(d, 1)
                        dangerVec = dangerVec + (perp * w)
                    end
                end
            end
        end
    end

    if dangerVec.Magnitude < 0.001 then return Vector3.zero end
    return dangerVec.Unit * force
end

-- ==========================================================================
-- STRAFE OFFSET COMPUTATION (per pattern)
-- ==========================================================================
local function GetStrafeOffset(dt)
    local pattern = flag("StrafePattern", "Spherical Chaos")
    local speed   = flag("StrafeSpeed",   800) / 100
    local rx      = flag("StrafeRadX",    12)
    local ry      = flag("StrafeRadY",    6)
    local rz      = flag("StrafeRadZ",    5)

    strafeTheta = strafeTheta + dt * speed
    strafePhi   = strafePhi   + dt * speed * 0.73  -- non-harmonic for chaos

    if pattern == "Orbit" then
        return Vector3.new(math.cos(strafeTheta) * rx, ry, math.sin(strafeTheta) * rx)
    elseif pattern == "Spherical Chaos" then
        local ox = math.cos(strafeTheta) * math.cos(strafePhi) * rx
        local oz = math.sin(strafeTheta) * math.cos(strafePhi) * rx
        local oy = math.sin(strafePhi * 1.3) * ry
        local depthKick = math.sin(strafeTheta * 2.1) * rz
        return Vector3.new(ox + depthKick * 0.3, oy, oz - depthKick * 0.3)
    elseif pattern == "Zigzag" then
        if math.floor(strafeTheta) % 2 ~= math.floor(strafeTheta - dt * speed) % 2 then
            strafeZig = -strafeZig
        end
        return Vector3.new(strafeZig * rx, ry + math.sin(strafeTheta * 3) * 2, math.sin(strafeTheta) * rz)
    elseif pattern == "Cross" then
        local sw = math.floor(strafeTheta * 2) % 4
        if sw == 0 then return Vector3.new(rx, ry, 0)
        elseif sw == 1 then return Vector3.new(0, ry, rx)
        elseif sw == 2 then return Vector3.new(-rx, ry, 0)
        else return Vector3.new(0, ry, -rx) end
    elseif pattern == "Figure-8" then
        local t = strafeTheta
        return Vector3.new(math.sin(t) * rx, ry, math.sin(t * 2) * rx * 0.6)
    end
    return Vector3.new(math.cos(strafeTheta) * rx, ry, math.sin(strafeTheta) * rx)
end

-- ==========================================================================
-- PREDICTION
-- ==========================================================================
local function ComputePrediction(targetPos, targetVel)
    local base = flag("StrafeBasePredict", 0.15)
    local final = base
    if flag("StrafeAutoPredict", true) then
        local ping = getPing()
        local pingComp = math.clamp(ping / 1000, 0.02, 0.30)
        local speedMul = math.clamp(targetVel.Magnitude / 16, 0.8, 1.6)
        final = final + (pingComp * speedMul)
    end
    local flat = Vector3.new(targetVel.X, 0, targetVel.Z)
    return targetPos + (flat * final)
end

-- ==========================================================================
-- MAIN HEARTBEAT — server-side writes (strafe, void, offset, cframe walk/fly)
-- ==========================================================================
RunService.Heartbeat:Connect(function(dt)
    if not scriptActive then return end
    if not rootPart or not humanoid then return end

    -- Determine active states
    local inVoid   = flag("Void", false)
    local inOffset = flag("Offset", false)
    local hasTarget = false
    local currentTarget = GetClosestTarget()
    hasTarget = currentTarget and IsValidTarget(currentTarget) or false
    local inStrafe = flag("Strafe", false) and hasTarget

    -- Auto-void triggers
    local autoVoid = flag("AutoVoid", "Off")
    if autoVoid == "When Strafing" and inStrafe then inVoid = true end
    if autoVoid == "When Ragebotting" and (flag("KillOnce", false) or flag("AutoKill", false)) then inVoid = true end
    if autoVoid == "Always" then inVoid = true end

    -- Spinbot (independent, layered on top)
    if flag("Spinbot", false) then
        rootPart.CFrame = rootPart.CFrame * CFrame.Angles(0, math.rad(flag("SpinSpeed", 60) * 10 * dt), 0)
    end

    -- CFrame Walk / Fly (only when not desyncing)
    if not (inVoid or inOffset or inStrafe) then
        if flag("CFrameWalk", false) then
            local moveDir = humanoid.MoveDirection
            if moveDir.Magnitude > 0 then
                rootPart.CFrame = rootPart.CFrame + (moveDir * flag("WalkSpeed", 60) * dt)
                rootPart.Velocity = Vector3.new(0, rootPart.Velocity.Y, 0)
            end
        end

        if flag("CFrameFly", false) then
            humanoid.PlatformStand = true
            local speed = flag("FlySpeed", 80)
            local vel = Vector3.zero
            if UserInputService:IsKeyDown(Enum.KeyCode.W) then vel = vel + Camera.CFrame.LookVector end
            if UserInputService:IsKeyDown(Enum.KeyCode.S) then vel = vel - Camera.CFrame.LookVector end
            if UserInputService:IsKeyDown(Enum.KeyCode.A) then vel = vel - Camera.CFrame.RightVector end
            if UserInputService:IsKeyDown(Enum.KeyCode.D) then vel = vel + Camera.CFrame.RightVector end
            if vel.Magnitude > 0 then vel = vel.Unit * speed end
            if UserInputService:IsKeyDown(Enum.KeyCode.Space) then vel = vel + Vector3.new(0, speed, 0) end
            if UserInputService:IsKeyDown(Enum.KeyCode.LeftControl) then vel = vel - Vector3.new(0, speed, 0) end
            local newPos = rootPart.Position + (vel * dt)
            local look = Camera.CFrame.LookVector
            rootPart.Velocity = Vector3.zero
            rootPart.RotVelocity = Vector3.zero
            rootPart.CFrame = CFrame.new(newPos, newPos + Vector3.new(look.X, 0, look.Z))
        elseif humanoid.PlatformStand then
            humanoid.PlatformStand = false
        end
    end

    -- STRAFE (server-side)
    if inStrafe then
        -- Log where the client should think it is (only if c-sync is on OR no other desync active)
        localCFrame = rootPart.CFrame
        localVelocity = rootPart.Velocity

        local targetVel = currentTarget.AssemblyLinearVelocity or currentTarget.Velocity
        local predicted = ComputePrediction(currentTarget.Position, targetVel)
        local offset = GetStrafeOffset(dt)

        -- Bullet dodge (adds perpendicular offset to escape aim vectors)
        offset = offset + ComputeBulletDodgeOffset(rootPart.Position)

        local desired = predicted + offset

        -- Anti-void clamp
        if flag("StrafeAntiVoid", true) and desired.Y < -400 then
            desired = Vector3.new(desired.X, -400, desired.Z)
        end

        rootPart.Velocity = Vector3.zero
        rootPart.RotVelocity = Vector3.zero
        if flag("StrafeFaceTarget", true) then
            rootPart.CFrame = CFrame.new(desired, predicted)
        else
            rootPart.CFrame = CFrame.new(desired) * (rootPart.CFrame - rootPart.CFrame.Position)
        end
    end

    -- VOID (server-side unhittable)
    if inVoid then
        if not localCFrame then localCFrame = rootPart.CFrame end
        if not localVelocity then localVelocity = rootPart.Velocity end
        if not originalVoidPos then originalVoidPos = rootPart.CFrame end

        rootPart.Velocity = Vector3.zero
        rootPart.RotVelocity = Vector3.zero
        isSpamVoiding = not isSpamVoiding

        if isSpamVoiding then
            rootPart.CFrame = CFrame.new(0/0, 0/0, 0/0)
            rootPart.AssemblyLinearVelocity = Vector3.new(9e9, 9e9, 9e9)
        else
            local plrs = Players:GetPlayers()
            local tp = plrs[math.random(1, #plrs)]
            local tpHRP = tp and tp ~= LocalPlayer and safeGetHRP(tp.Character)
            if tpHRP then
                rootPart.CFrame = tpHRP.CFrame * CFrame.new(math.random(-4, 4), math.random(-4, 4), math.random(-4, 4))
            else
                rootPart.CFrame = CFrame.new(9e9, 9e9, 9e9)
            end
            rootPart.AssemblyLinearVelocity = Vector3.zero
        end
    end

    -- OFFSET (hitbox desync via CFrame delta)
    if inOffset and not inVoid then
        if not localCFrame then localCFrame = rootPart.CFrame end
        local ox = flag("OffX", 0)
        local oy = flag("OffY", 0)
        local oz = flag("OffZ", 0)
        rootPart.Velocity = Vector3.zero
        rootPart.CFrame = localCFrame * CFrame.new(ox, oy, oz)
    end

    -- STRAFE RAPID FIRE (server-side)
    if inStrafe and flag("StrafeRapid", false) then
        local weapons = GetEquippedWeapons()
        if #weapons > 0 then
            local tvel = currentTarget.AssemblyLinearVelocity or currentTarget.Velocity
            local shootPos = ComputePrediction(currentTarget.Position, tvel)
            for _, w in ipairs(weapons) do
                pcall(function() PerformSpoofShot(w, shootPos) end)
            end
        end
    end
end)

-- ==========================================================================
-- RENDER STEPPED — client-side restoration (c-sync) + local movement
-- ==========================================================================
RunService.RenderStepped:Connect(function(dt)
    if not scriptActive then return end
    if not rootPart then return end

    -- Camera priority: spectate > target view > strafe view > cSync local > default
    local cs = flag("CSyncCamLocal", true)
    if SpectateTarget and SpectateTarget.Character and safeGetHum(SpectateTarget.Character) then
        Camera.CameraSubject = safeGetHum(SpectateTarget.Character)
    elseif flag("TargetView", false) and StickyTarget and IsValidTarget(StickyTarget) then
        Camera.CameraSubject = safeGetHum(StickyTarget.Parent) or humanoid
    elseif flag("StrafeView", false) and StickyTarget and IsValidTarget(StickyTarget) then
        Camera.CameraSubject = safeGetHum(StickyTarget.Parent) or humanoid
    elseif humanoid then
        Camera.CameraSubject = humanoid
    end

    local inVoid   = flag("Void", false)
    local inOffset = flag("Offset", false)
    local inStrafe = flag("Strafe", false) and StickyTarget ~= nil
    local cSync = flag("CSync", false)

    -- Auto-void triggers (mirror Heartbeat)
    local autoVoid = flag("AutoVoid", "Off")
    if autoVoid == "When Strafing" and inStrafe then inVoid = true end
    if autoVoid == "When Ragebotting" and (flag("KillOnce", false) or flag("AutoKill", false)) then inVoid = true end
    if autoVoid == "Always" then inVoid = true end

    -- C-SYNC + Void/Offset restore: client sees local position
    if (inVoid or inOffset or (inStrafe and cSync)) and localCFrame then
        -- If c-sync is on and we're strafing, allow local WASD movement
        if inStrafe and cSync then
            local moveDir = humanoid and humanoid.MoveDirection or Vector3.zero
            if moveDir.Magnitude > 0 then
                localCFrame = localCFrame + (moveDir * flag("CSyncSpeed", 60) * dt)
            end
        end
        rootPart.CFrame = localCFrame
        rootPart.AssemblyLinearVelocity = Vector3.zero
        rootPart.Velocity = localVelocity or Vector3.zero
    end
end)


-- ==========================================================================
-- RAGEBOT — kill target / auto-kill loop
-- ==========================================================================
local killTask = nil

local function DisengageTarget()
    if killTask then task.cancel(killTask) killTask = nil end

    if F.StickyAim  then SetFlag("StickyAim", false) end
    if F.Strafe     then SetFlag("Strafe", false) end
    if F.TargetView then SetFlag("TargetView", false) end
    if F.StrafeView then SetFlag("StrafeView", false) end

    if flag("ReturnOrigin", true) and originalKillPos and rootPart then
        local returnPos = originalKillPos
        originalKillPos = nil
        task.spawn(function()
            task.wait(0.3)
            local t = 0
            while t < 0.8 do
                if not rootPart then break end
                rootPart.Velocity = Vector3.zero
                rootPart.RotVelocity = Vector3.zero
                rootPart.CFrame = returnPos
                t = t + task.wait()
            end
        end)
    end
end

local function EngageTarget(isLoop)
    if not selectedPlayer then
        notify("Select first", "search for a player then engage", 2, "warn")
        if isLoop then SetFlag("AutoKill", false) else SetFlag("KillOnce", false) end
        return
    end

    if rootPart and not originalKillPos then
        originalKillPos = rootPart.CFrame
    end

    if F.StickyAim  then SetFlag("StickyAim", true) end
    if F.Strafe     then SetFlag("Strafe", true) end
    if F.TargetView then SetFlag("TargetView", true) end

    if killTask then task.cancel(killTask) end

    killTask = task.spawn(function()
        local initialChar = selectedPlayer.Character
        while (flag("KillOnce", false) or flag("AutoKill", false)) and scriptActive do
            local flagOn = isLoop and flag("AutoKill", false) or flag("KillOnce", false)
            if not flagOn then break end

            local targetChar = selectedPlayer and selectedPlayer.Character
            local targetHRP  = safeGetHRP(targetChar)
            local targetHum  = safeGetHum(targetChar)

            -- Respawn detection
            if targetChar and initialChar and targetChar ~= initialChar then
                if isLoop then
                    initialChar = targetChar
                else
                    SetFlag("KillOnce", false)
                    break
                end
            end

            if not targetChar or not targetHum or not targetHRP then
                task.wait(0.1)
                continue
            end
            if not initialChar then initialChar = targetChar end

            -- State detection
            local isDowned = false
            local isDead = false
            do
                local hp = targetHum.Health
                local be = targetChar:FindFirstChild("BodyEffects")
                local ko = be and be:FindFirstChild("K.O")
                if ko and ko.Value == true then
                    isDowned = true
                elseif hp < 10 and hp > 0 then
                    isDowned = true
                elseif hp <= 0 then
                    isDead = true
                end
            end

            if isDead then
                if isLoop then
                    task.wait(0.5)
                    continue
                else
                    SetFlag("KillOnce", false)
                    break
                end

            elseif isDowned then
                -- STOMP PHASE
                if F.Strafe    then SetFlag("Strafe", false) end
                if F.StickyAim then SetFlag("StickyAim", false) end

                if character then
                    for _, tool in ipairs(character:GetChildren()) do
                        if tool:IsA("Tool") then tool:Deactivate() end
                    end
                end
                if humanoid then pcall(function() humanoid:UnequipTools() end) end

                local part = targetChar:FindFirstChild("UpperTorso") or targetChar:FindFirstChild("Torso")
                          or targetChar:FindFirstChild("Head") or targetHRP
                if rootPart and part then
                    local standPos = part.Position + Vector3.new(0, 2.5, 0)
                    rootPart.Velocity = Vector3.zero
                    rootPart.RotVelocity = Vector3.zero
                    rootPart.CFrame = CFrame.new(standPos, standPos + rootPart.CFrame.LookVector)
                end
                local mainEv = ReplicatedStorage:FindFirstChild("MainEvent")
                if mainEv then pcall(function() mainEv:FireServer("Stomp") end) end
                task.wait(flag("StompDelay", 0.15))

            else
                -- ALIVE — chase, strafe, shoot
                if targetChar:FindFirstChildOfClass("ForceField") and flag("WaitFF", true) then
                    if F.Strafe and not flag("Strafe", false) then SetFlag("Strafe", true) end
                    if F.StickyAim and not flag("StickyAim", false) then SetFlag("StickyAim", true) end
                    task.wait(0.1)
                    continue
                end

                if F.Strafe    and not flag("Strafe", false)    then SetFlag("Strafe", true) end
                if F.StickyAim and not flag("StickyAim", false) then SetFlag("StickyAim", true) end

                StickyPlayer = selectedPlayer
                StickyTarget = targetHRP

                -- Auto-equip selected weapons
                if flag("AutoEquipBest", true) then
                    local list = flag("AutoEquipList", {})
                    if type(list) == "table" and character then
                        for wname, on in pairs(list) do
                            if on then
                                for _, tool in ipairs(LocalPlayer.Backpack:GetChildren()) do
                                    if tool.Name:lower():find(wname:lower()) then
                                        tool.Parent = character
                                    end
                                end
                            end
                        end
                    end
                end

                -- Get all equipped
                local weapons = GetEquippedWeapons()
                if #weapons == 0 then
                    local fb = GetAnyValidWeapon()
                    if fb then
                        if humanoid then pcall(function() humanoid:EquipTool(fb) end) end
                        task.wait(0.05)
                        table.insert(weapons, fb)
                    end
                end

                if #weapons == 0 then
                    task.wait(0.15)
                    continue
                end

                -- Multi-burst spam
                for _, w in ipairs(weapons) do
                    pcall(function() w:Activate() end)
                    task.spawn(function() pcall(function() PerformSpoofShot(w, targetHRP.Position) end) end)
                    if not flag("MultiBurst", true) then break end
                end

                local start = tick()
                while (tick() - start) < 0.15 do
                    if not selectedPlayer or not selectedPlayer.Character then break end
                    task.wait(0.02)
                end

                for _, w in ipairs(weapons) do
                    pcall(function() w:Deactivate() end)
                end
            end
        end

        DisengageTarget()
    end)
end

-- Toggle wiring for Kill Target and Auto-Kill (mutually exclusive)
task.spawn(function()
    local lastKO, lastAK = false, false
    while scriptActive do
        local ko = flag("KillOnce", false)
        local ak = flag("AutoKill", false)

        if ko and not lastKO then
            if ak then SetFlag("AutoKill", false) end
            EngageTarget(false)
        elseif not ko and lastKO then
            if not ak then DisengageTarget() end
        end

        if ak and not lastAK then
            if ko then SetFlag("KillOnce", false) end
            EngageTarget(true)
        elseif not ak and lastAK then
            if not ko then DisengageTarget() end
        end

        lastKO, lastAK = ko, ak
        task.wait(0.05)
    end
end)

-- ==========================================================================
-- RETALIATE + ANTI-STOMP (character health monitor)
-- ==========================================================================
local isResetting = false

local function onCharacterAdded(char)
    local hum = char:WaitForChild("Humanoid", 5)
    if not hum then return end
    local last = hum.Health

    hum.HealthChanged:Connect(function(newHP)
        if not scriptActive then return end
        local dmg = last - newHP
        last = newHP

        -- Retaliate
        if dmg >= flag("RetaliateThreshold", 5) and flag("Retaliate", false) then
            local myRoot = safeGetHRP(char)
            if myRoot then
                local closest, cd = nil, math.huge
                for _, p in ipairs(Players:GetPlayers()) do
                    if p ~= LocalPlayer and p.Character then
                        local h = safeGetHRP(p.Character)
                        if h then
                            local d = (h.Position - myRoot.Position).Magnitude
                            if d < cd then cd, closest = d, p end
                        end
                    end
                end
                if closest then
                    selectedPlayer = closest
                    local mode = flag("RetaliateMode", "Kill Once")
                    notify("Retaliating", closest.DisplayName, 2, "warn")
                    if mode == "Kill Once" then
                        SetFlag("KillOnce", true)
                    elseif mode == "Auto-Kill Forever" then
                        SetFlag("AutoKill", true)
                    elseif mode == "Fling" then
                        SetFlag("FlingOnce", true)
                    end
                end
            end
        end

        -- Anti-Stomp
        if newHP < flag("AntiStompHP", 15) and newHP > 0 and flag("AntiStomp", false) then
            if isResetting then return end
            isResetting = true

            local savedTools = {}
            local bp = LocalPlayer:FindFirstChild("Backpack")

            if flag("AntiStompSaveTools", true) then
                pcall(function() hum:UnequipTools() end)
                if bp then
                    for _, tool in ipairs(bp:GetChildren()) do
                        if tool:IsA("Tool") then
                            tool.Parent = LocalPlayer
                            table.insert(savedTools, tool)
                        end
                    end
                end
                for _, tool in ipairs(char:GetChildren()) do
                    if tool:IsA("Tool") then
                        tool.Parent = LocalPlayer
                        table.insert(savedTools, tool)
                    end
                end
            end

            hum.Health = 0
            local head = char:FindFirstChild("Head")
            if head then head:Destroy() end
            notify("Anti-Stomp", "auto-reset, saving items", 2, "warn")

            task.spawn(function()
                local newChar = LocalPlayer.Character
                if not newChar or not newChar:FindFirstChild("Humanoid") then
                    newChar = LocalPlayer.CharacterAdded:Wait()
                end
                local newBP = LocalPlayer:WaitForChild("Backpack", 5)
                task.wait(0.5)
                if newBP and flag("AntiStompSaveTools", true) then
                    for _, tool in ipairs(savedTools) do
                        if tool and tool.Parent == LocalPlayer then
                            for _, def in ipairs(newBP:GetChildren()) do
                                if def.Name == tool.Name then def:Destroy() end
                            end
                            tool.Parent = newBP
                        end
                    end
                end
                isResetting = false
            end)
        end
    end)
end

if LocalPlayer.Character then task.spawn(onCharacterAdded, LocalPlayer.Character) end
LocalPlayer.CharacterAdded:Connect(onCharacterAdded)


-- ==========================================================================
-- GOD MODE — full body shed
-- ==========================================================================
-- Server-side hitreg in Da Hood raycasts against BaseParts parented under a
-- character with a Humanoid. Renaming or wiping a "Damage" script does NOT
-- stop those raycasts. The only reliable way to be unkillable is to give the
-- server nothing to hit.
--
-- What this does on enable:
--   1. Save tools + camera state, then force-respawn (Humanoid.Health = 0)
--   2. On the fresh character:
--        - Humanoid.RequiresNeck = false        (allow Head to be gone)
--        - Humanoid.BreakJointsOnDeath = false  (nothing ragdolls)
--        - Humanoid.MaxHealth = math.huge, Health = math.huge (locked high)
--   3. Destroy every Accessory / Shirt / Pants / Decal / Motor6D / Weld
--   4. Destroy every BasePart in the character EXCEPT HRP
--   5. HRP → transparent, tiny, non-collidable, non-queryable, non-touchable,
--        massless. A bullet cannot hit anything because there is nothing.
--   6. A guard hooks DescendantAdded — if the server re-parents an accessory
--        or a limb (respawn packages, default character loader), it gets
--        stripped the same frame.
--   7. A per-frame heartbeat re-anchors Health at MaxHealth and forces
--        GettingUp on any Ragdoll / FallingDown / Dead state change.
--   8. Ghost fly: WASD + Space/LCtrl drift the HRP through the world, no
--        gravity, no collision. This runs baseline whenever god mode is on
--        (Strafe / Void / Offset still override it if they're active).
--
-- On disable: force respawn again (Health = 0 with BreakJointsOnDeath = true).
-- The fresh character comes back with a normal body and the saved tools.
local godActive = false
local godConnections = {}
local godGhostConn  = nil

local BODY_JUNK = {
    Accessory = true, Hat = true,
    Shirt = true, Pants = true, ShirtGraphic = true,
    CharacterMesh = true, BodyColors = true, Decal = true,
    ForceField = true,
}

local function clearGodConnections()
    for _, c in ipairs(godConnections) do
        pcall(function() c:Disconnect() end)
    end
    godConnections = {}
    if godGhostConn then
        pcall(function() godGhostConn:Disconnect() end)
        godGhostConn = nil
    end
end

-- Strip one child from the character in-place. Called on the initial shed
-- and again from the DescendantAdded guard whenever the server re-parents
-- something (respawn animations, dropped hats, tool grip parts etc).
local function stripFromChar(v, keepHRP)
    if not v or not v.Parent then return end
    if v:IsA("Tool") then return end                 -- tools live here, keep them
    if v == keepHRP then return end
    local cls = v.ClassName
    if BODY_JUNK[cls] then
        pcall(function() v:Destroy() end)
        return
    end
    if v:IsA("BasePart") and v ~= keepHRP then
        pcall(function() v:Destroy() end)
        return
    end
    if v:IsA("Motor6D") or v:IsA("Weld") or v:IsA("WeldConstraint") or v:IsA("Snap") then
        pcall(function() v:Destroy() end)
        return
    end
end

local function shedCharacter(char)
    if not char then return nil, nil end
    local hum = safeGetHum(char)
    local hrp = char:FindFirstChild("HumanoidRootPart") or safeGetHRP(char)
    if not (hum and hrp) then return nil, nil end

    -- Humanoid config so removing every other part doesn't kill it.
    pcall(function() hum.RequiresNeck        = false end)
    pcall(function() hum.BreakJointsOnDeath  = false end)
    pcall(function() hum.MaxHealth           = math.huge end)
    pcall(function() hum.Health              = math.huge end)

    -- Break every joint first so limbs don't drag the HRP when they die.
    for _, d in ipairs(char:GetDescendants()) do
        if d:IsA("Motor6D") or d:IsA("Weld") or d:IsA("WeldConstraint") or d:IsA("Snap") then
            pcall(function() d:Destroy() end)
        end
    end

    -- Shed everything that isn't tools / humanoid / HRP.
    for _, child in ipairs(char:GetChildren()) do
        stripFromChar(child, hrp)
    end

    -- HRP becomes a ghost anchor: invisible, massless, non-interacting.
    pcall(function()
        hrp.Transparency  = 1
        hrp.Size          = Vector3.new(0.05, 0.05, 0.05)
        hrp.CanCollide    = false
        hrp.CanTouch      = false
        hrp.CanQuery      = false
        hrp.Massless      = true
        hrp.Anchored      = false
    end)

    return hum, hrp
end

-- Ghost fly loop: HRP has no collision and no other movement wants it, so
-- we drive it manually with camera-relative WASD + Space/LCtrl. Strafe /
-- Void / Offset take priority — if any of those are on, they own the HRP
-- and we no-op this tick.
local function startGhostFly(hrp)
    if godGhostConn then godGhostConn:Disconnect() end
    godGhostConn = RunService.RenderStepped:Connect(function(dt)
        if not godActive or not hrp or not hrp.Parent then return end
        if flag("Strafe", false) or flag("Void", false) or flag("Offset", false) then return end
        if flag("CFrameFly", false) then return end     -- user's own fly wins too

        local speed = flag("FlySpeed", 80)
        local vel = Vector3.zero
        if UserInputService:IsKeyDown(Enum.KeyCode.W) then vel = vel + Camera.CFrame.LookVector end
        if UserInputService:IsKeyDown(Enum.KeyCode.S) then vel = vel - Camera.CFrame.LookVector end
        if UserInputService:IsKeyDown(Enum.KeyCode.A) then vel = vel - Camera.CFrame.RightVector end
        if UserInputService:IsKeyDown(Enum.KeyCode.D) then vel = vel + Camera.CFrame.RightVector end
        if vel.Magnitude > 0 then vel = vel.Unit * speed end
        if UserInputService:IsKeyDown(Enum.KeyCode.Space)       then vel = vel + Vector3.new(0, speed, 0) end
        if UserInputService:IsKeyDown(Enum.KeyCode.LeftControl) then vel = vel - Vector3.new(0, speed, 0) end

        local newPos = hrp.Position + vel * dt
        local look   = Camera.CFrame.LookVector
        hrp.AssemblyLinearVelocity  = Vector3.zero
        hrp.AssemblyAngularVelocity = Vector3.zero
        hrp.CFrame = CFrame.new(newPos, newPos + Vector3.new(look.X, 0, look.Z))
    end)
end

local function applyGodMode(char)
    if not char then return end
    clearGodConnections()

    local hum, hrp = shedCharacter(char)
    if not (hum and hrp) then return end

    -- Guard: anything the server re-parents (respawn packages, dropped hats,
    -- restored limbs) gets stripped the same frame it lands.
    table.insert(godConnections, char.DescendantAdded:Connect(function(v)
        if not godActive then return end
        task.defer(function() stripFromChar(v, hrp) end)
    end))

    -- Lock health at MaxHealth. Redundant with math.huge but survives games
    -- that clamp MaxHealth back down.
    if flag("GodMaxHealth", true) then
        table.insert(godConnections, hum.HealthChanged:Connect(function(hp)
            if not godActive then return end
            if hp < hum.MaxHealth then
                pcall(function() hum.Health = hum.MaxHealth end)
            end
        end))
    end

    -- Anti-ragdoll — force GettingUp on any bad state.
    table.insert(godConnections, hum.StateChanged:Connect(function(_, new)
        if not godActive then return end
        if new == Enum.HumanoidStateType.Ragdoll
        or new == Enum.HumanoidStateType.FallingDown
        or new == Enum.HumanoidStateType.Dead
        or new == Enum.HumanoidStateType.PlatformStanding then
            pcall(function() hum:ChangeState(Enum.HumanoidStateType.GettingUp) end)
        end
    end))

    -- Emergency void as a final safety net.
    if flag("GodEmergencyVoid", true) then
        table.insert(godConnections, hum.HealthChanged:Connect(function(hp)
            if not godActive then return end
            if hp < 10 then
                SetFlag("Void", true)
                task.delay(0.5, function()
                    if godActive and hum.Health >= hum.MaxHealth * 0.9 then
                        SetFlag("Void", false)
                    end
                end)
            end
        end))
    end

    startGhostFly(hrp)
end

-- Save tools off-character so a forced respawn doesn't drop them on the map.
local function stashTools()
    local saved = {}
    local bp = LocalPlayer:FindFirstChild("Backpack")
    if bp then
        for _, t in ipairs(bp:GetChildren()) do
            if t:IsA("Tool") then
                t.Parent = LocalPlayer
                table.insert(saved, t)
            end
        end
    end
    if character then
        for _, t in ipairs(character:GetChildren()) do
            if t:IsA("Tool") then
                t.Parent = LocalPlayer
                table.insert(saved, t)
            end
        end
    end
    return saved
end

local function restoreTools(saved)
    local newBP = LocalPlayer:WaitForChild("Backpack", 5)
    if not newBP then return end
    for _, t in ipairs(saved) do
        if t and t.Parent == LocalPlayer then
            for _, def in ipairs(newBP:GetChildren()) do
                if def.Name == t.Name then def:Destroy() end
            end
            t.Parent = newBP
        end
    end
end

-- Watch god mode toggle
task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("GodMode", false)

        if now and not last then
            godActive = true
            local saved = stashTools()

            -- Force respawn so we shed a clean, fully-loaded character.
            if humanoid then
                pcall(function() humanoid.BreakJointsOnDeath = true end)
                pcall(function() humanoid.Health = 0 end)
            end

            local newChar = LocalPlayer.CharacterAdded:Wait()
            bindCharacter(newChar)
            -- Let the default respawn package finish parenting parts before
            -- we shed — otherwise the DescendantAdded guard fires against
            -- half-loaded state and races itself.
            newChar:WaitForChild("HumanoidRootPart", 5)
            newChar:WaitForChild("Humanoid", 5)
            task.wait(0.15)

            applyGodMode(newChar)
            restoreTools(saved)
            notify("God Mode", "shed complete — no hitbox, no packages", 3, "success")

        elseif not now and last then
            godActive = false
            clearGodConnections()

            -- Force respawn back to a normal body.
            local saved = stashTools()
            if humanoid then
                pcall(function() humanoid.BreakJointsOnDeath = true end)
                pcall(function() humanoid.Health = 0 end)
            end
            local newChar = LocalPlayer.CharacterAdded:Wait()
            bindCharacter(newChar)
            newChar:WaitForChild("HumanoidRootPart", 5)
            task.wait(0.15)
            restoreTools(saved)
            notify("God Mode", "restored — body back", 2)
        end

        last = now
        task.wait(0.1)
    end
end)

-- Re-shed on character respawn if god mode is on (e.g. after Anti-Stomp
-- resets, or after the game kicks us into a new character mid-round).
LocalPlayer.CharacterAdded:Connect(function(char)
    if not flag("GodMode", false) then return end
    if not godActive then return end
    char:WaitForChild("HumanoidRootPart", 5)
    char:WaitForChild("Humanoid", 5)
    task.wait(0.15)
    applyGodMode(char)
end)

-- BodyEffects continuous nullification — mostly redundant with the shed
-- (BodyEffects folder itself gets stripped), but harmless if the game
-- re-adds it under a fresh character.
RunService.Heartbeat:Connect(function()
    if not scriptActive or not flag("GodMode", false) or not flag("GodNullifyBE", true) then return end
    if not character then return end
    local be = character:FindFirstChild("BodyEffects")
    if be then
        for _, v in ipairs(be:GetChildren()) do
            if v:IsA("BoolValue") and v.Value then v.Value = false end
        end
    end
end)

-- ==========================================================================
-- FLING (multi-method)
-- ==========================================================================
local flingActive = false
local flingConn = nil

local function StopFling()
    flingActive = false
    if flingConn then flingConn:Disconnect() flingConn = nil end
    if rootPart then
        rootPart.AssemblyLinearVelocity = Vector3.zero
        rootPart.AssemblyAngularVelocity = Vector3.zero
    end
end

local function ExecuteFling(target, loop)
    if not target then return end
    StopFling()
    flingActive = true

    local method = flag("FlingMethod", "Combined")

    flingConn = RunService.Heartbeat:Connect(function()
        if not flingActive or not scriptActive then StopFling() return end
        local tHRP = safeGetHRP(target.Character)
        if not tHRP or not rootPart then return end

        -- Success detection (target flung)
        if tHRP.AssemblyLinearVelocity.Magnitude > 200 and not loop then
            StopFling()
            SetFlag("FlingOnce", false)
            notify("Flung", target.DisplayName, 2, "success")
            return
        end

        pcall(function()
            if method == "Velocity Slam" or method == "Combined" then
                local predPos = tHRP.Position + (tHRP.AssemblyLinearVelocity * 0.05)
                local jitter = Vector3.new(math.random(-2, 2), 0, math.random(-2, 2))
                rootPart.CFrame = CFrame.new(predPos + jitter)
                rootPart.AssemblyLinearVelocity = Vector3.new(9999, 9999, 9999)
            end
            if method == "CFrame Chain" or method == "Combined" then
                rootPart.CFrame = tHRP.CFrame
                rootPart.AssemblyLinearVelocity = Vector3.new(9e4, 9e4, 9e4)
            end
            if method == "Angular Overload" or method == "Combined" then
                rootPart.AssemblyAngularVelocity = Vector3.new(9e4, 9e4, 9e4)
            end
        end)
    end)

    -- Auto-off after 3s for single-shot fling
    if not loop then
        task.delay(3, function()
            if flingActive then
                StopFling()
                SetFlag("FlingOnce", false)
            end
        end)
    end
end

-- Watch fling toggles
task.spawn(function()
    local lastF, lastAF = false, false
    while scriptActive do
        local f = flag("FlingOnce", false)
        local af = flag("AutoFling", false)
        if f and not lastF then
            if selectedPlayer then ExecuteFling(selectedPlayer, false)
            else notify("No target", "select a player first", 2, "warn"); SetFlag("FlingOnce", false) end
        elseif not f and lastF and not af then
            StopFling()
        end
        if af and not lastAF then
            if selectedPlayer then ExecuteFling(selectedPlayer, true)
            else notify("No target", "select a player first", 2, "warn"); SetFlag("AutoFling", false) end
        elseif not af and lastAF and not f then
            StopFling()
        end
        lastF, lastAF = f, af
        task.wait(0.05)
    end
end)

-- ==========================================================================
-- MAGIC BULLETS (orbit-grip hit routing)
-- ==========================================================================
local origGrips = {}
local orbitAngle = 0
local magicConn = nil

local function bypassGrip(tool)
    if getconnections then
        for _, c in ipairs(getconnections(tool:GetPropertyChangedSignal("Grip"))) do
            pcall(function() c:Disable() end)
        end
    end
end

local function restoreGrips()
    for tool, grip in pairs(origGrips) do
        if tool and tool.Parent then pcall(function() tool.Grip = grip end) end
    end
    table.clear(origGrips)
end

task.spawn(function()
    local last = false
    while scriptActive do
        local on = flag("MagicBullets", false)
        if on and not last then
            orbitAngle = 0
            magicConn = RunService.RenderStepped:Connect(function(dt)
                if not scriptActive or not character then return end
                local tool = character:FindFirstChildOfClass("Tool")
                if not tool then return end
                local hand = character:FindFirstChild("RightHand") or character:FindFirstChild("Right Arm")
                if not hand or not rootPart then return end
                if not origGrips[tool] then origGrips[tool] = tool.Grip end
                pcall(function() bypassGrip(tool) end)

                local tgt = GetClosestTarget()
                if tgt and IsValidTarget(tgt) then
                    local tChar = tgt.Parent
                    local body = tChar:FindFirstChild("UpperTorso") or tChar:FindFirstChild("Torso") or tgt
                    local tPos, mPos = body.Position, rootPart.Position
                    local dist = (tPos - mPos).Magnitude
                    local dir = dist > 0.01 and (tPos - mPos).Unit or rootPart.CFrame.LookVector
                    local safeDist = math.clamp(dist - 3.5, 2, flag("MagicSafeDist", 15))
                    local center = mPos + dir * safeDist

                    orbitAngle = orbitAngle + dt * flag("MagicOrbitSpeed", 6)
                    local aim = CFrame.new(center, tPos)
                    local finalPos = center + aim.RightVector * math.cos(orbitAngle) * 3.5
                                   + aim.UpVector    * math.sin(orbitAngle) * 3.5

                    local handle = tool:FindFirstChild("Handle")
                    if handle and not handle.Massless then handle.Massless = true end

                    local rightGrip = hand:FindFirstChild("RightGrip") or character:FindFirstChild("RightGrip", true)
                    local gripC0 = rightGrip and rightGrip.C0 or CFrame.new()
                    local safeHand = (humanoid and humanoid.PlatformStand)
                        and (rootPart.CFrame * CFrame.new(1.5, 0.5, 0))
                        or hand.CFrame
                    tool.Grip = CFrame.new(finalPos, tPos):Inverse() * (safeHand * gripC0)
                else
                    if origGrips[tool] then tool.Grip = origGrips[tool] end
                end
            end)
        elseif not on and last then
            if magicConn then magicConn:Disconnect() magicConn = nil end
            restoreGrips()
        end
        last = on
        task.wait(0.1)
    end
end)


-- ==========================================================================
-- VISUALS RENDER LOOP — FOV, target highlight, tracer, ESP, boxes, chams
-- ==========================================================================
local espCache = {}

local function getESP(player)
    local c = espCache[player]
    if c then return c end
    c = {}
    c.text = Drawing.new("Text")
    c.text.Size = 16
    c.text.Center = true
    c.text.Outline = true
    c.text.Visible = false
    c.box = Drawing.new("Square")
    c.box.Thickness = 1.5
    c.box.Filled = false
    c.box.Visible = false
    c.tracer = Drawing.new("Line")
    c.tracer.Thickness = 1.5
    c.tracer.Visible = false
    c.cham = Instance.new("Highlight")
    c.cham.Enabled = false
    c.cham.DepthMode = Enum.HighlightDepthMode.AlwaysOnTop
    local ok, parent = pcall(function() return (gethui and gethui()) or game:GetService("CoreGui") end)
    c.cham.Parent = (ok and parent) or workspace
    espCache[player] = c
    return c
end

Players.PlayerRemoving:Connect(function(p)
    local c = espCache[p]
    if c then
        pcall(function() c.text:Remove() end)
        pcall(function() c.box:Remove() end)
        pcall(function() c.tracer:Remove() end)
        pcall(function() c.cham:Destroy() end)
        espCache[p] = nil
    end
    if StickyPlayer == p then StickyPlayer = nil StickyTarget = nil end
    if selectedPlayer == p then selectedPlayer = nil end
    if SpectateTarget == p then SpectateTarget = nil end
end)

RunService.RenderStepped:Connect(function()
    if not scriptActive then return end

    -- FOV
    if FOVCircle then
        FOVCircle.Position = UserInputService:GetMouseLocation()
        FOVCircle.Visible = flag("SilentAim", false) and flag("FovVisible", true)
        FOVCircle.Radius = flag("FovRadius", 350)
        FOVCircle.Color = flag("FovColor", Color3.fromRGB(180, 152, 255))
    end

    local currentTarget = GetClosestTarget()

    -- Target highlight + tracer
    if currentTarget and IsValidTarget(currentTarget) then
        if flag("HighlightTarget", false) then
            if TargetHighlight.Adornee ~= currentTarget.Parent then
                TargetHighlight.Adornee = currentTarget.Parent
            end
            TargetHighlight.FillColor = flag("HighlightFill", Color3.fromRGB(180, 50, 220))
            TargetHighlight.OutlineColor = flag("HighlightOutline", Color3.fromRGB(255, 255, 255))
            TargetHighlight.Enabled = true
        else
            TargetHighlight.Enabled = false
            TargetHighlight.Adornee = nil
        end
        if flag("TracerTarget", false) then
            local sp, on = Camera:WorldToViewportPoint(currentTarget.Position)
            if on then
                TargetTracer.Visible = true
                TargetTracer.From = UserInputService:GetMouseLocation()
                TargetTracer.To = Vector2.new(sp.X, sp.Y)
                TargetTracer.Color = flag("TracerColor", Color3.fromRGB(180, 152, 255))
            else
                TargetTracer.Visible = false
            end
        else
            TargetTracer.Visible = false
        end
    else
        TargetHighlight.Enabled = false
        TargetHighlight.Adornee = nil
        TargetTracer.Visible = false
    end

    -- Per-player ESP
    for _, p in ipairs(Players:GetPlayers()) do
        if p ~= LocalPlayer then
            local c = getESP(p)
            local char = p.Character
            local hum = safeGetHum(char)
            local hrp = safeGetHRP(char)

            local espOn = flag("ESP", false) and char and hum and hrp and hum.Health > 0
            local boxOn = flag("Boxes", false)
            local tracOn = flag("Tracers", false)
            local chamOn = flag("Chams", false)

            if espOn or boxOn or tracOn or chamOn then
                local sp, on = Camera:WorldToViewportPoint(hrp.Position)

                -- Chams (independent of onScreen)
                if chamOn then
                    if c.cham.Adornee ~= char then c.cham.Adornee = char end
                    c.cham.FillColor = flag("ChamsFill", Color3.fromRGB(180, 50, 220))
                    c.cham.OutlineColor = flag("ChamsOutline", Color3.fromRGB(255, 255, 255))
                    c.cham.Enabled = true
                else
                    c.cham.Enabled = false
                end

                if on then
                    -- Text ESP
                    if espOn then
                        local parts = {}
                        if flag("ESPNames", true) then
                            table.insert(parts, flag("ESPNameType", "Display Name") == "Display Name"
                                and p.DisplayName or p.Name)
                        end
                        if flag("ESPDist", true) then
                            table.insert(parts, math.floor((Camera.CFrame.Position - hrp.Position).Magnitude) .. "m")
                        end
                        if flag("ESPHealth", true) then
                            table.insert(parts, "HP: " .. math.floor(hum.Health))
                        end
                        if #parts > 0 then
                            c.text.Text = table.concat(parts, " | ")
                            c.text.Position = Vector2.new(sp.X, sp.Y - 35)
                            c.text.Color = flag("ESPColor", Color3.fromRGB(255, 255, 255))
                            c.text.Visible = true
                        else
                            c.text.Visible = false
                        end
                    else
                        c.text.Visible = false
                    end

                    -- 2D Box
                    if boxOn then
                        local head = char:FindFirstChild("Head") or hrp
                        local hp = Camera:WorldToViewportPoint(head.Position + Vector3.new(0, 0.5, 0))
                        local lp = Camera:WorldToViewportPoint(hrp.Position - Vector3.new(0, 3, 0))
                        local h = math.abs(hp.Y - lp.Y)
                        local w = h / 1.5
                        c.box.Size = Vector2.new(w, h)
                        c.box.Position = Vector2.new(sp.X - w / 2, hp.Y)
                        c.box.Color = flag("BoxColor", Color3.fromRGB(255, 255, 255))
                        c.box.Visible = true
                    else
                        c.box.Visible = false
                    end

                    -- Tracer
                    if tracOn then
                        local originName = flag("TracerOrigin", "Bottom")
                        local origin
                        if originName == "Center" then
                            origin = Vector2.new(Camera.ViewportSize.X / 2, Camera.ViewportSize.Y / 2)
                        elseif originName == "Mouse" then
                            origin = UserInputService:GetMouseLocation()
                        else
                            origin = Vector2.new(Camera.ViewportSize.X / 2, Camera.ViewportSize.Y)
                        end
                        c.tracer.From = origin
                        c.tracer.To = Vector2.new(sp.X, sp.Y)
                        c.tracer.Color = flag("TracerCol", Color3.fromRGB(255, 255, 255))
                        c.tracer.Visible = true
                    else
                        c.tracer.Visible = false
                    end
                else
                    c.text.Visible = false
                    c.box.Visible = false
                    c.tracer.Visible = false
                end
            else
                c.text.Visible = false
                c.box.Visible = false
                c.tracer.Visible = false
                c.cham.Enabled = false
            end
        end
    end
end)

-- ==========================================================================
-- NOCLIP + INFINITE JUMP
-- ==========================================================================
RunService.Stepped:Connect(function()
    if not scriptActive then return end
    if flag("Noclip", false) and character then
        for _, part in ipairs(character:GetDescendants()) do
            if part:IsA("BasePart") and part.CanCollide then part.CanCollide = false end
        end
    end
end)

UserInputService.JumpRequest:Connect(function()
    if flag("InfJump", false) and humanoid then
        pcall(function() humanoid:ChangeState(Enum.HumanoidStateType.Jumping) end)
    end
end)

-- ==========================================================================
-- AUTO RELOAD + AUTO RESTOCK (in the shop section below)
-- ==========================================================================
local reloading = false
task.spawn(function()
    while scriptActive do
        task.wait(0.15)
        if flag("AutoReload", false) and character then
            local tool = character:FindFirstChildOfClass("Tool")
            if tool then
                local ammo = tool:FindFirstChild("Ammo")
                if ammo and ammo.Value <= 0 and not reloading then
                    reloading = true
                    pcall(function()
                        VirtualInputManager:SendKeyEvent(true, Enum.KeyCode.R, false, game)
                        task.wait(0.1)
                        VirtualInputManager:SendKeyEvent(false, Enum.KeyCode.R, false, game)
                    end)
                    task.wait(0.3)
                    reloading = false
                end
            end
        end
    end
end)

-- ==========================================================================
-- ANTI-AFK
-- ==========================================================================
LocalPlayer.Idled:Connect(function()
    if flag("AntiAFK", false) and scriptActive then
        pcall(function()
            VirtualUser:CaptureController()
            VirtualUser:ClickButton2(Vector2.new())
        end)
    end
end)

-- ==========================================================================
-- APPLY NO COOLDOWN VALUE (toggle-driven)
-- ==========================================================================
task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("NoCooldown", false) and flag("NoCooldownValue", true)
        if now ~= last then
            local bp = LocalPlayer:FindFirstChild("Backpack")
            if bp then
                for _, item in ipairs(bp:GetChildren()) do
                    if now then applyNoCD(item) else restoreCD(item) end
                end
            end
            if character then
                for _, item in ipairs(character:GetChildren()) do
                    if now then applyNoCD(item) else restoreCD(item) end
                end
            end
        end
        last = now
        task.wait(0.5)
    end
end)


-- ==========================================================================
-- WORLD VISUALS
-- ==========================================================================
local OrigLighting = {
    Ambient          = Lighting.Ambient,
    OutdoorAmbient   = Lighting.OutdoorAmbient,
    FogEnd           = Lighting.FogEnd,
    FogStart         = Lighting.FogStart,
    FogColor         = Lighting.FogColor,
    GlobalShadows    = Lighting.GlobalShadows,
    ClockTime        = Lighting.ClockTime,
    Brightness       = Lighting.Brightness,
    ColorShift_Bottom = Lighting.ColorShift_Bottom,
    ColorShift_Top   = Lighting.ColorShift_Top,
}

local origMaterials = {}
local origTransparencies = {}
local hiddenEffects = {}
local hiddenParticles = {}

RunService.RenderStepped:Connect(function()
    if not scriptActive then return end

    -- Fullbright
    if flag("FullBright", false) then
        Lighting.Ambient = Color3.new(1, 1, 1)
        Lighting.ColorShift_Bottom = Color3.new(1, 1, 1)
        Lighting.ColorShift_Top = Color3.new(1, 1, 1)
        Lighting.GlobalShadows = false
    end

    if flag("NoFog", false) then
        Lighting.FogEnd = 100000
        Lighting.FogStart = 100000
    end

    if flag("NoShadows", false) then
        Lighting.GlobalShadows = false
    end

    if flag("OverrideTime", false) then
        Lighting.ClockTime = flag("TimeOfDay", 14)
    end

    if flag("OverrideBright", false) then
        Lighting.Brightness = flag("Brightness", 2)
    end
end)

-- Infinite Zoom
task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("InfZoom", false)
        if now ~= last then
            pcall(function() LocalPlayer.CameraMaxZoomDistance = now and math.huge or 128 end)
        end
        last = now
        task.wait(0.3)
    end
end)

-- Remove Textures (toggle)
local function applyTex(part, strip)
    if part:IsA("BasePart") then
        if strip then
            origMaterials[part] = origMaterials[part] or part.Material
            part.Material = Enum.Material.SmoothPlastic
        else
            if origMaterials[part] then part.Material = origMaterials[part] end
        end
    end
end
task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("NoTex", false)
        if now ~= last then
            for _, v in ipairs(workspace:GetDescendants()) do applyTex(v, now) end
        end
        last = now
        task.wait(0.5)
    end
end)

-- No Blur
task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("NoBlur", false)
        if now ~= last then
            if now then
                for _, v in ipairs(Lighting:GetDescendants()) do
                    if (v:IsA("BlurEffect") or v:IsA("DepthOfFieldEffect")
                     or v:IsA("SunRaysEffect") or v:IsA("ColorCorrectionEffect")) and v.Enabled then
                        v.Enabled = false
                        table.insert(hiddenEffects, v)
                    end
                end
            else
                for _, v in ipairs(hiddenEffects) do if v and v.Parent then v.Enabled = true end end
                table.clear(hiddenEffects)
            end
        end
        last = now
        task.wait(0.3)
    end
end)

-- No Particles
task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("NoPart", false)
        if now ~= last then
            if now then
                for _, v in ipairs(workspace:GetDescendants()) do
                    if (v:IsA("ParticleEmitter") or v:IsA("Trail") or v:IsA("Beam")
                     or v:IsA("Smoke") or v:IsA("Fire") or v:IsA("Sparkles")) and v.Enabled then
                        v.Enabled = false
                        table.insert(hiddenParticles, v)
                    end
                end
            else
                for _, v in ipairs(hiddenParticles) do if v and v.Parent then v.Enabled = true end end
                table.clear(hiddenParticles)
            end
        end
        last = now
        task.wait(0.3)
    end
end)

-- X-Ray
task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("XRay", false)
        if now ~= last then
            if now then
                for _, v in ipairs(workspace:GetDescendants()) do
                    if v:IsA("BasePart") and v.Parent and not v.Parent:FindFirstChild("Humanoid") and v.Name ~= "Terrain" then
                        origTransparencies[v] = origTransparencies[v] or v.Transparency
                        v.Transparency = 0.5
                    end
                end
            else
                for part, t in pairs(origTransparencies) do
                    if part and part.Parent then part.Transparency = t end
                end
                table.clear(origTransparencies)
            end
        end
        last = now
        task.wait(0.3)
    end
end)

workspace.DescendantAdded:Connect(function(v)
    if not scriptActive then return end
    if flag("NoTex", false) then applyTex(v, true) end
    if flag("NoPart", false) then
        if (v:IsA("ParticleEmitter") or v:IsA("Trail") or v:IsA("Beam")
         or v:IsA("Smoke") or v:IsA("Fire") or v:IsA("Sparkles")) and v.Enabled then
            v.Enabled = false
            table.insert(hiddenParticles, v)
        end
    end
    if flag("XRay", false) and v:IsA("BasePart") and v.Parent
       and not v.Parent:FindFirstChild("Humanoid") and v.Name ~= "Terrain" then
        origTransparencies[v] = origTransparencies[v] or v.Transparency
        v.Transparency = 0.5
    end
end)

-- ==========================================================================
-- STAFF DETECTOR
-- ==========================================================================
local function CheckStaff(p)
    if not scriptActive or not flag("StaffDetect", false) then return end
    if p == LocalPlayer then return end
    task.spawn(function()
        local ok, isStaff = pcall(function() return p:IsInGroup(flag("StaffGroup", 10604500)) end)
        if ok and isStaff then
            if flag("StaffAction", "Notify Me") == "Kick Me" then
                LocalPlayer:Kick("Byte: staff detected — " .. p.Name)
            else
                notify("STAFF", p.DisplayName .. " (@" .. p.Name .. ")", 10, "warn")
            end
        end
    end)
end
Players.PlayerAdded:Connect(CheckStaff)

task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("StaffDetect", false)
        if now and not last then
            for _, p in ipairs(Players:GetPlayers()) do CheckStaff(p) end
        end
        last = now
        task.wait(0.5)
    end
end)

-- ==========================================================================
-- AUTO SHOP
-- ==========================================================================
local ShopPaths = {
    Weapons = {
        ["Double Barrel"] = { item = "[Double-Barrel SG] - $1519", ammo = "18[Double-Barrel SG Ammo] - $56" },
        ["Revolver"] = { item = "[Revolver] - $1463", ammo = "12 [Revolver Ammo] - $56" },
        ["LMG"] = { item = "[LMG] - $4221", ammo = "200 [LMG Ammo] - $338" },
        ["Rifle"] = { item = 139, ammo = "5 [Rifle Ammo] - $281" },
        ["Tac Shotgun"] = { item = "[TacticalShotgun] - $1970", ammo = "20[TacticalShotgun Ammo] - $68" },
        ["Shotgun"] = { item = 115, ammo = 116 },
        ["Silencer"] = { item = "[Silencer] - $450", ammo = "25 [Silencer Ammo] - $56" },
        ["SMG"] = { item = 50, ammo = 49 },
        ["P90"] = { item = "[P90] - $1126", ammo = "120[P90 Ammo] - $68" },
        ["Deagle"] = { item = "[Deagle] - $11255", ammo = "6 [Deagle Ammo] - $1462" },
        ["AK47"] = { item = "[AK47] - $2532", ammo = "90 [AK47 Ammo] - $90" },
        ["DrumGun"] = { item = "[DrumGun] - $3377", ammo = "100 [DrumGun Ammo] - $225" },
        ["Glock"] = { item = "[Glock] - $338", ammo = "30 [Glock Ammo] - $68" },
        ["AUG"] = { item = "[AUG] - $2195", ammo = "90 [AUG Ammo] - $90" },
        ["AR"] = { item = 58, ammo = 57 },
        ["Knife"] = { item = "[Knife] - $169", ammo = nil },
        ["Bat"] = { item = "[Bat] - $281", ammo = nil },
    },
    Food = {
        ["Taco"] = { item = "[Taco] - $2" },
        ["Hamburger"] = { item = "[Hamburger] - $6" },
        ["Chicken"] = { item = 43 },
        ["Pizza"] = { item = 45 },
        ["Cranberry"] = { item = 44 },
        ["Lettuce"] = { item = "[Lettuce] - $6" },
        ["Popcorn"] = { item = 145 },
    },
    Armor = {
        ["Fire Armor"] = { item = "[Fire Armor] - $2701" },
        ["High Armor"] = { item = "[High-Medium Armor] - $2589" },
        ["Medium Armor"] = { item = 73 },
    },
}

local isBuying, cancelBuy, buyReturnPos = false, false, nil

_G.ByteBuyItem = function(category, itemName, onlyAmmo)
    if isBuying then notify("Busy", "buying — wait", 2, "warn") return end
    if not rootPart then return end
    local dict = ShopPaths[category]
    if not dict or not dict[itemName] then return end
    local entry = dict[itemName]
    local shop = workspace:FindFirstChild("Ignored") and workspace.Ignored:FindFirstChild("Shop")
    if not shop then return end

    local function get(id)
        if type(id) == "string" then return shop:FindFirstChild(id)
        elseif type(id) == "number" then return shop:GetChildren()[id] end
    end

    local function click(obj, times)
        if not obj or cancelBuy then return end
        local tp = obj:IsA("Model") and obj.PrimaryPart or obj:FindFirstChild("Head") or obj
        local cd = obj:FindFirstChildWhichIsA("ClickDetector", true)
        if tp and cd then
            rootPart.Velocity = Vector3.zero
            rootPart.CFrame = tp.CFrame
            task.wait(0.25)
            if cancelBuy then return end
            for i = 1, (times or 1) do
                if cancelBuy then break end
                pcall(function() fireclickdetector(cd) end)
                task.wait(0.05)
            end
            task.wait(0.25)
        end
    end

    isBuying = true
    cancelBuy = false
    buyReturnPos = rootPart.CFrame

    task.spawn(function()
        if not onlyAmmo and not cancelBuy then click(get(entry.item), 1) end
        if entry.ammo and not cancelBuy then
            local perClick = 15
            if type(entry.ammo) == "string" then
                local n = entry.ammo:match("^(%d+)")
                if n then perClick = tonumber(n) end
            end
            local target = flag("TargetAmmo", 150)
            local clicks = math.max(1, math.ceil(target / perClick))
            click(get(entry.ammo), clicks)
        end
        if not cancelBuy and buyReturnPos then
            rootPart.Velocity = Vector3.zero
            rootPart.CFrame = buyReturnPos
        end
        isBuying = false
        buyReturnPos = nil
    end)
end

-- Auto buy on respawn
LocalPlayer.CharacterAdded:Connect(function(char)
    task.wait(2)
    if not scriptActive then return end
    if flag("AutoBuyWeapon", false) then _G.ByteBuyItem("Weapons", flag("ShopWeapon", "AK47"), false) end
    if flag("AutoBuyArmor", false)  then _G.ByteBuyItem("Armor",   flag("ShopArmor",  "High Armor"), false) end
    if flag("AutoBuyFood", false)   then _G.ByteBuyItem("Food",    flag("ShopFood",   "Hamburger"), false) end
end)

-- Auto restock ammo
task.spawn(function()
    while scriptActive do
        task.wait(1)
        if flag("AutoRestock", false) and not isBuying and character then
            local tool = character:FindFirstChildOfClass("Tool")
            if tool then
                local ammo = tool:FindFirstChild("Ammo")
                if ammo and ammo.Value <= flag("RestockAt", 20) then
                    local matched
                    for name, data in pairs(ShopPaths.Weapons) do
                        if tool.Name:lower():find(name:lower()) or
                           (type(data.item) == "string" and data.item:lower():find(tool.Name:lower())) then
                            matched = name; break
                        end
                    end
                    if matched then
                        notify("Restock", matched, 2)
                        _G.ByteBuyItem("Weapons", matched, true)
                    end
                end
            end
        end
    end
end)

-- ==========================================================================
-- CHAT SPY
-- ==========================================================================
local chatConns = {}
local function hookChat(p)
    if chatConns[p.Name] then chatConns[p.Name]:Disconnect() end
    chatConns[p.Name] = p.Chatted:Connect(function(msg)
        if not flag("ChatSpy", false) then return end
        pcall(function()
            if TextChatService.ChatVersion == Enum.ChatVersion.TextChatService then
                local ch = TextChatService:FindFirstChild("TextChannels")
                       and TextChatService.TextChannels:FindFirstChild("RBXSystem")
                if ch then ch:DisplaySystemMessage("<font color='#c8a8ff'>" .. p.Name .. ":</font> " .. msg) end
            else
                StarterGui:SetCore("ChatMakeSystemMessage", {
                    Text = p.Name .. ": " .. msg,
                    Color = Color3.fromRGB(200, 168, 255),
                    Font = Enum.Font.SourceSansBold,
                    FontSize = Enum.FontSize.Size18,
                })
            end
        end)
    end)
end

task.spawn(function()
    local last = false
    while scriptActive do
        local now = flag("ChatSpy", false)
        if now and not last then
            pcall(function()
                if TextChatService.ChatVersion == Enum.ChatVersion.TextChatService then
                    if TextChatService:FindFirstChild("ChatWindowConfiguration") then
                        TextChatService.ChatWindowConfiguration.Enabled = true
                    end
                    if TextChatService:FindFirstChild("ChatInputBarConfiguration") then
                        TextChatService.ChatInputBarConfiguration.Enabled = true
                    end
                else
                    StarterGui:SetCoreGuiEnabled(Enum.CoreGuiType.Chat, true)
                end
            end)
            for _, p in ipairs(Players:GetPlayers()) do hookChat(p) end
            chatConns["_added"] = Players.PlayerAdded:Connect(hookChat)
            notify("Chat Spy", "enabled", 2, "success")
        elseif not now and last then
            for _, c in pairs(chatConns) do pcall(function() c:Disconnect() end) end
            table.clear(chatConns)
            notify("Chat Spy", "disabled", 2)
        end
        last = now
        task.wait(0.3)
    end
end)

-- ==========================================================================
-- UNLOAD HOOKS — registered here where every subsystem local is in scope, so
-- the Settings-tab "Unload" button tears the entire script down in one click:
-- the kill-switch, then the ESP render objects, then the floating keybind bar.
-- (The main window, watermark HUD, notifications and blur are handled in
-- Window:Destroy and the Bit:Unload sweep.)
-- ==========================================================================
Bit:OnUnload(function() scriptActive = false end)

Bit:OnUnload(function()
    -- ESP / aim render objects: Drawings use :Remove(), Highlights use :Destroy().
    pcall(function() if FOVCircle then FOVCircle:Remove() end end)
    pcall(function() if TargetTracer then TargetTracer:Remove() end end)
    pcall(function() if TargetHighlight then TargetHighlight:Destroy() end end)
    for _, c in pairs(espCache) do
        pcall(function() c.text:Remove() end)
        pcall(function() c.box:Remove() end)
        pcall(function() c.tracer:Remove() end)
        pcall(function() c.cham:Destroy() end)
    end
    table.clear(espCache)
end)

Bit:OnUnload(function()
    -- Floating keybind bar: its own ScreenGui + poll loop (loop exits once
    -- KeybindBar.Gui.Parent is nil).
    if KeybindBar and KeybindBar.Gui then
        pcall(function() KeybindBar.Gui:Destroy() end)
        KeybindBar.Gui = nil
    end
end)

-- ==========================================================================
-- FINAL
-- ==========================================================================
notify("Byte", "loaded — press RightShift to toggle UI", 4, "success")
print("[Byte] loaded — discord.gg/xbyte")

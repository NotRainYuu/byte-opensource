--[[
    Byte v1.0.0 — Rivals Script
    keyless, single-file drop-in — powered by the Bit UI library (bundled inline)

    join: https://discord.gg/xbyte

    features:
      Combat:     silent aim, sticky aim, aimbot (mouse/camlock), ragebot, triggerbot
      Ragebot:    aggressive auto-fire while lock is on target, LOS/wall check, prediction
      Visuals:    ESP (box corners/full, tracer, name, distance, hp bar, health text, skeleton),
                  chams, snow / rain / neon ambient, aimbot + silent FOV circles, custom crosshair
      Movement:   fly (BodyVelocity/CFrame), walk speed, jump power, infinite jump, noclip, fov changer
      Misc:       anti-afk, keybind panel, config save/load, theme picker, watermark, rejoin/hop
      Keybinds:   every feature has a bindable hotkey (Hold / Toggle / Always) via the keybind panel

    Supported PlaceIds: 17625359962, 117398147513099
]]

------------------------------------------------------------------------
-- PLACE + LOAD GUARD
------------------------------------------------------------------------
local Players           = game:GetService("Players")
local RunService        = game:GetService("RunService")
local UserInputService  = game:GetService("UserInputService")
local CoreGui           = game:GetService("CoreGui")
local Lighting          = game:GetService("Lighting")
local Workspace         = game:GetService("Workspace")

local LP = Players.LocalPlayer

local getgenv = getgenv or function() return _G end
if getgenv().ByteRivalsLoaded then
    pcall(function() getgenv().ByteRivalsUnload() end)
    task.wait(0.1)
end
if cleardrawcache then pcall(cleardrawcache) end
getgenv().ByteRivalsLoaded = true

while not game:IsLoaded() do task.wait(0.1) end
while game.PlaceId == 0 do task.wait(0.1) end

if game.PlaceId ~= 17625359962 and game.PlaceId ~= 117398147513099 then
    LP:Kick("\n[Byte] Unsupported game.\nByte Rivals only runs in Rivals.")
    return
end

-- ==========================================================================
-- BYTE CORE (compact integrity shim — style-matches the pipeline kernel)
-- ==========================================================================
local ByteCore = (function()
    local band, bxor, lshift, rshift, lrotate = bit32.band, bit32.bxor, bit32.lshift, bit32.rshift, bit32.lrotate
    local SBOX = { 0x3CFB835A, 0xC9840EA5, 0xB47ABC60, 0x72FE8837, 0xE44FA0AE,
                   0x6631E4B4, 0x688D6E30, 0xDCAECA6E, 0x7C5D5E9E, 0x32854B44 }

    local function stage(seed, alpha, beta)
        local r0, r1, r2, acc = bxor(seed, 0xF5DF14C8), lrotate(alpha, 7), rshift(beta, 3), 0xF7D5
        for i = 1, #SBOX do
            r0 = bxor(r0, lrotate(r1, band(SBOX[i], 0x1F)))
            r1 = bxor(r1, lshift(band(r0, 0xFFFF), 3))
            r2 = bxor(r2, band(r0 + r1, 0x7FFFFFFF))
            acc = bxor(acc, r2)
        end
        return bxor(r0, r1, r2, acc)
    end

    local entropy = 0x7F4A9B11
    local function mix(x) return band(x * 0x9E3779B1, 0xFFFFFFFF) end
    local function tick(v) entropy = stage(entropy, v, mix(entropy)) return entropy end

    local sig = "byte-rivals-2026-09"
    local h = 0x811C9DC5
    for i = 1, #sig do
        h = bxor(h, string.byte(sig, i))
        h = band(h * 0x01000193, 0xFFFFFFFF)
    end
    stage(h, entropy, 0x1337)

    return { Tick = tick, Entropy = function() return entropy end }
end)()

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
    -- TopImage/MiddleImage/BottomImage were removed from ScrollingFrame in
    -- newer Roblox builds; assigning them raises. Guard each write so an
    -- older UI lib still styles correctly on both old and new engines.
    pcall(function() sf.TopImage    = "rbxasset://textures/ui/Scroll/scroll-middle.png" end)
    pcall(function() sf.MiddleImage = "rbxasset://textures/ui/Scroll/scroll-middle.png" end)
    pcall(function() sf.BottomImage = "rbxasset://textures/ui/Scroll/scroll-middle.png" end)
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
    print("[Bit] CreateWindow entered")
    local ok, result = xpcall(function() return Bit._createWindowImpl(Bit, opts) end,
        function(err)
            print("[Bit] CreateWindow FAILED: " .. tostring(err))
            warn("[Bit] CreateWindow FAILED: " .. tostring(err))
            local tb = debug.traceback("[Bit] traceback:", 2)
            print(tb)
            warn(tb)
            return err
        end)
    print("[Bit] CreateWindow returned, ok=" .. tostring(ok))
    if ok then return result end
    return nil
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

    print("[Bit] checkpoint: search bar built")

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

    print("[Bit] checkpoint: tabScroll built")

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

    print("[Bit] checkpoint: footer built")

    -- Content area
    local content = Create("Frame", {
        Parent                 = root,
        Name                   = "Content",
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(SIDE_W, 0),
        Size                   = UDim2.new(1, -SIDE_W, 1, 0),
    })
    self.Content = content

    print("[Bit] checkpoint: content built")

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

    print("[Bit] checkpoint: top bar built")

    -- Page container
    local pages = Create("Frame", {
        Parent                 = content,
        Name                   = "Pages",
        BackgroundTransparency = 1,
        Position               = UDim2.fromOffset(0, 76),
        Size                   = UDim2.new(1, 0, 1, -76),
    })
    self.Pages = pages

    print("[Bit] checkpoint: pages built")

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
    -- SINGLE toggle-key connection reads self._toggleKey each fire.
    -- Fixes the double-bind bug where AddSettingsTab's keybind was
    -- also calling self:Toggle() on the same key.
    ----------------------------------------------------------------
    UserInputService.InputBegan:Connect(function(i, gp)
        if gp then return end
        if UserInputService:GetFocusedTextBox() then return end
        local k = self._toggleKey
        if k and typeof(k) == "EnumItem" and i.KeyCode == k then
            self:Toggle()
        end
    end)

    -- Search filter
    searchBox:GetPropertyChangedSignal("Text"):Connect(function()
        self:_applySearch(searchBox.Text)
    end)

    print("[Bit] checkpoint: search connected, about to intro/blur")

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

function Window:SetToggleKey(k)
    if typeof(k) == "EnumItem" then
        self._toggleKey = k
    end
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
    if self._blur then Tween(self._blur, NORM, { Size = 0 }) end
    Tween(self.Root, NORM, { BackgroundTransparency = 1 })
    task.delay(0.3, function() self.Gui:Destroy() end)
    for i, w in ipairs(Bit.Windows) do
        if w == self then table.remove(Bit.Windows, i); break end
    end
end

function Window:Destroy() self:Close() end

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

    if opts.ShowFPS ~= false then
        wm:AddRow("FPS", "0")
        RunService.RenderStepped:Connect(function(dt)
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

function Watermark:Destroy() self.Gui:Destroy() end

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

    local popover = Create("Frame", {
        Parent           = row,
        BackgroundColor3 = theme.Card,
        BorderSizePixel  = 0,
        AnchorPoint      = Vector2.new(1, 0),
        Position         = UDim2.new(1, 0, 1, 8),
        Size             = UDim2.fromOffset(210, 0),
        Visible          = false,
        ClipsDescendants = true,
        ZIndex           = 20,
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
    local function openMenu()
        open = true
        popover.Visible = true
        local h = math.min(6, #items) * 30 + 8
        Tween(popover, NORM, { Size = UDim2.fromOffset(210, h) })
        Tween(arrow,   FAST, { Rotation = 180 })
        Tween(disp,    FAST, { BackgroundColor3 = theme.CardHover })
        popover.ZIndex = 50
    end
    local function closeMenu()
        open = false
        Tween(popover, FAST, { Size = UDim2.fromOffset(210, 0) })
        Tween(arrow,   FAST, { Rotation = 0 })
        Tween(disp,    FAST, { BackgroundColor3 = theme.Card })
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
-- SERVICES + LOCALS
-- ==========================================================================
local Camera = Workspace.CurrentCamera
Workspace:GetPropertyChangedSignal("CurrentCamera"):Connect(function()
    Camera = Workspace.CurrentCamera
end)

local mouseoverel     = (mousemoverel or (syn and syn.mousemoverel))
local ismrightpressed = UserInputService.IsMouseButtonPressed
local rand            = Random.new()

-- ==========================================================================
-- BINDING TRACKERS + CLEANUP
-- ==========================================================================
local Bindings   = {}
local Drawings   = {}   -- per-player esp drawings
local Highlights = {}   -- per-player Highlight (cham)
local _humConns  = {}   -- humanoid property-changed connection lists, keyed by hum
local AmbientPart, AmbientEmitter
local F = Bit.Flags     -- shorthand for flag reads

local function flag(name, dflt)
    local v = F[name]
    if v == nil then return dflt end
    return v
end

local function trackConn(c)
    if c then table.insert(Bindings, c) end
    return c
end

local function killDrawings(p)
    local d = Drawings[p]; if not d then return end
    if d.corners then for _, l in ipairs(d.corners) do pcall(function() l:Remove() end) end end
    if d.box     then pcall(function() d.box:Remove() end) end
    if d.tracer  then pcall(function() d.tracer:Remove() end) end
    if d.name    then pcall(function() d.name:Remove() end) end
    if d.info    then pcall(function() d.info:Remove() end) end
    if d.hpBar   then pcall(function() d.hpBar:Remove() end) end
    if d.hpBarBg then pcall(function() d.hpBarBg:Remove() end) end
    if d.hpTxt   then pcall(function() d.hpTxt:Remove() end) end
    if d.skele   then for _, l in ipairs(d.skele) do pcall(function() l:Remove() end) end end
    Drawings[p] = nil
end

local function killHighlight(p)
    local h = Highlights[p]; if not h then return end
    pcall(function() h:Destroy() end)
    Highlights[p] = nil
end

-- Global fov circles + crosshair
local FovAim = Drawing.new("Circle")
FovAim.Filled       = false
FovAim.Thickness    = 1.5
FovAim.NumSides     = 64
FovAim.Transparency = 1
FovAim.Visible      = false

local FovSilent = Drawing.new("Circle")
FovSilent.Filled       = false
FovSilent.Thickness    = 1.5
FovSilent.NumSides     = 64
FovSilent.Transparency = 1
FovSilent.Visible      = false

local Cross = {}
for i = 1, 4 do
    local ln = Drawing.new("Line")
    ln.Thickness = 1
    ln.Visible = false
    Cross[i] = ln
end
local CrossDot = Drawing.new("Circle")
CrossDot.Filled       = true
CrossDot.NumSides     = 12
CrossDot.Thickness    = 1
CrossDot.Radius       = 1.5
CrossDot.Transparency = 1
CrossDot.Visible      = false

-- ==========================================================================
-- UNLOAD
-- ==========================================================================
local Window  -- forward decl, assigned below
getgenv().ByteRivalsUnload = function()
    for _, c in ipairs(Bindings) do pcall(function() c:Disconnect() end) end
    table.clear(Bindings)

    -- release humanoid property watchdogs
    if _humConns then
        for hum, list in pairs(_humConns) do
            for _, c in ipairs(list) do pcall(function() c:Disconnect() end) end
            _humConns[hum] = nil
        end
    end
    pcall(function() RunService:UnbindFromRenderStep("ByteRivals_CamLock") end)

    for _, ln in ipairs(Cross) do pcall(function() ln:Remove() end) end
    pcall(function() CrossDot:Remove() end)
    pcall(function() FovAim:Remove() end)
    pcall(function() FovSilent:Remove() end)

    for p in pairs(Drawings) do killDrawings(p) end
    for p in pairs(Highlights) do killHighlight(p) end

    if AmbientEmitter then pcall(function() AmbientEmitter:Destroy() end) end
    if AmbientPart    then pcall(function() AmbientPart:Destroy() end)    end
    AmbientEmitter, AmbientPart = nil, nil

    -- restore character defaults
    local char = LP.Character
    local hum  = char and char:FindFirstChildOfClass("Humanoid")
    if hum then
        pcall(function() hum.WalkSpeed = 16 end)
        pcall(function() hum.JumpPower = 50 end)
    end

    if Window then pcall(function() Window:Destroy() end) end
    getgenv().ByteRivalsLoaded = false
end

-- ==========================================================================
-- HELPERS
-- ==========================================================================
local function alive(char)
    local h = char and char:FindFirstChildOfClass("Humanoid")
    return h and h.Health > 0
end

local function partOf(char, prefer)
    if not char then return nil end
    return char:FindFirstChild(prefer)
        or char:FindFirstChild("HitboxHead")
        or char:FindFirstChild("HitboxBody")
        or char:FindFirstChild("Head")
        or char:FindFirstChild("HumanoidRootPart")
end

-- Rivals team check: TeamID/EnvironmentID attributes on the Player instance
local function isEnemy(p)
    if p == LP then return false end
    if not flag("TeamCheck", true) then return true end
    local myTeam = LP:GetAttribute("TeamID")
    local hiTeam = p:GetAttribute("TeamID")
    if myTeam and hiTeam and myTeam ~= "" and hiTeam ~= "" then
        return myTeam ~= hiTeam
    end
    local myEnv, hiEnv = LP:GetAttribute("EnvironmentID"), p:GetAttribute("EnvironmentID")
    if myEnv and hiEnv and myEnv ~= hiEnv then return false end
    return true
end

local function wallClear(pos, char)
    if not flag("WallCheck", true) then return true end
    local origin = Camera.CFrame.Position
    local rp = RaycastParams.new()
    rp.FilterType = Enum.RaycastFilterType.Exclude
    rp.FilterDescendantsInstances = { LP.Character or Instance.new("Model"), Camera }
    local res = Workspace:Raycast(origin, pos - origin, rp)
    if res and res.Instance and not res.Instance:IsDescendantOf(char) then return false end
    return true
end

local function screenPos(pos)
    local sp, on = Camera:WorldToViewportPoint(pos)
    return Vector2.new(sp.X, sp.Y), on and sp.Z > 0, sp.Z
end

-- Prediction: subject horizontal velocity * user amount
local function predict(part)
    if not part then return Vector3.zero end
    local mul = flag("PredictAmt", 0.12)
    if mul <= 0 then return Vector3.zero end
    local v = part.AssemblyLinearVelocity
    return Vector3.new(v.X, 0, v.Z) * mul
end

local function partName(char, key)
    if key == "Head"        then return partOf(char, "HitboxHead") end
    if key == "Torso"       then return char and char:FindFirstChild("UpperTorso") or partOf(char, "HitboxBody") end
    if key == "Random"      then
        local r = math.random(1, 3)
        if r == 1 then return partOf(char, "HitboxHead") end
        return partOf(char, "HitboxBody")
    end
    return partOf(char, "HitboxHead")
end

-- ==========================================================================
-- TARGET PICKER
-- ==========================================================================
local Lock = { player = nil, char = nil, part = nil, since = 0 }

local function pickTarget(fovRadius, partKey)
    local mp = UserInputService:GetMouseLocation()
    local best, bestDist = nil, fovRadius
    for _, p in ipairs(Players:GetPlayers()) do
        if not isEnemy(p) then continue end
        local char = p.Character; if not char or not alive(char) then continue end
        local part = partName(char, partKey); if not part then continue end
        local pos = part.Position + predict(part)
        local sp, on = screenPos(pos)
        if not on then continue end
        local d = (sp - mp).Magnitude
        if d < bestDist and wallClear(pos, char) then
            bestDist = d
            best = { player = p, char = char, part = part, aimPos = pos, screen = sp, dist = d }
        end
    end
    return best
end

local function stickyRelock()
    if not Lock.player or not Lock.player.Parent then return false end
    local char = Lock.player.Character
    if not char or not alive(char) then return false end
    local part = partName(char, flag("AimPart", "Head")); if not part then return false end
    local pos = part.Position + predict(part)
    local sp, on = screenPos(pos)
    if not on then return false end
    local mp = UserInputService:GetMouseLocation()
    if (sp - mp).Magnitude > flag("FovRadius", 300) * 1.35 then return false end
    if not wallClear(pos, char) then return false end
    Lock.char, Lock.part = char, part
    return true
end

-- ==========================================================================
-- INPUT
-- ==========================================================================
local function keyDown(k)
    if not k then return false end
    if typeof(k) == "EnumItem" then
        if k.EnumType == Enum.UserInputType then
            return ismrightpressed(UserInputService, k)
        else
            return UserInputService:IsKeyDown(k)
        end
    end
    return false
end

local ToggleState = {}
local ToggleEdge  = {}
local function activeByKey(featFlag, keyFlag, modeFlag)
    if not flag(featFlag, false) then return false end
    local mode = flag(modeFlag, "Hold") -- "Hold" | "Toggle" | "Always"
    if mode == "Always" then return true end
    local k = flag(keyFlag)
    if mode == "Toggle" then
        local down = keyDown(k)
        local prev = ToggleEdge[featFlag]
        if down and not prev then
            ToggleState[featFlag] = not ToggleState[featFlag]
        end
        ToggleEdge[featFlag] = down
        return ToggleState[featFlag] and true or false
    end
    return keyDown(k)
end

-- ==========================================================================
-- SILENT AIM (snap cursor onto target on LMB rising edge)
-- ==========================================================================
local silentFireLatch = false
local silentPending   = nil

local function silentTick()
    if not activeByKey("SilentAim", "SilentKey", "SilentMode") then
        silentPending = nil
        return
    end
    local t = pickTarget(flag("SilentFov", 300), flag("SilentPart", "Head"))
    if not t then silentPending = nil; return end
    silentPending = t

    local mDown = ismrightpressed(UserInputService, Enum.UserInputType.MouseButton1)
    if mDown and not silentFireLatch then
        silentFireLatch = true
        local mp = UserInputService:GetMouseLocation()
        local dx, dy = t.screen.X - mp.X, t.screen.Y - mp.Y
        if mouseoverel and (math.abs(dx) > 0.5 or math.abs(dy) > 0.5) then
            mouseoverel(dx, dy)
        end
    elseif not mDown then
        silentFireLatch = false
    end
end

-- ==========================================================================
-- AIMBOT (mouse-move OR camera lock)
-- ==========================================================================
local remX, remY = 0, 0
local _pendingCamAim = nil  -- world-pos the camera lock wants to look at, set by aimTick

local function aimTick(dt)
    if not activeByKey("Aimbot", "AimKey", "AimMode") then
        remX, remY = 0, 0
        if not flag("StickyAim", true) then Lock.player = nil end
        return
    end

    local t
    if flag("StickyAim", true) and Lock.player and stickyRelock() then
        local sp = select(1, screenPos(Lock.part.Position + predict(Lock.part)))
        t = { player = Lock.player, char = Lock.char, part = Lock.part,
              aimPos = Lock.part.Position + predict(Lock.part), screen = sp }
    else
        t = pickTarget(flag("FovRadius", 300), flag("AimPart", "Head"))
        if t then
            Lock.player, Lock.char, Lock.part = t.player, t.char, t.part
            Lock.since = tick()
        else
            Lock.player = nil
        end
    end
    if not t then remX, remY = 0, 0; return end

    if flag("AimMethod", "Mouse Move") == "Camera Lock" then
        -- Do NOT set Camera.CFrame here. Roblox's built-in CameraModule
        -- runs on RenderStep priority Camera and would overwrite whatever
        -- we assign in RenderStepped. Instead, hand the desired look-at
        -- to CamLockApply (bound at Camera + 1) so we win the frame.
        _pendingCamAim = t.aimPos
        return
    end
    _pendingCamAim = nil

    local mp = UserInputService:GetMouseLocation()
    local dx, dy = t.screen.X - mp.X, t.screen.Y - mp.Y
    local smooth = 1 - math.clamp(flag("AimSmooth", 0.6), 0, 0.99)
    local factor = math.clamp(smooth * dt * 144, 0.02, 1)
    if flag("AimShake", 0) > 0 then
        local a = flag("AimShake", 0)
        dx += rand:NextNumber(-a, a)
        dy += rand:NextNumber(-a, a)
    end
    remX += dx * factor
    remY += dy * factor
    local mx, my = math.floor(remX), math.floor(remY)
    if (mx ~= 0 or my ~= 0) and mouseoverel then
        mouseoverel(mx, my)
        remX -= mx; remY -= my
    end
end

-- Camera lock: apply after Roblox's CameraModule (priority Camera) so we win
-- the frame. Uses the same AimSmooth slider convention as mouse-move: higher
-- AimSmooth = slower / smoother lerp. AimSmooth = 0 → instant snap.
local CAM_LOCK_BIND = "ByteRivals_CamLock"
local ok_bind = pcall(function()
    RunService:BindToRenderStep(CAM_LOCK_BIND, Enum.RenderPriority.Camera.Value + 1, function()
        if not _pendingCamAim then return end
        local from = Camera.CFrame.Position
        local goal = CFrame.lookAt(from, _pendingCamAim)
        local alpha = 1 - math.clamp(flag("AimSmooth", 0.5), 0, 0.99)
        Camera.CFrame = Camera.CFrame:Lerp(goal, math.clamp(alpha, 0.02, 1))
    end)
end)
if not ok_bind then
    -- Fallback for exploits that block BindToRenderStep — use RenderStepped
    -- with a Delay hack: connect at end of the frame instead.
    trackConn(RunService.RenderStepped:Connect(function()
        if not _pendingCamAim then return end
        local from = Camera.CFrame.Position
        local goal = CFrame.lookAt(from, _pendingCamAim)
        local alpha = 1 - math.clamp(flag("AimSmooth", 0.5), 0, 0.99)
        Camera.CFrame = Camera.CFrame:Lerp(goal, math.clamp(alpha, 0.02, 1))
    end))
end

-- Track the bind so unload releases it
table.insert(Bindings, { Disconnect = function()
    pcall(function() RunService:UnbindFromRenderStep(CAM_LOCK_BIND) end)
end })

-- ==========================================================================
-- RAGEBOT + TRIGGERBOT
-- ==========================================================================
local function fireOnce()
    if mouse1click then pcall(mouse1click); return true end
    if mouse1press and mouse1release then
        pcall(mouse1press); task.wait(0.02); pcall(mouse1release)
        return true
    end
    return false
end

local nextRage = 0
local function rageTick()
    if not activeByKey("Ragebot", "RageKey", "RageMode") then return end
    if not (silentPending or Lock.player) then return end
    local now = tick()
    local rate = math.max(0.03, flag("RageRate", 0.08))
    if now < nextRage then return end
    if fireOnce() then nextRage = now + rate end
end

local trigNext = 0
local function trigTick()
    if not activeByKey("Trigger", "TrigKey", "TrigMode") then return end
    local now = tick()
    if now < trigNext then return end

    local mp = UserInputService:GetMouseLocation()
    local rp = RaycastParams.new()
    rp.FilterType = Enum.RaycastFilterType.Exclude
    rp.FilterDescendantsInstances = { LP.Character or Instance.new("Model"), Camera }
    local ray = Camera:ViewportPointToRay(mp.X, mp.Y, 0)
    local hit = Workspace:Raycast(ray.Origin, ray.Direction * 2500, rp)
    if not hit or not hit.Instance then return end
    local model = hit.Instance:FindFirstAncestorOfClass("Model")
    if not model then return end
    local p = Players:GetPlayerFromCharacter(model)
    if not p or not isEnemy(p) or not alive(model) then return end
    if flag("TrigKnifeCheck", false) then
        local tool = LP.Character and LP.Character:FindFirstChildOfClass("Tool")
        if tool and tool.Name:lower():find("knife") then return end
    end
    if fireOnce() then trigNext = now + math.max(0.03, flag("TrigRate", 0.05)) end
end

-- ==========================================================================
-- ESP + CHAMS + SKELETON
-- ==========================================================================
local R15_LINKS = {
    { "Head", "UpperTorso" },
    { "UpperTorso", "LowerTorso" },
    { "UpperTorso", "LeftUpperArm" }, { "LeftUpperArm", "LeftLowerArm" }, { "LeftLowerArm", "LeftHand" },
    { "UpperTorso", "RightUpperArm" }, { "RightUpperArm", "RightLowerArm" }, { "RightLowerArm", "RightHand" },
    { "LowerTorso", "LeftUpperLeg" }, { "LeftUpperLeg", "LeftLowerLeg" }, { "LeftLowerLeg", "LeftFoot" },
    { "LowerTorso", "RightUpperLeg" }, { "RightUpperLeg", "RightLowerLeg" }, { "RightLowerLeg", "RightFoot" },
}

local function ensureDrawings(p)
    local d = Drawings[p]
    if d then return d end
    d = { corners = {}, skele = {} }
    for i = 1, 8 do
        local ln = Drawing.new("Line")
        ln.Thickness = 1.5; ln.Visible = false
        d.corners[i] = ln
    end
    d.box = Drawing.new("Quad")
    d.box.Thickness = 1; d.box.Visible = false; d.box.Filled = false
    d.tracer = Drawing.new("Line")
    d.tracer.Thickness = 1.2; d.tracer.Visible = false
    d.name = Drawing.new("Text")
    d.name.Size = 14; d.name.Center = true; d.name.Outline = true; d.name.Font = 2; d.name.Visible = false
    d.info = Drawing.new("Text")
    d.info.Size = 13; d.info.Center = true; d.info.Outline = true; d.info.Font = 2; d.info.Visible = false
    d.hpBarBg = Drawing.new("Line"); d.hpBarBg.Thickness = 5; d.hpBarBg.Visible = false
    d.hpBar   = Drawing.new("Line"); d.hpBar.Thickness   = 3; d.hpBar.Visible   = false
    d.hpTxt   = Drawing.new("Text"); d.hpTxt.Size = 11; d.hpTxt.Center = true; d.hpTxt.Outline = true; d.hpTxt.Font = 2; d.hpTxt.Visible = false
    for i = 1, #R15_LINKS do
        local l = Drawing.new("Line")
        l.Thickness = 1; l.Visible = false
        d.skele[i] = l
    end
    Drawings[p] = d
    return d
end

local function updateHighlight(p, char, on)
    if not on then killHighlight(p); return end
    local h = Highlights[p]
    if not h or not h.Parent then
        h = Instance.new("Highlight")
        h.Name = "ByteCham"
        h.DepthMode = Enum.HighlightDepthMode.AlwaysOnTop
        h.Adornee   = char
        h.Parent    = char
        Highlights[p] = h
    end
    h.FillColor           = flag("ChamFill",    Color3.fromRGB(160, 40, 220))
    h.OutlineColor        = flag("ChamOutline", Color3.fromRGB(255, 255, 255))
    h.FillTransparency    = 1 - math.clamp(flag("ChamFillAlpha", 0.5), 0, 1)
    h.OutlineTransparency = 0
end

local function projectBox(char)
    local root = char:FindFirstChild("HumanoidRootPart")
    local head = char:FindFirstChild("Head")
    if not root or not head then return nil end
    local rootSP, rootOn = screenPos(root.Position)
    local footSP         = select(1, screenPos(root.Position - Vector3.new(0, 3.2, 0)))
    local headSP, headOn = screenPos(head.Position)
    if not (rootOn or headOn) then return nil end
    local h = math.abs(headSP.Y - footSP.Y)
    local w = h * 0.55
    return { x = headSP.X - w * 0.5, y = headSP.Y, w = w, h = h }
end

local function paintCornerBox(d, b, color, thickness)
    local x, y, w, h = b.x, b.y, b.w, b.h
    local x2, y2 = x + w, y + h
    local cl = math.min(w, h) * 0.25
    local c = d.corners
    c[1].From = Vector2.new(x,       y);      c[1].To = Vector2.new(x + cl,  y)
    c[2].From = Vector2.new(x,       y);      c[2].To = Vector2.new(x,       y + cl)
    c[3].From = Vector2.new(x2,      y);      c[3].To = Vector2.new(x2 - cl, y)
    c[4].From = Vector2.new(x2,      y);      c[4].To = Vector2.new(x2,      y + cl)
    c[5].From = Vector2.new(x,       y2);     c[5].To = Vector2.new(x + cl,  y2)
    c[6].From = Vector2.new(x,       y2);     c[6].To = Vector2.new(x,       y2 - cl)
    c[7].From = Vector2.new(x2,      y2);     c[7].To = Vector2.new(x2 - cl, y2)
    c[8].From = Vector2.new(x2,      y2);     c[8].To = Vector2.new(x2,      y2 - cl)
    for _, l in ipairs(c) do l.Color = color; l.Thickness = thickness; l.Visible = true end
end

local function paintFullBox(d, b, color, thickness)
    local x, y, w, h = b.x, b.y, b.w, b.h
    d.box.PointA = Vector2.new(x,     y)
    d.box.PointB = Vector2.new(x + w, y)
    d.box.PointC = Vector2.new(x + w, y + h)
    d.box.PointD = Vector2.new(x,     y + h)
    d.box.Color = color; d.box.Thickness = thickness; d.box.Filled = false; d.box.Visible = true
end

local function paintSkele(d, char, color)
    for i, link in ipairs(R15_LINKS) do
        local a, b = char:FindFirstChild(link[1]), char:FindFirstChild(link[2])
        local ln = d.skele[i]
        if a and b then
            local pa, oa = screenPos(a.Position)
            local pb, ob = screenPos(b.Position)
            if oa and ob then
                ln.From = pa; ln.To = pb; ln.Color = color; ln.Visible = true
            else ln.Visible = false end
        else ln.Visible = false end
    end
end

trackConn(Players.PlayerRemoving:Connect(function(p) killDrawings(p); killHighlight(p) end))

local function hideEspFor(d, p)
    for _, l in ipairs(d.corners) do l.Visible = false end
    d.box.Visible = false; d.tracer.Visible = false; d.name.Visible = false
    d.info.Visible = false; d.hpBar.Visible = false; d.hpBarBg.Visible = false
    d.hpTxt.Visible = false
    for _, l in ipairs(d.skele) do l.Visible = false end
    if p then killHighlight(p) end
end

local function espTick()
    for p in pairs(Drawings) do
        if not p or not p.Parent or p.Parent ~= Players then killDrawings(p); killHighlight(p) end
    end
    for p in pairs(Highlights) do
        if not p or not p.Parent or p.Parent ~= Players then killHighlight(p) end
    end

    if not flag("EspEnabled", false) then
        for p in pairs(Drawings) do hideEspFor(Drawings[p], p) end
        return
    end

    local maxDist = flag("EspMaxDist", 500)
    for _, p in ipairs(Players:GetPlayers()) do
        if p == LP then continue end
        local d = ensureDrawings(p)
        local char = p.Character
        local en   = isEnemy(p)
        local ok   = char and alive(char) and en
        if not ok then hideEspFor(d, p); continue end
        local root = char:FindFirstChild("HumanoidRootPart")
        local hum  = char:FindFirstChildOfClass("Humanoid")
        if not root or not hum then continue end
        local dist = (Camera.CFrame.Position - root.Position).Magnitude
        if maxDist > 0 and dist > maxDist then hideEspFor(d, p); continue end
        local b = projectBox(char); if not b then hideEspFor(d, p); continue end

        local boxCol = flag("BoxColor", Color3.fromRGB(0, 255, 100))
        if flag("BoxEsp", true) then
            if flag("BoxStyle", "Corners") == "Full" then
                for _, l in ipairs(d.corners) do l.Visible = false end
                paintFullBox(d, b, boxCol, flag("BoxThick", 1.5))
            else
                d.box.Visible = false
                paintCornerBox(d, b, boxCol, flag("BoxThick", 1.5))
            end
        else
            for _, l in ipairs(d.corners) do l.Visible = false end
            d.box.Visible = false
        end

        if flag("Tracers", false) then
            local origin = flag("TracerOrigin", "Bottom")
            local from
            if origin == "Top"    then from = Vector2.new(Camera.ViewportSize.X * 0.5, 0)
            elseif origin == "Center" then from = Vector2.new(Camera.ViewportSize.X * 0.5, Camera.ViewportSize.Y * 0.5)
            else from = Vector2.new(Camera.ViewportSize.X * 0.5, Camera.ViewportSize.Y) end
            d.tracer.From = from
            d.tracer.To   = Vector2.new(b.x + b.w * 0.5, b.y + b.h)
            d.tracer.Color = flag("TracerColorEsp", Color3.fromRGB(255, 220, 0))
            d.tracer.Visible = true
        else d.tracer.Visible = false end

        if flag("NameEsp", true) then
            d.name.Position = Vector2.new(b.x + b.w * 0.5, b.y - 18)
            d.name.Text     = p.DisplayName ~= "" and p.DisplayName or p.Name
            d.name.Color    = flag("InfoColor", Color3.fromRGB(255, 255, 255))
            d.name.Visible  = true
        else d.name.Visible = false end

        if flag("InfoEsp", true) then
            d.info.Position = Vector2.new(b.x + b.w * 0.5, b.y + b.h + 2)
            d.info.Text     = string.format("%dm", math.floor(dist))
            d.info.Color    = flag("InfoColor", Color3.fromRGB(255, 255, 255))
            d.info.Visible  = true
        else d.info.Visible = false end

        if flag("HpBar", true) then
            local hp   = math.clamp(hum.Health / math.max(hum.MaxHealth, 1), 0, 1)
            local x    = b.x - 6
            d.hpBarBg.From = Vector2.new(x, b.y);       d.hpBarBg.To = Vector2.new(x, b.y + b.h)
            d.hpBarBg.Color = Color3.fromRGB(20, 20, 20); d.hpBarBg.Visible = true
            d.hpBar.From = Vector2.new(x, b.y + b.h);   d.hpBar.To = Vector2.new(x, b.y + b.h - b.h * hp)
            d.hpBar.Color = Color3.fromRGB(math.floor(255 * (1 - hp)), math.floor(255 * hp), 40)
            d.hpBar.Visible = true
            if flag("HpText", false) then
                d.hpTxt.Position = Vector2.new(x - 8, b.y + b.h - 6)
                d.hpTxt.Text = tostring(math.floor(hum.Health))
                d.hpTxt.Color = Color3.fromRGB(255, 255, 255)
                d.hpTxt.Visible = true
            else d.hpTxt.Visible = false end
        else
            d.hpBar.Visible = false; d.hpBarBg.Visible = false; d.hpTxt.Visible = false
        end

        if flag("Skele", false) then
            paintSkele(d, char, flag("SkeleColor", Color3.fromRGB(200, 200, 200)))
        else for _, l in ipairs(d.skele) do l.Visible = false end end

        updateHighlight(p, char, flag("ChamEsp", false))
    end
end

-- ==========================================================================
-- CROSSHAIR + FOV + MOVEMENT + AMBIENT
-- ==========================================================================
local function crossTick()
    if not flag("Crosshair", false) then
        for _, l in ipairs(Cross) do l.Visible = false end
        CrossDot.Visible = false; return
    end
    local vp = Camera.ViewportSize
    local cx, cy = vp.X * 0.5, vp.Y * 0.5
    local sz = flag("CrossSize", 8)
    local gap = flag("CrossGap", 3)
    local col = flag("CrossColor", Color3.fromRGB(180, 152, 255))
    Cross[1].From = Vector2.new(cx - sz - gap, cy); Cross[1].To = Vector2.new(cx - gap, cy)
    Cross[2].From = Vector2.new(cx + gap, cy);      Cross[2].To = Vector2.new(cx + sz + gap, cy)
    Cross[3].From = Vector2.new(cx, cy - sz - gap); Cross[3].To = Vector2.new(cx, cy - gap)
    Cross[4].From = Vector2.new(cx, cy + gap);      Cross[4].To = Vector2.new(cx, cy + sz + gap)
    for _, l in ipairs(Cross) do l.Color = col; l.Visible = true end
    if flag("CrossDot", true) then
        CrossDot.Position = Vector2.new(cx, cy); CrossDot.Color = col; CrossDot.Visible = true
    else CrossDot.Visible = false end
end

local function fovTick()
    local mp = UserInputService:GetMouseLocation()
    if flag("Aimbot", false) and flag("FovVisible", true) then
        FovAim.Radius   = flag("FovRadius", 300)
        FovAim.Color    = flag("FovColor", Color3.fromRGB(180, 152, 255))
        FovAim.Position = mp; FovAim.Visible = true
    else FovAim.Visible = false end
    if flag("SilentAim", false) and flag("SilentFovVisible", true) then
        FovSilent.Radius   = flag("SilentFov", 300)
        FovSilent.Color    = flag("SilentFovColor", Color3.fromRGB(255, 60, 100))
        FovSilent.Position = mp; FovSilent.Visible = true
    else FovSilent.Visible = false end
end

local flyBv, flyGyro
local function stopFly()
    if flyBv then pcall(function() flyBv:Destroy() end); flyBv = nil end
    if flyGyro then pcall(function() flyGyro:Destroy() end); flyGyro = nil end
end
local function flyTick()
    local char = LP.Character; local root = char and char:FindFirstChild("HumanoidRootPart")
    if not root then stopFly(); return end
    if not flag("Fly", false) then stopFly(); return end
    if not flyBv or flyBv.Parent ~= root then
        stopFly()
        flyBv = Instance.new("BodyVelocity")
        flyBv.MaxForce = Vector3.new(math.huge, math.huge, math.huge)
        flyBv.Velocity = Vector3.zero
        flyBv.Parent = root
        flyGyro = Instance.new("BodyGyro")
        flyGyro.MaxTorque = Vector3.new(math.huge, math.huge, math.huge)
        flyGyro.P = 9e4
        flyGyro.Parent = root
    end
    local speed = flag("FlySpeed", 60)
    local look = Camera.CFrame.LookVector
    local right = Camera.CFrame.RightVector
    local dir = Vector3.zero
    if UserInputService:IsKeyDown(Enum.KeyCode.W) then dir += look end
    if UserInputService:IsKeyDown(Enum.KeyCode.S) then dir -= look end
    if UserInputService:IsKeyDown(Enum.KeyCode.A) then dir -= right end
    if UserInputService:IsKeyDown(Enum.KeyCode.D) then dir += right end
    if UserInputService:IsKeyDown(Enum.KeyCode.Space) then dir += Vector3.yAxis end
    if UserInputService:IsKeyDown(Enum.KeyCode.LeftControl) then dir -= Vector3.yAxis end
    flyBv.Velocity = (dir.Magnitude > 0 and dir.Unit or Vector3.zero) * speed
    flyGyro.CFrame = Camera.CFrame
end

-- Rivals writes hum.WalkSpeed and hum.JumpPower from its own movement
-- controller every step, so a once-per-Heartbeat write from us gets
-- clobbered as soon as the game runs. Fix: hook GetPropertyChangedSignal
-- on each humanoid we see; every time the game writes a value we don't
-- want, immediately re-apply ours. Combined with a periodic tick as
-- belt-and-suspenders in case a hook drops.
local function unbindHum(hum)
    local set = _humConns[hum]; if not set then return end
    for _, c in ipairs(set) do pcall(function() c:Disconnect() end) end
    _humConns[hum] = nil
end

local function bindHumanoid(hum)
    if not hum or _humConns[hum] then return end
    local list = {}
    _humConns[hum] = list

    local function enforceWalk()
        if flag("WalkSpeedOn", false) then
            local want = flag("WalkSpeed", 24)
            if hum.WalkSpeed ~= want then hum.WalkSpeed = want end
        end
    end
    local function enforceJump()
        if flag("JumpPowerOn", false) then
            local want = flag("JumpPower", 60)
            if not hum.UseJumpPower then hum.UseJumpPower = true end
            if hum.JumpPower ~= want then hum.JumpPower = want end
        end
    end

    table.insert(list, hum:GetPropertyChangedSignal("WalkSpeed"):Connect(enforceWalk))
    table.insert(list, hum:GetPropertyChangedSignal("JumpPower"):Connect(enforceJump))
    table.insert(list, hum:GetPropertyChangedSignal("UseJumpPower"):Connect(enforceJump))
    -- initial push
    enforceWalk(); enforceJump()

    -- release when humanoid dies / character despawns
    table.insert(list, hum.AncestryChanged:Connect(function(_, parent)
        if not parent then unbindHum(hum) end
    end))
end

local function bindCharacter(char)
    if not char then return end
    local hum = char:FindFirstChildOfClass("Humanoid") or char:WaitForChild("Humanoid", 3)
    if hum then bindHumanoid(hum) end
end

if LP.Character then bindCharacter(LP.Character) end
trackConn(LP.CharacterAdded:Connect(bindCharacter))

local function walkJumpTick()
    local char = LP.Character
    local hum  = char and char:FindFirstChildOfClass("Humanoid")
    if not hum then return end
    -- Ensure a hook exists on the current humanoid (covers first-run before
    -- CharacterAdded fires, or exec'd mid-game with an existing char).
    if not _humConns[hum] then bindHumanoid(hum) end
    if flag("WalkSpeedOn", false) then
        local want = flag("WalkSpeed", 24)
        if hum.WalkSpeed ~= want then hum.WalkSpeed = want end
    end
    if flag("JumpPowerOn", false) then
        if not hum.UseJumpPower then hum.UseJumpPower = true end
        local want = flag("JumpPower", 60)
        if hum.JumpPower ~= want then hum.JumpPower = want end
    end
end

trackConn(UserInputService.JumpRequest:Connect(function()
    if not flag("InfJump", false) then return end
    local char = LP.Character
    local hum  = char and char:FindFirstChildOfClass("Humanoid")
    if hum then hum:ChangeState(Enum.HumanoidStateType.Jumping) end
end))

local function noclipTick()
    if not flag("Noclip", false) then return end
    local char = LP.Character; if not char then return end
    for _, p in ipairs(char:GetDescendants()) do
        if p:IsA("BasePart") and p.CanCollide then p.CanCollide = false end
    end
end

local function fovCamTick()
    if flag("FovChanger", false) then
        pcall(function() Camera.FieldOfView = flag("CustomFov", 90) end)
    end
end

trackConn(LP.Idled:Connect(function()
    if not flag("AntiAfk", true) then return end
    local vu = game:GetService("VirtualUser")
    vu:CaptureController()
    vu:ClickButton2(Vector2.new())
end))

local function ensureAmbient(kind)
    if AmbientEmitter then pcall(function() AmbientEmitter:Destroy() end); AmbientEmitter = nil end
    if AmbientPart    then pcall(function() AmbientPart:Destroy() end);    AmbientPart = nil end
    if kind == "Off" then return end
    AmbientPart = Instance.new("Part")
    AmbientPart.Name        = "ByteAmbient"
    AmbientPart.Size        = Vector3.new(0.05, 0.05, 0.05)
    AmbientPart.Anchored    = true
    AmbientPart.CanCollide  = false
    AmbientPart.CanTouch    = false
    AmbientPart.Transparency = 1
    AmbientPart.CastShadow  = false
    AmbientPart.CFrame      = CFrame.new(Camera.CFrame.Position + Vector3.new(0, 55, 0))
    AmbientPart.Parent      = Workspace

    local pe = Instance.new("ParticleEmitter")
    pe.Name = "ByteAmbientEmitter"
    pe.Parent = AmbientPart
    pe.LightEmission = 0.2; pe.LightInfluence = 0.5
    pe.EmissionDirection = Enum.NormalId.Bottom
    pe.VelocityInheritance = 0

    if kind == "Snow" then
        pe.Texture = "rbxassetid://241685484"
        pe.Rate = 380
        pe.Lifetime = NumberRange.new(5, 9)
        pe.Speed = NumberRange.new(10, 22)
        pe.Rotation = NumberRange.new(0, 360)
        pe.RotSpeed = NumberRange.new(-30, 30)
        pe.Size = NumberSequence.new({
            NumberSequenceKeypoint.new(0, 0.14),
            NumberSequenceKeypoint.new(0.5, 0.22),
            NumberSequenceKeypoint.new(1, 0.06),
        })
        pe.Color = ColorSequence.new(Color3.fromRGB(230, 230, 245))
        pe.SpreadAngle = Vector2.new(180, 180)
    elseif kind == "Rain" then
        pe.Texture = "rbxassetid://131099116"
        pe.Rate = 900
        pe.Lifetime = NumberRange.new(1.2, 1.8)
        pe.Speed = NumberRange.new(90, 130)
        pe.Rotation = NumberRange.new(-2, 2)
        pe.Size = NumberSequence.new(0.06)
        pe.Color = ColorSequence.new(Color3.fromRGB(160, 200, 255))
        pe.Transparency = NumberSequence.new(0.55)
        pe.SpreadAngle = Vector2.new(2, 2)
    elseif kind == "Neon" then
        pe.Texture = "rbxassetid://241685484"
        pe.Rate = 200
        pe.Lifetime = NumberRange.new(6, 10)
        pe.Speed = NumberRange.new(3, 8)
        pe.Rotation = NumberRange.new(0, 360)
        pe.Size = NumberSequence.new(0.18)
        pe.Color = ColorSequence.new({
            ColorSequenceKeypoint.new(0.0, Color3.fromRGB(180, 60, 220)),
            ColorSequenceKeypoint.new(0.5, Color3.fromRGB(60, 190, 255)),
            ColorSequenceKeypoint.new(1.0, Color3.fromRGB(90, 255, 180)),
        })
        pe.SpreadAngle = Vector2.new(180, 180)
    end
    AmbientEmitter = pe
end

-- ==========================================================================
-- MAIN LOOPS
-- ==========================================================================
trackConn(RunService.RenderStepped:Connect(function(dt)
    if AmbientPart and AmbientPart.Parent then
        AmbientPart.CFrame = CFrame.new(Camera.CFrame.Position + Vector3.new(0, 55, 0))
    end

    silentTick()
    aimTick(dt)
    trigTick()
    rageTick()

    fovTick()
    crossTick()

    espTick()

    fovCamTick()
    flyTick()
    noclipTick()
end))

trackConn(RunService.Heartbeat:Connect(function()
    walkJumpTick()
end))

-- ==========================================================================
-- WINDOW + TABS + UI
-- ==========================================================================
Window = Bit:CreateWindow({
    Name   = "Byte",
    Sub    = "rivals — discord.gg/xbyte",
    Theme  = "Midnight",
    Size   = UDim2.fromOffset(880, 580),
    Toggle = Enum.KeyCode.RightShift,
    Save   = "Byte/Rivals",
    Blur   = true,
})

local Watermark = Window:AddWatermark({
    Title    = "Byte  ·  Rivals",
    ShowFPS  = true,
    ShowPing = true,
    ShowTime = true,
    Rows     = { { "Target", "none" }, { "State", "idle" } },
})

task.spawn(function()
    while task.wait(0.5) do
        if not Watermark then break end
        local target = (Lock.player and (Lock.player.DisplayName ~= "" and Lock.player.DisplayName or Lock.player.Name)) or "none"
        pcall(function() Watermark:SetRow("Target", target) end)
        local state = "idle"
        if flag("Ragebot", false)   then state = "rage"
        elseif flag("Trigger", false)  then state = "trigger"
        elseif flag("SilentAim", false) then state = "silent"
        elseif flag("Aimbot", false)   then state = "aim"
        elseif flag("Fly", false)     then state = "fly" end
        pcall(function() Watermark:SetRow("State", state) end)
    end
end)

-- ==========================================================================
-- TABS
-- ==========================================================================
local CombatTab   = Window:AddTab({ Name = "Combat",   Icon = "target", Description = "silent aim, aimbot, ragebot, triggerbot" })
local VisualsTab  = Window:AddTab({ Name = "Visuals",  Icon = "eye",    Description = "esp, chams, tracers, ambient, crosshair" })
local MovementTab = Window:AddTab({ Name = "Movement", Icon = "swords", Description = "fly, walk, jump, noclip, fov" })
local MiscTab     = Window:AddTab({ Name = "Misc",     Icon = "bell",   Description = "anti-afk, world overrides" })
local BindsTab    = Window:AddTab({ Name = "Keybinds", Icon = "gear",   Description = "all feature hotkeys in one panel" })
local SettingsTab = Window:AddTab({ Name = "Settings", Icon = "palette", Description = "theme, configs, unload" })

-- ==========================================================================
-- COMBAT
-- ==========================================================================
do
    local silSec = CombatTab:AddSection("Silent Aim", { Description = "cursor snap onto target on shot", Icon = "target" })
    silSec:AddToggle({ Name = "Enable Silent Aim", Default = false, Flag = "SilentAim" })
    silSec:AddKeybind({ Name = "Silent Aim key", Default = Enum.UserInputType.MouseButton1, Flag = "SilentKey" })
    silSec:AddDropdown({ Name = "Activation mode", Items = { "Hold", "Toggle", "Always" }, Default = "Hold", Flag = "SilentMode" })
    silSec:AddSlider({ Name = "FOV radius", Min = 20, Max = 900, Default = 300, Step = 5, Flag = "SilentFov" })
    silSec:AddToggle({ Name = "Show FOV circle", Default = true, Flag = "SilentFovVisible" })
    silSec:AddColorpicker({ Name = "FOV color", Default = Color3.fromRGB(255, 60, 100), Flag = "SilentFovColor" })
    silSec:AddDropdown({ Name = "Aim part", Items = { "Head", "Torso", "Random" }, Default = "Head", Flag = "SilentPart" })

    local aimSec = CombatTab:AddSection("Aimbot", { Description = "smooth aim assist", Icon = "target" })
    aimSec:AddToggle({ Name = "Enable Aimbot", Default = false, Flag = "Aimbot" })
    aimSec:AddKeybind({ Name = "Aim key", Default = Enum.UserInputType.MouseButton2, Flag = "AimKey" })
    aimSec:AddDropdown({ Name = "Activation mode", Items = { "Hold", "Toggle", "Always" }, Default = "Hold", Flag = "AimMode" })
    aimSec:AddDropdown({ Name = "Aim method", Items = { "Mouse Move", "Camera Lock" }, Default = "Mouse Move", Flag = "AimMethod" })
    aimSec:AddSlider({ Name = "FOV radius", Min = 20, Max = 900, Default = 300, Step = 5, Flag = "FovRadius" })
    aimSec:AddToggle({ Name = "Show FOV circle", Default = true, Flag = "FovVisible" })
    aimSec:AddColorpicker({ Name = "FOV color", Default = Color3.fromRGB(180, 152, 255), Flag = "FovColor" })
    aimSec:AddSlider({ Name = "Smoothing", Min = 0, Max = 0.99, Default = 0.6, Step = 0.01, Flag = "AimSmooth" })
    aimSec:AddSlider({ Name = "Shake (px)", Min = 0, Max = 5, Default = 0, Step = 0.1, Flag = "AimShake" })
    aimSec:AddSlider({ Name = "Prediction amount", Min = 0, Max = 1, Default = 0.12, Step = 0.01, Flag = "PredictAmt" })
    aimSec:AddDropdown({ Name = "Aim part", Items = { "Head", "Torso", "Random" }, Default = "Head", Flag = "AimPart" })
    aimSec:AddToggle({ Name = "Sticky lock (keep target while in FOV)", Default = true, Flag = "StickyAim" })
    aimSec:AddToggle({ Name = "Team check", Default = true, Flag = "TeamCheck" })
    aimSec:AddToggle({ Name = "Wall check (LOS raycast)", Default = true, Flag = "WallCheck" })

    local rageSec = CombatTab:AddSection("Ragebot", { Description = "auto-fire on lock", Icon = "zap" })
    rageSec:AddToggle({ Name = "Enable Ragebot", Default = false, Flag = "Ragebot" })
    rageSec:AddKeybind({ Name = "Ragebot key", Default = Enum.KeyCode.T, Flag = "RageKey" })
    rageSec:AddDropdown({ Name = "Activation mode", Items = { "Hold", "Toggle", "Always" }, Default = "Toggle", Flag = "RageMode" })
    rageSec:AddSlider({ Name = "Fire interval (s)", Min = 0.03, Max = 0.5, Default = 0.08, Step = 0.01, Flag = "RageRate" })

    local trigSec = CombatTab:AddSection("Triggerbot", { Description = "auto-fire when reticle on enemy", Icon = "zap" })
    trigSec:AddToggle({ Name = "Enable Triggerbot", Default = false, Flag = "Trigger" })
    trigSec:AddKeybind({ Name = "Trigger key", Default = Enum.KeyCode.LeftAlt, Flag = "TrigKey" })
    trigSec:AddDropdown({ Name = "Activation mode", Items = { "Hold", "Toggle", "Always" }, Default = "Hold", Flag = "TrigMode" })
    trigSec:AddSlider({ Name = "Fire interval (s)", Min = 0.03, Max = 0.5, Default = 0.05, Step = 0.01, Flag = "TrigRate" })
    trigSec:AddToggle({ Name = "Knife check (skip while holding knife)", Default = false, Flag = "TrigKnifeCheck" })
end

-- ==========================================================================
-- VISUALS
-- ==========================================================================
do
    local espSec = VisualsTab:AddSection("Player ESP", { Description = "boxes, tracers, name, hp, chams", Icon = "eye" })
    espSec:AddToggle({ Name = "Enable ESP", Default = false, Flag = "EspEnabled" })
    espSec:AddSlider({ Name = "Max distance (studs)", Min = 50, Max = 5000, Default = 500, Step = 25, Flag = "EspMaxDist" })
    espSec:AddToggle({ Name = "Box", Default = true, Flag = "BoxEsp" })
    espSec:AddDropdown({ Name = "Box style", Items = { "Corners", "Full" }, Default = "Corners", Flag = "BoxStyle" })
    espSec:AddColorpicker({ Name = "Box color", Default = Color3.fromRGB(0, 255, 100), Flag = "BoxColor" })
    espSec:AddSlider({ Name = "Box thickness", Min = 0.5, Max = 5, Default = 1.5, Step = 0.1, Flag = "BoxThick" })
    espSec:AddToggle({ Name = "Name", Default = true, Flag = "NameEsp" })
    espSec:AddToggle({ Name = "Distance", Default = true, Flag = "InfoEsp" })
    espSec:AddColorpicker({ Name = "Info color", Default = Color3.fromRGB(255, 255, 255), Flag = "InfoColor" })
    espSec:AddToggle({ Name = "HP bar", Default = true, Flag = "HpBar" })
    espSec:AddToggle({ Name = "HP text", Default = false, Flag = "HpText" })
    espSec:AddToggle({ Name = "Skeleton", Default = false, Flag = "Skele" })
    espSec:AddColorpicker({ Name = "Skeleton color", Default = Color3.fromRGB(200, 200, 200), Flag = "SkeleColor" })
    espSec:AddToggle({ Name = "Tracers", Default = false, Flag = "Tracers" })
    espSec:AddDropdown({ Name = "Tracer origin", Items = { "Top", "Center", "Bottom" }, Default = "Bottom", Flag = "TracerOrigin" })
    espSec:AddColorpicker({ Name = "Tracer color", Default = Color3.fromRGB(255, 220, 0), Flag = "TracerColorEsp" })

    local chamSec = VisualsTab:AddSection("Chams", { Description = "always-visible player highlight", Icon = "eye" })
    chamSec:AddToggle({ Name = "Enable Chams", Default = false, Flag = "ChamEsp" })
    chamSec:AddColorpicker({ Name = "Fill", Default = Color3.fromRGB(160, 40, 220), Flag = "ChamFill" })
    chamSec:AddColorpicker({ Name = "Outline", Default = Color3.fromRGB(255, 255, 255), Flag = "ChamOutline" })
    chamSec:AddSlider({ Name = "Fill alpha", Min = 0, Max = 1, Default = 0.5, Step = 0.01, Flag = "ChamFillAlpha" })

    local xhSec = VisualsTab:AddSection("Crosshair", { Description = "static center crosshair", Icon = "target" })
    xhSec:AddToggle({ Name = "Enable Crosshair", Default = false, Flag = "Crosshair" })
    xhSec:AddSlider({ Name = "Size", Min = 2, Max = 40, Default = 8, Step = 1, Flag = "CrossSize" })
    xhSec:AddSlider({ Name = "Gap", Min = 0, Max = 20, Default = 3, Step = 1, Flag = "CrossGap" })
    xhSec:AddColorpicker({ Name = "Color", Default = Color3.fromRGB(180, 152, 255), Flag = "CrossColor" })
    xhSec:AddToggle({ Name = "Center dot", Default = true, Flag = "CrossDot" })

    local ambSec = VisualsTab:AddSection("Ambient", { Description = "snow / rain / neon particle overlay", Icon = "star" })
    local ambDd = ambSec:AddDropdown({
        Name = "Ambient", Items = { "Off", "Snow", "Rain", "Neon" }, Default = "Off",
        Flag = "Ambient",
        Callback = function(v) ensureAmbient(v) end,
    })
end

-- ==========================================================================
-- MOVEMENT
-- ==========================================================================
do
    local moveSec = MovementTab:AddSection("Movement", { Description = "walk / jump / infinite jump / noclip", Icon = "swords" })
    moveSec:AddToggle({ Name = "Walk speed", Default = false, Flag = "WalkSpeedOn" })
    moveSec:AddSlider({ Name = "Walk speed value", Min = 8, Max = 200, Default = 24, Step = 1, Flag = "WalkSpeed" })
    moveSec:AddToggle({ Name = "Jump power", Default = false, Flag = "JumpPowerOn" })
    moveSec:AddSlider({ Name = "Jump power value", Min = 50, Max = 500, Default = 60, Step = 5, Flag = "JumpPower" })
    moveSec:AddToggle({ Name = "Infinite jump", Default = false, Flag = "InfJump" })
    moveSec:AddToggle({ Name = "Noclip", Default = false, Flag = "Noclip" })

    local flySec = MovementTab:AddSection("Fly", { Description = "cframe fly with WASD / Space / Ctrl", Icon = "eye" })
    flySec:AddToggle({ Name = "Enable Fly", Default = false, Flag = "Fly" })
    flySec:AddSlider({ Name = "Fly speed", Min = 5, Max = 400, Default = 60, Step = 5, Flag = "FlySpeed" })

    local camSec = MovementTab:AddSection("Camera / FOV", { Description = "field of view override", Icon = "eye" })
    camSec:AddToggle({ Name = "FOV changer", Default = false, Flag = "FovChanger" })
    camSec:AddSlider({ Name = "Custom FOV", Min = 30, Max = 140, Default = 90, Step = 1, Flag = "CustomFov" })
end

-- ==========================================================================
-- MISC
-- ==========================================================================
do
    local sec = MiscTab:AddSection("Anti-AFK / Utility", { Description = "stay in the server, ambient tweaks", Icon = "bell" })
    sec:AddToggle({ Name = "Anti-AFK", Default = true, Flag = "AntiAfk" })
    sec:AddButton({ Name = "Rejoin server", ButtonText = "Rejoin", Callback = function()
        local ts = game:GetService("TeleportService")
        pcall(function() ts:Teleport(game.PlaceId, LP) end)
    end })
    sec:AddButton({ Name = "Server hop", ButtonText = "Hop", Callback = function()
        Window:Notify({ Title = "Byte", Text = "Server hop requested.", Kind = "info" })
        local ts = game:GetService("TeleportService")
        pcall(function() ts:Teleport(game.PlaceId, LP) end)
    end })
end

-- ==========================================================================
-- KEYBINDS PANEL (mirror of every hotkey in the script — one place to change all)
-- ==========================================================================
do
    local kbSec = BindsTab:AddSection("Panel", { Description = "every feature's key + mode in one place", Icon = "gear" })
    kbSec:AddKeybind({ Name = "UI toggle", Default = Enum.KeyCode.RightShift,
        Callback = function(k) pcall(function() Window:SetToggleKey(k) end) end })

    kbSec:AddKeybind({ Name = "Silent Aim",  Default = Enum.UserInputType.MouseButton1, Flag = "SilentKey" })
    kbSec:AddDropdown({ Name = "Silent mode", Items = { "Hold", "Toggle", "Always" }, Default = "Hold", Flag = "SilentMode" })

    kbSec:AddKeybind({ Name = "Aimbot",  Default = Enum.UserInputType.MouseButton2, Flag = "AimKey" })
    kbSec:AddDropdown({ Name = "Aim mode", Items = { "Hold", "Toggle", "Always" }, Default = "Hold", Flag = "AimMode" })

    kbSec:AddKeybind({ Name = "Ragebot", Default = Enum.KeyCode.T, Flag = "RageKey" })
    kbSec:AddDropdown({ Name = "Rage mode", Items = { "Hold", "Toggle", "Always" }, Default = "Toggle", Flag = "RageMode" })

    kbSec:AddKeybind({ Name = "Triggerbot", Default = Enum.KeyCode.LeftAlt, Flag = "TrigKey" })
    kbSec:AddDropdown({ Name = "Trigger mode", Items = { "Hold", "Toggle", "Always" }, Default = "Hold", Flag = "TrigMode" })
end

-- ==========================================================================
-- SETTINGS
-- ==========================================================================
do
    local sec = SettingsTab:AddSection("Window", { Description = "UI + theme + unload", Icon = "eye" })
    sec:AddKeybind({ Name = "UI toggle", Default = Enum.KeyCode.RightShift,
        Callback = function(k) pcall(function() Window:SetToggleKey(k) end) end })
    sec:AddButton({ Name = "Unload Byte", ButtonText = "Unload", Callback = function() getgenv().ByteRivalsUnload() end })

    local names = {}
    for n in pairs(Bit.Themes) do table.insert(names, n) end
    table.sort(names)
    local th = SettingsTab:AddSection("Theme", { Description = "every key is live", Icon = "palette" })
    th:AddDropdown({
        Name = "Preset", Items = names, Default = "Midnight",
        Callback = function(v) pcall(function() Window:SetTheme(v) end) end,
    })
    th:AddColorpicker({
        Name = "Accent",
        Default = Window.Theme and Window.Theme.Accent or Color3.fromRGB(180, 152, 255),
        Callback = function(c)
            if Window.Theme then Window.Theme.Accent = c end
            pcall(function() Window:SetTheme(Window.Theme.Name) end)
        end,
    })

    local cfg = SettingsTab:AddSection("Configs", { Description = "save/load per game", Icon = "save" })
    local function list()
        local ok, l = pcall(function() return Window:ListConfigs() end)
        if not ok or type(l) ~= "table" or #l == 0 then return { "default" } end
        return l
    end
    local dd = cfg:AddDropdown({ Name = "Config", Items = list(), Default = list()[1] })
    cfg:AddButton({ Name = "Save",   ButtonText = "Save",   Callback = function()
        local n = dd and dd:Get() or "default"
        pcall(function() Window:SaveConfig(n) end)
        Window:Notify({ Title = "Byte", Text = "Saved '" .. n .. "'.", Kind = "success" })
    end })
    cfg:AddButton({ Name = "Load",   ButtonText = "Load",   Callback = function()
        local n = dd and dd:Get() or "default"
        pcall(function() Window:LoadConfig(n) end)
        Window:Notify({ Title = "Byte", Text = "Loaded '" .. n .. "'.", Kind = "info" })
    end })
    cfg:AddButton({ Name = "Delete", ButtonText = "Delete", Callback = function()
        local n = dd and dd:Get() or "default"
        pcall(function() Window:DeleteConfig(n) end)
        Window:Notify({ Title = "Byte", Text = "Deleted '" .. n .. "'.", Kind = "warning" })
    end })
end

-- ==========================================================================
-- READY
-- ==========================================================================
Window:Notify({
    Title = "Byte  ·  Rivals",
    Text  = "loaded — press RightShift to toggle UI",
    Kind  = "success",
})

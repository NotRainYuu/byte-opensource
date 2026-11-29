--[[
================================================================================
    HYPERSHOT SUITE — single-file loader (Bit UI edition)
    target : Hypershot (universe 5995470825), Frosted Studio, client build 686
    ui     : powered by the Bit UI library (bundled inline below — Bit v2.0.0)
    exec   : any executor with hookmetamethod, getnamecallmethod, checkcaller
             Drawing.new preferred for boxes/tracers; Highlight fallback used
             getconnections / getgc are used opportunistically with pcall
================================================================================
--]]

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
-- HYPERSHOT SUITE — target: Hypershot (universe 5995470825), client build 686
--   scope   : recon + esp + silent aim + camera aim + trigger + weapon mods
--             + movement + anti-effects + NetworkModule2 / Aishiteru intercept
--             + ability spam + bot-filter probe + Bit UI + keybinds
--   ui      : powered by the Bit UI library (bundled inline above)
--   exec    : any executor with hookmetamethod, getnamecallmethod, checkcaller
--             Drawing.new preferred for boxes/tracers; Highlight fallback used
--             getconnections / getgc are used opportunistically with pcall
-- ==========================================================================

-------------------------------------------------------------------------------
-- 0. env sanity + shims
-------------------------------------------------------------------------------

local ok_exec = (typeof(hookmetamethod) == "function")
                and (typeof(getnamecallmethod) == "function")
                and (typeof(checkcaller) == "function")
if not ok_exec then
    warn("[Hypershot] executor missing hookmetamethod/getnamecallmethod/checkcaller. loading in reduced mode.")
end

local function safecall(f, ...)
    local ok, r = pcall(f, ...)
    if not ok then return nil, r end
    return r
end

local hookmm      = hookmetamethod    or function(_,_,f) return f end
local ncmethod    = getnamecallmethod or function() return "" end
local isours      = checkcaller       or function() return false end
local hookfn      = hookfunction      or (syn and syn.hook) or function(a,_) return a end
local newcclosure = newcclosure       or function(f) return f end
local getconns    = getconnections    or function() return {} end
local firesignal  = firesignal        or function() end
local Drawing_new = (Drawing and Drawing.new) or nil
local getgc       = getgc             or function() return {} end
local getupvals   = getupvalues       or debug.getupvalues or function() return {} end
local getinfo     = debug.getinfo     or function() return {} end

-------------------------------------------------------------------------------
-- 1. services + locals
-------------------------------------------------------------------------------

local Players         = game:GetService("Players")
local RunService      = game:GetService("RunService")
local UIS             = game:GetService("UserInputService")
local Workspace       = game:GetService("Workspace")
local Lighting        = game:GetService("Lighting")
local ReplicatedStore = game:GetService("ReplicatedStorage")
local StarterGui      = game:GetService("StarterGui")
local TweenService    = game:GetService("TweenService")
local HttpService     = game:GetService("HttpService")
local CoreGui         = game:GetService("CoreGui")

local LP     = Players.LocalPlayer
local Cam    = Workspace.CurrentCamera
local Mouse  = LP:GetMouse()

-------------------------------------------------------------------------------
-- 2. config
-------------------------------------------------------------------------------

local CONFIG = {
    aim = {
        enabled          = true,
        mode             = "silent",   -- "silent" | "camera" | "off"
        holdKey          = Enum.UserInputType.MouseButton2,
        fov              = 90,
        smoothing        = 0.30,
        targetPart       = "Head",
        visibleCheck     = true,
        wallShots        = false,
        prediction       = 0.14,
        ignoreDead       = true,
        ignoreTeammates  = true,
        ignoreBots       = false,
        maxDistance      = 1200,
        drawFov          = true,
    },
    trigger = {
        enabled     = false,
        holdKey     = Enum.KeyCode.LeftAlt,
        delay       = 0.02,
        require_ads = false,
    },
    esp = {
        enabled     = true,
        highlight   = true,
        box         = true,
        tracer      = true,
        tracerFrom  = "bottom",       -- "bottom" | "center" | "mouse"
        name        = true,
        distance    = true,
        health      = true,
        headDot     = true,
        chams       = true,
        teamCheck   = true,
        colorEnemy  = Color3.fromRGB(255, 70, 70),
        colorAlly   = Color3.fromRGB(80, 255, 130),
        colorBot    = Color3.fromRGB(255, 190, 60),
        colorVis    = Color3.fromRGB(255, 255, 255),
        maxDistance = 4000,
        textSize    = 13,
    },
    weapon = {
        noRecoil        = true,
        noSpread        = true,
        noSway          = true,
        rapidFire       = false,
        rapidDelay      = 0.05,
        infiniteAmmo    = true,
        instantReload   = true,
        autoFire        = false,
        bulletTrails    = false,
    },
    move = {
        speed          = false, speedValue   = 32,
        jump           = false, jumpValue    = 120,
        infiniteJump   = false,
        fly            = false, flyValue     = 90,
        noclip         = false,
        antiSlow       = true,
    },
    misc = {
        antiRagdoll        = true,
        antiDeathCam       = true,
        antiScreenShake    = true,
        instantRespawn     = true,
        renameToBot        = false,
        fullbright         = false,
        crosshairDot       = true,
        hitmarker          = true,
        killSound          = false,
        removeFog          = false,
        removeGrass        = false,
    },
    recon = {
        logRemotes     = false,
        dumpOnLoad     = true,
        dumpNetwork2   = true,
        watchAishiteru = true,
        maxLog         = 400,
    },
    ui = {
        toggleKey = Enum.KeyCode.RightShift,
    },
}

-------------------------------------------------------------------------------
-- 3. state
-------------------------------------------------------------------------------

local S = {
    aiming        = false,
    triggering    = false,
    currentTarget = nil,
    lastFire      = 0,
    fireRemote    = nil,          -- discovered fire RemoteEvent
    fireArgShape  = nil,          -- discovered arg tuple shape
    remoteLog     = {},
    esp           = {},           -- [player] = {highlight, drawings...}
    connections   = {},
    flyBody       = nil,
    flyBg         = nil,
    fovCircle     = nil,
    hlCache       = {},
    localBackup   = {},
    net2          = nil,          -- ref to NetworkModule2
    aishiteru     = nil,          -- ref to Aishiteru event
}

local function track(name, con)
    S.connections[name] = con
    return con
end

local function untrack(name)
    local c = S.connections[name]
    if c then pcall(function() c:Disconnect() end) end
    S.connections[name] = nil
end

-------------------------------------------------------------------------------
-- 4. helpers
-------------------------------------------------------------------------------

local function char()       return LP.Character or LP.CharacterAdded:Wait() end
local function hum(c)       c = c or char(); return c and c:FindFirstChildOfClass("Humanoid") end
local function root(c)      c = c or char(); return c and c:FindFirstChild("HumanoidRootPart") end
local function head(c)      c = c or char(); return c and c:FindFirstChild("Head") end
local function alive(c)     local h = hum(c); return h and h.Health > 0 end

local function worldToViewport(pos)
    local v, on = Cam:WorldToViewportPoint(pos)
    return Vector2.new(v.X, v.Y), on and v.Z > 0, v.Z
end

local function isBotName(name)
    return type(name) == "string" and name:sub(-5) == "__Bot"
end

local function playerFromChar(chr)
    for _, p in ipairs(Players:GetPlayers()) do
        if p.Character == chr then return p end
    end
    return nil
end

local function sameTeam(p)
    if not CONFIG.esp.teamCheck then return false end
    if not p or not LP.Team or not p.Team then return false end
    return p.Team == LP.Team and not p.Neutral
end

local function isEnemyChar(chr, meta)
    if not chr or chr == char() then return false end
    local h = hum(chr); if not h then return false end
    if CONFIG.aim.ignoreDead and h.Health <= 0 then return false end
    local p = playerFromChar(chr)
    if p then
        if CONFIG.aim.ignoreTeammates and sameTeam(p) then return false end
        return true
    end
    -- unowned character = bot in Hypershot
    if CONFIG.aim.ignoreBots then return false end
    if meta then meta.bot = true end
    return true
end

local function lineOfSight(fromPart, toPart)
    if not fromPart or not toPart then return false end
    local ray = RaycastParams.new()
    ray.FilterType = Enum.RaycastFilterType.Exclude
    ray.FilterDescendantsInstances = { char() }
    ray.IgnoreWater = true
    local dir = (toPart.Position - fromPart.Position)
    local r = Workspace:Raycast(fromPart.Position, dir, ray)
    if not r then return true end
    return r.Instance and r.Instance:IsDescendantOf(toPart.Parent)
end

local function predict(target)
    if not target then return Vector3.new() end
    local vel = target.AssemblyLinearVelocity or target.Velocity or Vector3.new()
    return vel * CONFIG.aim.prediction
end

-------------------------------------------------------------------------------
-- 5. target selection
-------------------------------------------------------------------------------

local function iterCandidates()
    local list = {}
    for _, model in ipairs(Workspace:GetDescendants()) do
        if model:IsA("Model") and model:FindFirstChildOfClass("Humanoid")
           and model ~= char() then
            list[#list + 1] = model
        end
    end
    return list
end

local function pickTarget()
    local myRoot = root(); if not myRoot then return nil end
    local mp = UIS:GetMouseLocation()
    local best, bestScore = nil, math.huge
    for _, chr in ipairs(iterCandidates()) do
        local meta = {}
        if isEnemyChar(chr, meta) then
            local part = chr:FindFirstChild(CONFIG.aim.targetPart)
                      or chr:FindFirstChild("Head")
                      or chr:FindFirstChild("HumanoidRootPart")
            if part then
                local pos = part.Position + predict(part)
                local sp, on, depth = worldToViewport(pos)
                if on and depth < CONFIG.aim.maxDistance then
                    local d = (sp - mp).Magnitude
                    if d <= CONFIG.aim.fov then
                        if not CONFIG.aim.visibleCheck
                           or lineOfSight(head(), part)
                           or CONFIG.aim.wallShots then
                            if d < bestScore then
                                bestScore = d
                                best = { chr = chr, part = part, pos = pos, meta = meta }
                            end
                        end
                    end
                end
            end
        end
    end
    return best
end

-------------------------------------------------------------------------------
-- 6. recon — namecall hook, remote log, remote dumper
-------------------------------------------------------------------------------

local oldNamecall
local function installNamecall()
    if not ok_exec then return end
    oldNamecall = hookmm(game, "__namecall", newcclosure(function(self, ...)
        local method = ncmethod()
        local args = { ... }

        if not isours() and (method == "FireServer" or method == "InvokeServer") then
            -- log
            if CONFIG.recon.logRemotes then
                if #S.remoteLog < CONFIG.recon.maxLog then
                    S.remoteLog[#S.remoteLog + 1] = {
                        os.clock(), self:GetFullName(), method, args
                    }
                end
            end

            -- fire remote fingerprint capture
            local name = self.Name:lower()
            if name:find("fire") or name:find("shoot") or name:find("bullet") or name:find("hit") then
                S.fireRemote = self
                S.fireArgShape = args
                S.lastFire = os.clock()
            end

            -- Aishiteru watcher
            if CONFIG.recon.watchAishiteru
               and (self.Name == "Aishiteru" or self.Parent and self.Parent.Name == "Aishiteru") then
                print("[Hypershot][Aishiteru]", method, HttpService:JSONEncode(args))
            end

            -- silent aim rewrite on fire path
            if CONFIG.aim.enabled and CONFIG.aim.mode == "silent"
               and S.aiming and (name:find("fire") or name:find("shoot") or name:find("bullet")) then
                local tgt = pickTarget()
                if tgt then
                    S.currentTarget = tgt
                    for i, v in ipairs(args) do
                        if typeof(v) == "Instance" and v:IsA("BasePart") then
                            args[i] = tgt.part
                        elseif typeof(v) == "Vector3" then
                            args[i] = tgt.pos
                        elseif typeof(v) == "CFrame" then
                            local origin = args[i].Position
                            args[i] = CFrame.new(origin, tgt.pos)
                        elseif type(v) == "table" then
                            if v.HitPart or v.hitPart then
                                v.HitPart = tgt.part; v.hitPart = tgt.part
                            end
                            if v.HitPosition or v.hitPos or v.HitPos then
                                v.HitPosition = tgt.pos; v.hitPos = tgt.pos; v.HitPos = tgt.pos
                            end
                            if v.Target or v.target then
                                v.Target = tgt.chr; v.target = tgt.chr
                            end
                            if v.Humanoid then v.Humanoid = hum(tgt.chr) end
                        end
                    end
                    return oldNamecall(self, unpack(args))
                end
            end
        end

        return oldNamecall(self, ...)
    end))
end

local function dumpRemotes()
    print("[Hypershot] remote dump start")
    local found = 0
    for _, d in ipairs(game:GetDescendants()) do
        if d:IsA("RemoteEvent") or d:IsA("RemoteFunction")
           or d:IsA("UnreliableRemoteEvent") then
            print(("  [%s] %s"):format(d.ClassName, d:GetFullName()))
            found = found + 1
        end
    end
    print("[Hypershot] remote dump end ("..found.." total)")
end

local function grabNetwork2()
    local mods = ReplicatedStore:FindFirstChild("Modules")
    if not mods then return end
    local net2 = mods:FindFirstChild("NetworkModule2")
    if not net2 then return end
    S.net2 = net2
    if CONFIG.recon.dumpNetwork2 then
        local ok, src = pcall(function()
            return (decompile or function() return "no decompile" end)(net2)
        end)
        if ok and type(src) == "string" then
            print("[Hypershot] NetworkModule2 head:\n"..src:sub(1, 2000))
        else
            print("[Hypershot] NetworkModule2 present, no decompile.")
        end
    end
end

local function grabAishiteru()
    local a = ReplicatedStore:FindFirstChild("Aishiteru")
    if a then
        S.aishiteru = a
        print("[Hypershot] Aishiteru:", a.ClassName, a:GetFullName())
    end
end

-------------------------------------------------------------------------------
-- 7. ESP
-------------------------------------------------------------------------------

local function mkDrawing(kind, props)
    if not Drawing_new then return nil end
    local ok, d = pcall(Drawing_new, kind)
    if not ok then return nil end
    for k, v in pairs(props) do d[k] = v end
    return d
end

local function newEspEntry(p_or_chr)
    local isPlayer = typeof(p_or_chr) == "Instance" and p_or_chr:IsA("Player")
    local e = {
        target   = p_or_chr,
        isPlayer = isPlayer,
        highlight = nil,
        headDot = mkDrawing("Circle", { Radius = 3, Filled = true, Thickness = 1, Visible = false, Color = Color3.new(1,1,1) }),
        box      = mkDrawing("Square", { Thickness = 1, Filled = false, Visible = false, Color = Color3.new(1,1,1) }),
        boxOut   = mkDrawing("Square", { Thickness = 3, Filled = false, Visible = false, Color = Color3.new(0,0,0), Transparency = 0.5 }),
        tracer   = mkDrawing("Line", { Thickness = 1, Visible = false, Color = Color3.new(1,1,1) }),
        name     = mkDrawing("Text", { Size = CONFIG.esp.textSize, Center = true, Outline = true, Visible = false, Color = Color3.new(1,1,1) }),
        dist     = mkDrawing("Text", { Size = CONFIG.esp.textSize, Center = true, Outline = true, Visible = false, Color = Color3.new(1,1,1) }),
        hpBar    = mkDrawing("Square", { Thickness = 1, Filled = true, Visible = false, Color = Color3.fromRGB(80,255,80) }),
        hpBg     = mkDrawing("Square", { Thickness = 1, Filled = true, Visible = false, Color = Color3.fromRGB(20,20,20) }),
    }
    return e
end

local function killEspEntry(e)
    if not e then return end
    for k, v in pairs(e) do
        if typeof(v) == "table" and rawget(v, "Remove") then
            pcall(function() v:Remove() end)
        end
        if k == "highlight" and v then pcall(function() v:Destroy() end) end
    end
end

local function getEspTargets()
    local out = {}
    for _, p in ipairs(Players:GetPlayers()) do
        if p ~= LP then out[#out+1] = p end
    end
    for _, m in ipairs(Workspace:GetDescendants()) do
        if m:IsA("Model") and m:FindFirstChildOfClass("Humanoid") and m ~= char()
           and not playerFromChar(m) then
            out[#out+1] = m
        end
    end
    return out
end

local function classify(tgt)
    if typeof(tgt) == "Instance" and tgt:IsA("Player") then
        if sameTeam(tgt) then return "ally", CONFIG.esp.colorAlly end
        return "enemy", CONFIG.esp.colorEnemy
    end
    return "bot", CONFIG.esp.colorBot
end

local function ensureHighlight(chr, color)
    if not chr then return end
    local hl = chr:FindFirstChild("__hs_hl")
    if not hl then
        hl = Instance.new("Highlight")
        hl.Name = "__hs_hl"
        hl.FillTransparency = 0.55
        hl.OutlineTransparency = 0
        hl.DepthMode = Enum.HighlightDepthMode.AlwaysOnTop
        hl.Adornee = chr
        hl.Parent = chr
    end
    hl.FillColor = color
    hl.OutlineColor = color
    return hl
end

local function espRender()
    local mp = UIS:GetMouseLocation()
    local myHead = head()

    local seen = {}
    for _, tgt in ipairs(getEspTargets()) do
        seen[tgt] = true
        if not S.esp[tgt] then S.esp[tgt] = newEspEntry(tgt) end
        local e = S.esp[tgt]
        local chr = e.isPlayer and tgt.Character or tgt
        local h = chr and chr:FindFirstChildOfClass("Humanoid")
        local hd = chr and chr:FindFirstChild("Head")
        local rt = chr and chr:FindFirstChild("HumanoidRootPart")
        if not (chr and h and hd and rt and h.Health > 0) then
            if e.highlight then pcall(function() e.highlight:Destroy() end) e.highlight = nil end
            for _, k in ipairs({"headDot","box","boxOut","tracer","name","dist","hpBar","hpBg"}) do
                if e[k] then e[k].Visible = false end
            end
        else
            local kind, color = classify(tgt)
            local topPos, onTop = worldToViewport(hd.Position + Vector3.new(0, 0.7, 0))
            local botPos, onBot = worldToViewport((rt.Position - Vector3.new(0, 3, 0)))
            local centerPos, onC, depth = worldToViewport(rt.Position)
            local visible = onC and depth < CONFIG.esp.maxDistance
            local vis = myHead and lineOfSight(myHead, hd)
            local drawColor = vis and color or Color3.fromRGB(math.floor(color.R*180), math.floor(color.G*180), math.floor(color.B*180))

            if CONFIG.esp.enabled and CONFIG.esp.highlight then
                e.highlight = ensureHighlight(chr, color)
            elseif e.highlight then
                pcall(function() e.highlight:Destroy() end); e.highlight = nil
            end

            if CONFIG.esp.enabled and visible then
                local height = math.abs(topPos.Y - botPos.Y)
                local width  = height * 0.55

                if e.box and CONFIG.esp.box then
                    e.box.Visible = true; e.box.Color = drawColor
                    e.box.Size = Vector2.new(width, height)
                    e.box.Position = Vector2.new(centerPos.X - width/2, topPos.Y)
                    if e.boxOut then
                        e.boxOut.Visible = true
                        e.boxOut.Size = e.box.Size
                        e.boxOut.Position = e.box.Position
                    end
                end
                if e.tracer and CONFIG.esp.tracer then
                    e.tracer.Visible = true; e.tracer.Color = drawColor
                    local origin
                    if CONFIG.esp.tracerFrom == "bottom" then
                        origin = Vector2.new(Cam.ViewportSize.X/2, Cam.ViewportSize.Y)
                    elseif CONFIG.esp.tracerFrom == "mouse" then
                        origin = mp
                    else
                        origin = Vector2.new(Cam.ViewportSize.X/2, Cam.ViewportSize.Y/2)
                    end
                    e.tracer.From = origin
                    e.tracer.To   = Vector2.new(centerPos.X, botPos.Y)
                end
                if e.name and CONFIG.esp.name then
                    e.name.Visible = true; e.name.Color = drawColor
                    e.name.Position = Vector2.new(centerPos.X, topPos.Y - 16)
                    local nm = e.isPlayer and tgt.Name or tgt.Name
                    if isBotName(nm) then nm = "["..nm.."]" end
                    e.name.Text = nm
                end
                if e.dist and CONFIG.esp.distance then
                    local myRt = root()
                    local d = myRt and (rt.Position - myRt.Position).Magnitude or 0
                    e.dist.Visible = true; e.dist.Color = drawColor
                    e.dist.Position = Vector2.new(centerPos.X, botPos.Y + 2)
                    e.dist.Text = ("%dm"):format(math.floor(d))
                end
                if e.headDot and CONFIG.esp.headDot then
                    local hpos = worldToViewport(hd.Position)
                    e.headDot.Visible = true; e.headDot.Color = drawColor
                    e.headDot.Position = hpos
                end
                if e.hpBar and CONFIG.esp.health and h.MaxHealth > 0 then
                    local barH = height
                    local pct = math.clamp(h.Health / h.MaxHealth, 0, 1)
                    e.hpBg.Visible = true
                    e.hpBg.Size = Vector2.new(3, barH)
                    e.hpBg.Position = Vector2.new(centerPos.X - width/2 - 6, topPos.Y)
                    e.hpBar.Visible = true
                    e.hpBar.Size = Vector2.new(3, barH * pct)
                    e.hpBar.Position = Vector2.new(centerPos.X - width/2 - 6, topPos.Y + barH*(1-pct))
                    local g = math.floor(255 * pct); local r = 255 - g
                    e.hpBar.Color = Color3.fromRGB(r, g, 60)
                end
            else
                for _, k in ipairs({"headDot","box","boxOut","tracer","name","dist","hpBar","hpBg"}) do
                    if e[k] then e[k].Visible = false end
                end
            end
        end
    end
    for tgt, e in pairs(S.esp) do
        if not seen[tgt] then killEspEntry(e); S.esp[tgt] = nil end
    end
end

-------------------------------------------------------------------------------
-- 8. FOV circle
-------------------------------------------------------------------------------

local function ensureFovCircle()
    if not Drawing_new then return end
    if not S.fovCircle then
        S.fovCircle = mkDrawing("Circle", {
            Thickness = 1, NumSides = 60, Filled = false,
            Color = Color3.fromRGB(255, 255, 255),
        })
    end
    if S.fovCircle then
        S.fovCircle.Visible = CONFIG.aim.enabled and CONFIG.aim.drawFov
        S.fovCircle.Radius  = CONFIG.aim.fov
        S.fovCircle.Position = UIS:GetMouseLocation()
    end
end

-------------------------------------------------------------------------------
-- 9. camera aim + trigger
-------------------------------------------------------------------------------

local function cameraAimStep(dt)
    if not (CONFIG.aim.enabled and CONFIG.aim.mode == "camera" and S.aiming) then return end
    local tgt = pickTarget(); if not tgt then return end
    S.currentTarget = tgt
    local look = CFrame.new(Cam.CFrame.Position, tgt.pos)
    Cam.CFrame = Cam.CFrame:Lerp(look, math.clamp(1 - CONFIG.aim.smoothing, 0.05, 1))
end

local triggerBusy = false
local function triggerStep()
    if not (CONFIG.trigger.enabled and S.triggering) then return end
    if triggerBusy then return end
    local tgt = pickTarget(); if not tgt then return end
    if not lineOfSight(head(), tgt.part) then return end
    triggerBusy = true
    task.delay(CONFIG.trigger.delay, function()
        pcall(function() Mouse:Click() end)
        pcall(function() mouse1press(); mouse1release() end)
        triggerBusy = false
    end)
end

-------------------------------------------------------------------------------
-- 10. weapon mods — no recoil / no spread / rapid / infinite ammo
-------------------------------------------------------------------------------

local function stripCamShake()
    if not CONFIG.weapon.noRecoil then return end
    for _, gc in ipairs(getgc(true)) do
        if type(gc) == "function" then
            local info = getinfo(gc)
            if info and info.name and (info.name == "Shake" or info.name == "shake"
               or info.name == "ApplyRecoil" or info.name == "AddRecoil") then
                pcall(hookfn, gc, function() end)
            end
        end
    end
end

local function findWeaponModule()
    local c = char(); if not c then return end
    local tool = c:FindFirstChildOfClass("Tool") or LP:FindFirstChild("Backpack") and LP.Backpack:FindFirstChildOfClass("Tool")
    return tool
end

local function tweakWeaponConfig()
    local tool = findWeaponModule(); if not tool then return end
    for _, v in ipairs(tool:GetDescendants()) do
        if v:IsA("NumberValue") or v:IsA("IntValue") then
            local n = v.Name:lower()
            if CONFIG.weapon.noSpread and (n:find("spread") or n:find("recoil")) then
                if not S.localBackup[v] then S.localBackup[v] = v.Value end
                v.Value = 0
            end
            if CONFIG.weapon.noSway and n:find("sway") then
                if not S.localBackup[v] then S.localBackup[v] = v.Value end
                v.Value = 0
            end
            if CONFIG.weapon.instantReload and (n:find("reload") and n:find("time")) then
                if not S.localBackup[v] then S.localBackup[v] = v.Value end
                v.Value = 0.05
            end
            if CONFIG.weapon.infiniteAmmo and (n == "ammo" or n:find("magazine")) then
                if not S.localBackup[v] then S.localBackup[v] = v.Value end
                v.Value = 999
            end
            if CONFIG.weapon.rapidFire and n:find("firerate") then
                if not S.localBackup[v] then S.localBackup[v] = v.Value end
                v.Value = CONFIG.weapon.rapidDelay
            end
        end
    end
end

local autoFireBusy = false
local function autoFireStep()
    if not CONFIG.weapon.autoFire then return end
    if autoFireBusy then return end
    if not S.fireRemote or not S.fireArgShape then return end
    autoFireBusy = true
    task.delay(CONFIG.weapon.rapidDelay, function()
        local tgt = pickTarget()
        if tgt then
            local args = table.clone(S.fireArgShape)
            for i, v in ipairs(args) do
                if typeof(v) == "Instance" then args[i] = tgt.part
                elseif typeof(v) == "Vector3" then args[i] = tgt.pos
                elseif typeof(v) == "CFrame" then args[i] = CFrame.new(v.Position, tgt.pos) end
            end
            pcall(function() S.fireRemote:FireServer(unpack(args)) end)
        end
        autoFireBusy = false
    end)
end

-------------------------------------------------------------------------------
-- 11. movement — speed / jump / infjump / fly / noclip
-------------------------------------------------------------------------------

local function applyMove()
    local h = hum(); if not h then return end
    if CONFIG.move.speed then h.WalkSpeed = CONFIG.move.speedValue end
    if CONFIG.move.jump  then
        pcall(function() h.JumpHeight = CONFIG.move.jumpValue end)
        pcall(function() h.JumpPower  = CONFIG.move.jumpValue end)
    end
end

local function noclipStep()
    if not CONFIG.move.noclip then return end
    local c = char(); if not c then return end
    for _, p in ipairs(c:GetDescendants()) do
        if p:IsA("BasePart") then p.CanCollide = false end
    end
end

local function infJumpStep(input, processed)
    if processed then return end
    if not CONFIG.move.infiniteJump then return end
    if input.KeyCode == Enum.KeyCode.Space then
        local h = hum(); if h then h:ChangeState(Enum.HumanoidStateType.Jumping) end
    end
end

local function flyStop()
    if S.flyBody then S.flyBody:Destroy(); S.flyBody = nil end
    if S.flyBg   then S.flyBg:Destroy();   S.flyBg   = nil end
end

local function flyStart()
    flyStop()
    local rt = root(); if not rt then return end
    S.flyBody = Instance.new("BodyVelocity")
    S.flyBody.MaxForce = Vector3.new(1e6, 1e6, 1e6)
    S.flyBody.Velocity = Vector3.new()
    S.flyBody.Parent = rt
    S.flyBg = Instance.new("BodyGyro")
    S.flyBg.MaxTorque = Vector3.new(1e6, 1e6, 1e6)
    S.flyBg.P = 9000
    S.flyBg.CFrame = rt.CFrame
    S.flyBg.Parent = rt
end

local function flyStep()
    if not CONFIG.move.fly then if S.flyBody then flyStop() end return end
    if not S.flyBody then flyStart() end
    local rt = root(); if not rt or not S.flyBody then return end
    local move = Vector3.new()
    if UIS:IsKeyDown(Enum.KeyCode.W) then move = move + Cam.CFrame.LookVector end
    if UIS:IsKeyDown(Enum.KeyCode.S) then move = move - Cam.CFrame.LookVector end
    if UIS:IsKeyDown(Enum.KeyCode.A) then move = move - Cam.CFrame.RightVector end
    if UIS:IsKeyDown(Enum.KeyCode.D) then move = move + Cam.CFrame.RightVector end
    if UIS:IsKeyDown(Enum.KeyCode.Space)     then move = move + Vector3.yAxis end
    if UIS:IsKeyDown(Enum.KeyCode.LeftControl) then move = move - Vector3.yAxis end
    S.flyBody.Velocity = move.Magnitude > 0 and move.Unit * CONFIG.move.flyValue or Vector3.new()
    S.flyBg.CFrame = Cam.CFrame
end

-------------------------------------------------------------------------------
-- 12. anti-effects (ragdoll, death cam, screen shake, respawn)
-------------------------------------------------------------------------------

local function neutralizeDeathHandler()
    if not CONFIG.misc.antiRagdoll and not CONFIG.misc.antiDeathCam then return end
    local pg = LP:FindFirstChild("PlayerGui"); if not pg then return end
    local gui = pg:FindFirstChild("GameUI"); if not gui then return end
    local fx = gui:FindFirstChild("Effects"); if not fx then return end
    local dh = fx:FindFirstChild("DeathHandler")
    if dh and dh:IsA("LocalScript") then
        dh.Disabled = true
        print("[Hypershot] DeathHandler disabled.")
    end
end

local function antiScreenShake()
    if not CONFIG.misc.antiScreenShake then return end
    for _, gc in ipairs(getgc(true)) do
        if type(gc) == "function" then
            local info = getinfo(gc)
            if info and (info.name == "ScreenShake" or info.name == "Shake" or info.name == "shakeCamera") then
                pcall(hookfn, gc, function() end)
            end
        end
    end
end

local function instantRespawnStep()
    if not CONFIG.misc.instantRespawn then return end
    local h = hum(); if not h then return end
    if h.Health <= 0 then
        pcall(function() LP:LoadCharacter() end)
    end
end

local function renameBotProbe()
    if not CONFIG.misc.renameToBot then return end
    local c = char(); if not c then return end
    if c.Name:sub(-5) ~= "__Bot" then
        pcall(function() c.Name = LP.Name .. "__Bot" end)
    end
end

local function fullbrightStep()
    if not CONFIG.misc.fullbright then return end
    Lighting.Brightness = 2
    Lighting.ClockTime  = 14
    Lighting.FogEnd     = 1e6
    Lighting.GlobalShadows = false
    for _, o in ipairs(Lighting:GetChildren()) do
        if o:IsA("Atmosphere") or o:IsA("BloomEffect")
           or o:IsA("ColorCorrectionEffect") or o:IsA("SunRaysEffect") then
            o.Enabled = false
        end
    end
end

local function removeGrassOnce()
    if not CONFIG.misc.removeGrass then return end
    for _, o in ipairs(Workspace:GetDescendants()) do
        if o:IsA("Terrain") then o.Decoration = false end
    end
end

-------------------------------------------------------------------------------
-- 13. crosshair + hitmarker
-------------------------------------------------------------------------------

local Cross = nil
local function drawCrosshair()
    if not CONFIG.misc.crosshairDot or not Drawing_new then return end
    if Cross then return end
    Cross = mkDrawing("Circle", {
        Radius = 2, Filled = true, Thickness = 1,
        Color = Color3.fromRGB(255, 90, 90), Visible = true,
    })
end
local function crossStep()
    if Cross then Cross.Position = Vector2.new(Cam.ViewportSize.X/2, Cam.ViewportSize.Y/2) end
end

local function hitmarker(pos)
    if not CONFIG.misc.hitmarker or not Drawing_new then return end
    local a = mkDrawing("Line", { Color = Color3.new(1,1,1), Thickness = 2, Visible = true })
    local b = mkDrawing("Line", { Color = Color3.new(1,1,1), Thickness = 2, Visible = true })
    a.From = pos - Vector2.new(-8, -8); a.To = pos - Vector2.new(-2, -2)
    b.From = pos - Vector2.new( 8, -8); b.To = pos - Vector2.new( 2, -2)
    task.delay(0.15, function()
        for _, d in ipairs({a,b}) do pcall(function() d:Remove() end) end
    end)
end

-------------------------------------------------------------------------------
-- 14. GUI — powered by Bit UI v2.0.0
-------------------------------------------------------------------------------

local Window = Bit:CreateWindow({
    Name   = "Hypershot",
    Sub    = "build 686 · universe 5995470825",
    Theme  = "Midnight",
    Size   = UDim2.fromOffset(860, 560),
    Toggle = CONFIG.ui.toggleKey,
    Save   = "Hypershot/Controller",
    Blur   = true,
})

local Watermark = Window:AddWatermark({
    Title    = "Hypershot",
    ShowFPS  = true,
    ShowPing = true,
    ShowTime = true,
    Rows     = {
        { "Target", "none" },
        { "Fire",   "unknown" },
        { "State",  "idle" },
    },
})

task.spawn(function()
    while task.wait(0.5) do
        if not Watermark then break end
        local tgt = S.currentTarget
        local tname = "none"
        if tgt and tgt.chr then
            local p = playerFromChar(tgt.chr)
            tname = (p and p.DisplayName) or tgt.chr.Name
        end
        pcall(function() Watermark:SetRow("Target", tname) end)

        local frn = "unknown"
        if S.fireRemote then frn = S.fireRemote.Name end
        pcall(function() Watermark:SetRow("Fire", frn) end)

        local state = "idle"
        if CONFIG.weapon.autoFire then state = "auto-fire"
        elseif S.aiming and CONFIG.aim.mode == "silent" then state = "silent"
        elseif S.aiming and CONFIG.aim.mode == "camera" then state = "camera aim"
        elseif S.triggering then state = "trigger"
        elseif CONFIG.move.fly then state = "fly" end
        pcall(function() Watermark:SetRow("State", state) end)
    end
end)

local AimTab     = Window:AddTab({ Name = "Aim",      Icon = "target", Description = "silent aim, camera aim, fov, prediction" })
local TriggerTab = Window:AddTab({ Name = "Trigger",  Icon = "zap",    Description = "triggerbot + LOS gate" })
local EspTab     = Window:AddTab({ Name = "ESP",      Icon = "eye",    Description = "highlight, box, tracer, health, distance" })
local WeaponTab  = Window:AddTab({ Name = "Weapon",   Icon = "swords", Description = "no recoil / spread / sway, ammo, reload, auto-fire" })
local MoveTab    = Window:AddTab({ Name = "Movement", Icon = "shield", Description = "speed, jump, fly, noclip" })
local MiscTab    = Window:AddTab({ Name = "Misc",     Icon = "bell",   Description = "anti effects, respawn, bot probe, world" })
local ReconTab   = Window:AddTab({ Name = "Recon",    Icon = "scroll", Description = "remote log, dump, net2, aishiteru" })

-- key dropdown helpers
local KEY_ITEMS = {
    "Unknown","LeftShift","RightShift","LeftControl","RightControl","LeftAlt","RightAlt",
    "Q","E","R","T","F","G","V","B","N","H","J","K","L","X","Z","C",
    "F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12",
    "One","Two","Three","Four","Five","Six","Seven","Eight","Nine","Zero",
    "Insert","Home","End","PageUp","PageDown","Delete",
}
local function keyFromName(n) return Enum.KeyCode[n] or Enum.KeyCode.Unknown end
local function keyName(k) return (k and k.Name) or "Unknown" end

local HOLD_ITEMS = {
    "MouseButton2","MouseButton1","MouseButton3",
    "LeftShift","LeftAlt","LeftControl","E","Q","F",
}
local function holdFromName(n)
    return Enum.UserInputType[n] or Enum.KeyCode[n] or Enum.UserInputType.MouseButton2
end
local function holdName(v)
    if typeof(v) == "EnumItem" then return v.Name end
    return "MouseButton2"
end

------------------------------------------------------------
-- AIM TAB
------------------------------------------------------------
do
    local core = AimTab:AddSection("Core", { Description = "master switches", Icon = "target" })
    core:AddToggle({
        Name = "Enable Aim", Default = CONFIG.aim.enabled,
        Callback = function(v) CONFIG.aim.enabled = v end,
    })
    core:AddDropdown({
        Name = "Mode",
        Items = { "silent", "camera", "off" },
        Default = CONFIG.aim.mode,
        Callback = function(v) CONFIG.aim.mode = v end,
    })
    core:AddDropdown({
        Name = "Hold Key",
        Items = HOLD_ITEMS,
        Default = holdName(CONFIG.aim.holdKey),
        Callback = function(v) CONFIG.aim.holdKey = holdFromName(v) end,
    })
    core:AddDropdown({
        Name = "Target Part",
        Items = { "Head", "HumanoidRootPart", "UpperTorso", "LowerTorso", "Torso" },
        Default = CONFIG.aim.targetPart,
        Callback = function(v) CONFIG.aim.targetPart = v end,
    })

    local fov = AimTab:AddSection("FOV & Prediction", { Description = "reach + lead", Icon = "eye" })
    fov:AddSlider({
        Name = "FOV Radius", Min = 10, Max = 800, Default = CONFIG.aim.fov, Step = 5,
        Callback = function(v) CONFIG.aim.fov = v end,
    })
    fov:AddToggle({
        Name = "Draw FOV Circle", Default = CONFIG.aim.drawFov,
        Callback = function(v) CONFIG.aim.drawFov = v end,
    })
    fov:AddSlider({
        Name = "Prediction", Min = 0, Max = 1, Default = CONFIG.aim.prediction, Step = 0.01,
        Callback = function(v) CONFIG.aim.prediction = v end,
    })
    fov:AddSlider({
        Name = "Smoothing (camera)", Min = 0, Max = 1, Default = CONFIG.aim.smoothing, Step = 0.05,
        Callback = function(v) CONFIG.aim.smoothing = v end,
    })
    fov:AddSlider({
        Name = "Max Distance", Min = 50, Max = 5000, Default = CONFIG.aim.maxDistance, Step = 25,
        Callback = function(v) CONFIG.aim.maxDistance = v end,
    })

    local filt = AimTab:AddSection("Filters", { Description = "who counts as a target", Icon = "star" })
    filt:AddToggle({
        Name = "Visible only", Default = CONFIG.aim.visibleCheck,
        Callback = function(v) CONFIG.aim.visibleCheck = v end,
    })
    filt:AddToggle({
        Name = "Wall shots", Default = CONFIG.aim.wallShots,
        Callback = function(v) CONFIG.aim.wallShots = v end,
    })
    filt:AddToggle({
        Name = "Ignore dead", Default = CONFIG.aim.ignoreDead,
        Callback = function(v) CONFIG.aim.ignoreDead = v end,
    })
    filt:AddToggle({
        Name = "Ignore teammates", Default = CONFIG.aim.ignoreTeammates,
        Callback = function(v) CONFIG.aim.ignoreTeammates = v end,
    })
    filt:AddToggle({
        Name = "Ignore bots (__Bot)", Default = CONFIG.aim.ignoreBots,
        Callback = function(v) CONFIG.aim.ignoreBots = v end,
    })
end

------------------------------------------------------------
-- TRIGGER TAB
------------------------------------------------------------
do
    local sec = TriggerTab:AddSection("Trigger", { Description = "hold to auto-fire on target", Icon = "zap" })
    sec:AddToggle({
        Name = "Enable Trigger", Default = CONFIG.trigger.enabled,
        Callback = function(v) CONFIG.trigger.enabled = v end,
    })
    sec:AddDropdown({
        Name = "Hold Key",
        Items = KEY_ITEMS,
        Default = keyName(CONFIG.trigger.holdKey),
        Callback = function(v) CONFIG.trigger.holdKey = keyFromName(v) end,
    })
    sec:AddSlider({
        Name = "Delay (s)", Min = 0, Max = 1, Default = CONFIG.trigger.delay, Step = 0.01,
        Callback = function(v) CONFIG.trigger.delay = v end,
    })
    sec:AddToggle({
        Name = "Require ADS", Default = CONFIG.trigger.require_ads,
        Callback = function(v) CONFIG.trigger.require_ads = v end,
    })
end

------------------------------------------------------------
-- ESP TAB
------------------------------------------------------------
do
    local sec = EspTab:AddSection("ESP", { Description = "targets + bots", Icon = "eye" })
    sec:AddToggle({ Name = "Enable ESP",   Default = CONFIG.esp.enabled,   Callback = function(v) CONFIG.esp.enabled = v end })
    sec:AddToggle({ Name = "Highlight",    Default = CONFIG.esp.highlight, Callback = function(v) CONFIG.esp.highlight = v end })
    sec:AddToggle({ Name = "2D Box",       Default = CONFIG.esp.box,       Callback = function(v) CONFIG.esp.box = v end })
    sec:AddToggle({ Name = "Tracer",       Default = CONFIG.esp.tracer,    Callback = function(v) CONFIG.esp.tracer = v end })
    sec:AddDropdown({
        Name = "Tracer Origin",
        Items = { "bottom", "center", "mouse" },
        Default = CONFIG.esp.tracerFrom,
        Callback = function(v) CONFIG.esp.tracerFrom = v end,
    })
    sec:AddToggle({ Name = "Name",         Default = CONFIG.esp.name,     Callback = function(v) CONFIG.esp.name = v end })
    sec:AddToggle({ Name = "Distance",     Default = CONFIG.esp.distance, Callback = function(v) CONFIG.esp.distance = v end })
    sec:AddToggle({ Name = "Health Bar",   Default = CONFIG.esp.health,   Callback = function(v) CONFIG.esp.health = v end })
    sec:AddToggle({ Name = "Head Dot",     Default = CONFIG.esp.headDot,  Callback = function(v) CONFIG.esp.headDot = v end })
    sec:AddToggle({ Name = "Chams",        Default = CONFIG.esp.chams,    Callback = function(v) CONFIG.esp.chams = v end })
    sec:AddToggle({ Name = "Team Check",   Default = CONFIG.esp.teamCheck,Callback = function(v) CONFIG.esp.teamCheck = v end })

    local col = EspTab:AddSection("Colors", { Description = "enemy / ally / bot", Icon = "star" })
    col:AddColorpicker({
        Name = "Enemy", Default = CONFIG.esp.colorEnemy,
        Callback = function(c) CONFIG.esp.colorEnemy = c end,
    })
    col:AddColorpicker({
        Name = "Ally", Default = CONFIG.esp.colorAlly,
        Callback = function(c) CONFIG.esp.colorAlly = c end,
    })
    col:AddColorpicker({
        Name = "Bot", Default = CONFIG.esp.colorBot,
        Callback = function(c) CONFIG.esp.colorBot = c end,
    })

    local range = EspTab:AddSection("Range", { Description = "cutoff + text size", Icon = "gear" })
    range:AddSlider({
        Name = "Max Distance", Min = 50, Max = 8000, Default = CONFIG.esp.maxDistance, Step = 50,
        Callback = function(v) CONFIG.esp.maxDistance = v end,
    })
    range:AddSlider({
        Name = "Text Size", Min = 8, Max = 24, Default = CONFIG.esp.textSize, Step = 1,
        Callback = function(v) CONFIG.esp.textSize = v end,
    })
end

------------------------------------------------------------
-- WEAPON TAB
------------------------------------------------------------
do
    local sec = WeaponTab:AddSection("Modifiers", { Description = "recoil, spread, sway, rate", Icon = "swords" })
    sec:AddToggle({ Name = "No Recoil",     Default = CONFIG.weapon.noRecoil,     Callback = function(v) CONFIG.weapon.noRecoil = v end })
    sec:AddToggle({ Name = "No Spread",     Default = CONFIG.weapon.noSpread,     Callback = function(v) CONFIG.weapon.noSpread = v end })
    sec:AddToggle({ Name = "No Sway",       Default = CONFIG.weapon.noSway,       Callback = function(v) CONFIG.weapon.noSway = v end })
    sec:AddToggle({ Name = "Rapid Fire",    Default = CONFIG.weapon.rapidFire,    Callback = function(v) CONFIG.weapon.rapidFire = v end })
    sec:AddSlider({
        Name = "Rapid Delay (s)", Min = 0.01, Max = 0.5, Default = CONFIG.weapon.rapidDelay, Step = 0.01,
        Callback = function(v) CONFIG.weapon.rapidDelay = v end,
    })
    sec:AddToggle({ Name = "Infinite Ammo",  Default = CONFIG.weapon.infiniteAmmo,  Callback = function(v) CONFIG.weapon.infiniteAmmo = v end })
    sec:AddToggle({ Name = "Instant Reload", Default = CONFIG.weapon.instantReload, Callback = function(v) CONFIG.weapon.instantReload = v end })
    sec:AddToggle({ Name = "Auto-Fire",      Default = CONFIG.weapon.autoFire,      Callback = function(v) CONFIG.weapon.autoFire = v end })
end

------------------------------------------------------------
-- MOVEMENT TAB
------------------------------------------------------------
do
    local walk = MoveTab:AddSection("Walk / Jump", { Description = "speed + jump height", Icon = "shield" })
    walk:AddToggle({ Name = "Speed",    Default = CONFIG.move.speed, Callback = function(v) CONFIG.move.speed = v end })
    walk:AddSlider({
        Name = "Speed Value", Min = 16, Max = 200, Default = CONFIG.move.speedValue, Step = 1,
        Callback = function(v) CONFIG.move.speedValue = v end,
    })
    walk:AddToggle({ Name = "Jump",         Default = CONFIG.move.jump,         Callback = function(v) CONFIG.move.jump = v end })
    walk:AddSlider({
        Name = "Jump Value", Min = 30, Max = 400, Default = CONFIG.move.jumpValue, Step = 5,
        Callback = function(v) CONFIG.move.jumpValue = v end,
    })
    walk:AddToggle({ Name = "Infinite Jump", Default = CONFIG.move.infiniteJump, Callback = function(v) CONFIG.move.infiniteJump = v end })

    local fly = MoveTab:AddSection("Fly / Noclip", { Description = "fly velocity + clip through", Icon = "zap" })
    fly:AddToggle({ Name = "Fly", Default = CONFIG.move.fly, Callback = function(v)
        CONFIG.move.fly = v
        if not v then flyStop() end
    end })
    fly:AddSlider({
        Name = "Fly Value", Min = 30, Max = 500, Default = CONFIG.move.flyValue, Step = 5,
        Callback = function(v) CONFIG.move.flyValue = v end,
    })
    fly:AddToggle({ Name = "Noclip",    Default = CONFIG.move.noclip,   Callback = function(v) CONFIG.move.noclip = v end })
    fly:AddToggle({ Name = "Anti-Slow", Default = CONFIG.move.antiSlow, Callback = function(v) CONFIG.move.antiSlow = v end })
end

------------------------------------------------------------
-- MISC TAB
------------------------------------------------------------
do
    local anti = MiscTab:AddSection("Anti-Effects", { Description = "ragdoll, deathcam, shake", Icon = "shield" })
    anti:AddToggle({ Name = "Anti-Ragdoll",   Default = CONFIG.misc.antiRagdoll,     Callback = function(v) CONFIG.misc.antiRagdoll = v end })
    anti:AddToggle({ Name = "Anti-DeathCam",  Default = CONFIG.misc.antiDeathCam,    Callback = function(v) CONFIG.misc.antiDeathCam = v end })
    anti:AddToggle({ Name = "Anti-Shake",     Default = CONFIG.misc.antiScreenShake, Callback = function(v) CONFIG.misc.antiScreenShake = v end })
    anti:AddToggle({ Name = "Instant Respawn",Default = CONFIG.misc.instantRespawn,  Callback = function(v) CONFIG.misc.instantRespawn = v end })

    local probe = MiscTab:AddSection("Bot Probe", { Description = "__Bot rename experiment", Icon = "star" })
    probe:AddToggle({ Name = "Rename to __Bot", Default = CONFIG.misc.renameToBot, Callback = function(v) CONFIG.misc.renameToBot = v end })

    local world = MiscTab:AddSection("World", { Description = "lighting + terrain", Icon = "eye" })
    world:AddToggle({ Name = "Fullbright",   Default = CONFIG.misc.fullbright,   Callback = function(v) CONFIG.misc.fullbright = v end })
    world:AddToggle({ Name = "Remove Fog",   Default = CONFIG.misc.removeFog,    Callback = function(v) CONFIG.misc.removeFog = v end })
    world:AddToggle({ Name = "Remove Grass", Default = CONFIG.misc.removeGrass,  Callback = function(v) CONFIG.misc.removeGrass = v; removeGrassOnce() end })

    local hud = MiscTab:AddSection("HUD", { Description = "crosshair + hitmarker", Icon = "target" })
    hud:AddToggle({ Name = "Crosshair Dot", Default = CONFIG.misc.crosshairDot, Callback = function(v)
        CONFIG.misc.crosshairDot = v
        if v then drawCrosshair()
        elseif Cross then pcall(function() Cross:Remove() end) Cross = nil end
    end })
    hud:AddToggle({ Name = "Hit Marker",  Default = CONFIG.misc.hitmarker,   Callback = function(v) CONFIG.misc.hitmarker = v end })
    hud:AddToggle({ Name = "Kill Sound",  Default = CONFIG.misc.killSound,   Callback = function(v) CONFIG.misc.killSound = v end })
end

------------------------------------------------------------
-- RECON TAB
------------------------------------------------------------
do
    local sec = ReconTab:AddSection("Logging", { Description = "capture FireServer / InvokeServer traffic", Icon = "scroll" })
    sec:AddToggle({
        Name = "Log Remotes", Default = CONFIG.recon.logRemotes,
        Callback = function(v) CONFIG.recon.logRemotes = v end,
    })
    sec:AddSlider({
        Name = "Log Cap", Min = 50, Max = 4000, Default = CONFIG.recon.maxLog, Step = 50,
        Callback = function(v) CONFIG.recon.maxLog = v end,
    })
    sec:AddToggle({
        Name = "Watch Aishiteru", Default = CONFIG.recon.watchAishiteru,
        Callback = function(v) CONFIG.recon.watchAishiteru = v end,
    })

    local acts = ReconTab:AddSection("Actions", { Description = "dump + inspect", Icon = "zap" })
    acts:AddButton({ Name = "Dump All Remotes",     Callback = dumpRemotes })
    acts:AddButton({ Name = "Grab NetworkModule2",  Callback = grabNetwork2 })
    acts:AddButton({ Name = "Grab Aishiteru",       Callback = grabAishiteru })
    acts:AddButton({ Name = "Recap Discoveries",    Callback = function()
        print(("[Hypershot] fire remote = %s"):format(S.fireRemote and S.fireRemote:GetFullName() or "unknown"))
        print(("[Hypershot] fire shape  = %s"):format(S.fireArgShape and HttpService:JSONEncode(S.fireArgShape) or "unknown"))
        print(("[Hypershot] net2        = %s"):format(S.net2 and S.net2:GetFullName() or "missing"))
        print(("[Hypershot] aishiteru   = %s"):format(S.aishiteru and S.aishiteru:GetFullName() or "missing"))
    end })
    acts:AddButton({ Name = "Clear Log", Callback = function() S.remoteLog = {}; print("[Hypershot] remote log cleared.") end })

    local info = ReconTab:AddSection("Notes", { Description = "how to read the log", Icon = "info" })
    info:AddParagraph({
        Title = "Recon flow",
        Text  = "Turn on Log Remotes, do the in-game action you want to reverse "
             .. "(shoot, ability cast, purchase), then hit Recap Discoveries. "
             .. "The auto-detected fire remote and arg shape are what Silent Aim "
             .. "and Auto-Fire piggyback on — until one is captured, those two "
             .. "run in passive mode.",
    })
end

-- settings tab last (config save/load handled by Bit)
Window:AddSettingsTab("Settings")

-- ==========================================================================
-- KEYBIND MANAGER
-- ==========================================================================
local KeybindManager = {
    binds     = {},
    order     = {},
    keyMap    = {},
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
        if e.tbl and e.key_field then
            e.tbl[e.key_field] = not e.tbl[e.key_field]
            pcall(function()
                Window:Notify({
                    Title    = e.label,
                    Text     = e.tbl[e.key_field] and "on" or "off",
                    Kind     = e.tbl[e.key_field] and "success" or "info",
                    Duration = 1.2,
                })
            end)
        end
        if e.action then pcall(e.action) end
    end
end

UIS.InputBegan:Connect(function(input, gp)
    if gp then return end
    if _G.__ByteRebindWaiting then return end
    if UIS:GetFocusedTextBox() then return end
    if input.UserInputType == Enum.UserInputType.Keyboard then
        KeybindManager:fire(input.KeyCode)
    end
end)

local KeybindsTab = Window:AddTab({
    Name        = "Keybinds",
    Icon        = "keybind",
    Description = "bind any feature to a key — toggle without clicking",
})

local function BindToggle(section, label, tbl, key_field, defaultKey)
    section:AddKeybind({
        Name     = label,
        Default  = defaultKey or Enum.KeyCode.Unknown,
        Callback = function(k) KeybindManager:rebind(label, k) end,
    })
    KeybindManager:register({
        label     = label,
        key       = defaultKey or Enum.KeyCode.Unknown,
        tbl       = tbl,
        key_field = key_field,
    })
end
local function BindAction(section, label, actionFn, defaultKey)
    section:AddKeybind({
        Name     = label,
        Default  = defaultKey or Enum.KeyCode.Unknown,
        Callback = function(k) KeybindManager:rebind(label, k) end,
    })
    KeybindManager:register({
        label  = label,
        key    = defaultKey or Enum.KeyCode.Unknown,
        action = actionFn,
    })
end

do
    local sec = KeybindsTab:AddSection("Interface", { Description = "window + panic", Icon = "gear" })
    BindAction(sec, "Toggle UI",          function() Window:Toggle() end,              Enum.KeyCode.RightShift)
    BindAction(sec, "Minimize UI",        function() Window:Minimize() end,            Enum.KeyCode.RightControl)
    BindAction(sec, "PANIC (stop all)",   function()
        CONFIG.aim.enabled     = false
        CONFIG.trigger.enabled = false
        CONFIG.weapon.autoFire = false
        CONFIG.weapon.rapidFire= false
        CONFIG.move.fly        = false; flyStop()
        CONFIG.move.noclip     = false
        CONFIG.move.speed      = false
        CONFIG.move.jump       = false
        Window:Notify({ Title = "PANIC", Text = "aim / trigger / move disabled", Kind = "warning", Duration = 2 })
    end, Enum.KeyCode.End)
end

do
    local sec = KeybindsTab:AddSection("Aim", { Description = "silent + camera", Icon = "target" })
    BindToggle(sec, "Aim Enabled",       CONFIG.aim,     "enabled",      Enum.KeyCode.F1)
    BindToggle(sec, "Draw FOV Circle",   CONFIG.aim,     "drawFov",      Enum.KeyCode.Unknown)
    BindToggle(sec, "Visible Only",      CONFIG.aim,     "visibleCheck", Enum.KeyCode.Unknown)
    BindToggle(sec, "Wall Shots",        CONFIG.aim,     "wallShots",    Enum.KeyCode.Unknown)
    BindAction(sec, "Cycle Mode", function()
        CONFIG.aim.mode = (CONFIG.aim.mode == "silent") and "camera"
                       or (CONFIG.aim.mode == "camera") and "off"
                       or "silent"
        Window:Notify({ Title = "Aim mode", Text = CONFIG.aim.mode, Kind = "info", Duration = 1.2 })
    end, Enum.KeyCode.F2)
end

do
    local sec = KeybindsTab:AddSection("Trigger", { Description = "triggerbot toggle", Icon = "zap" })
    BindToggle(sec, "Trigger Enabled", CONFIG.trigger, "enabled", Enum.KeyCode.F3)
end

do
    local sec = KeybindsTab:AddSection("Weapon", { Description = "recoil, ammo, auto-fire", Icon = "swords" })
    BindToggle(sec, "No Recoil",     CONFIG.weapon, "noRecoil",     Enum.KeyCode.Unknown)
    BindToggle(sec, "No Spread",     CONFIG.weapon, "noSpread",     Enum.KeyCode.Unknown)
    BindToggle(sec, "Rapid Fire",    CONFIG.weapon, "rapidFire",    Enum.KeyCode.Unknown)
    BindToggle(sec, "Infinite Ammo", CONFIG.weapon, "infiniteAmmo", Enum.KeyCode.Unknown)
    BindToggle(sec, "Auto-Fire",     CONFIG.weapon, "autoFire",     Enum.KeyCode.F4)
end

do
    local sec = KeybindsTab:AddSection("Movement", { Description = "fly, noclip, speed", Icon = "shield" })
    BindToggle(sec, "Fly",           CONFIG.move, "fly",          Enum.KeyCode.F)
    BindToggle(sec, "Noclip",        CONFIG.move, "noclip",       Enum.KeyCode.N)
    BindToggle(sec, "Speed",         CONFIG.move, "speed",        Enum.KeyCode.Unknown)
    BindToggle(sec, "Jump",          CONFIG.move, "jump",         Enum.KeyCode.Unknown)
    BindToggle(sec, "Infinite Jump", CONFIG.move, "infiniteJump", Enum.KeyCode.Unknown)
end

do
    local sec = KeybindsTab:AddSection("ESP", { Description = "esp toggles", Icon = "eye" })
    BindToggle(sec, "ESP",         CONFIG.esp, "enabled",   Enum.KeyCode.Unknown)
    BindToggle(sec, "Highlight",   CONFIG.esp, "highlight", Enum.KeyCode.Unknown)
    BindToggle(sec, "Box",         CONFIG.esp, "box",       Enum.KeyCode.Unknown)
    BindToggle(sec, "Tracer",      CONFIG.esp, "tracer",    Enum.KeyCode.Unknown)
    BindToggle(sec, "Chams",       CONFIG.esp, "chams",     Enum.KeyCode.Unknown)
end

do
    local sec = KeybindsTab:AddSection("Recon", { Description = "quick actions", Icon = "scroll" })
    BindAction(sec, "Dump Remotes",   dumpRemotes,   Enum.KeyCode.Unknown)
    BindAction(sec, "Recap",          function()
        print(("[Hypershot] fire remote = %s"):format(S.fireRemote and S.fireRemote:GetFullName() or "unknown"))
        print(("[Hypershot] fire shape  = %s"):format(S.fireArgShape and HttpService:JSONEncode(S.fireArgShape) or "unknown"))
    end, Enum.KeyCode.Unknown)
end

-------------------------------------------------------------------------------
-- 15. input plumbing
-------------------------------------------------------------------------------

local function bindInputs()
    track("inputBegan", UIS.InputBegan:Connect(function(i, gp)
        if gp then return end
        if i.UserInputType == CONFIG.aim.holdKey or i.KeyCode == CONFIG.aim.holdKey then
            S.aiming = true
        end
        if i.KeyCode == CONFIG.trigger.holdKey then
            S.triggering = true
        end
        infJumpStep(i, gp)
    end))
    track("inputEnded", UIS.InputEnded:Connect(function(i, gp)
        if i.UserInputType == CONFIG.aim.holdKey or i.KeyCode == CONFIG.aim.holdKey then
            S.aiming = false
        end
        if i.KeyCode == CONFIG.trigger.holdKey then
            S.triggering = false
        end
    end))
end

-------------------------------------------------------------------------------
-- 16. main loop
-------------------------------------------------------------------------------

local function mainLoop(dt)
    ensureFovCircle()
    espRender()
    cameraAimStep(dt)
    triggerStep()
    autoFireStep()
    applyMove()
    noclipStep()
    flyStep()
    instantRespawnStep()
    renameBotProbe()
    fullbrightStep()
    tweakWeaponConfig()
    crossStep()
end

-------------------------------------------------------------------------------
-- 17. character wiring
-------------------------------------------------------------------------------

local function onCharacter(c)
    S.flyBody, S.flyBg = nil, nil
    task.wait(0.3)
    applyMove()
    neutralizeDeathHandler()
    removeGrassOnce()
    drawCrosshair()
end

track("charAdded", LP.CharacterAdded:Connect(onCharacter))
if LP.Character then task.spawn(onCharacter, LP.Character) end

-------------------------------------------------------------------------------
-- 18. boot
-------------------------------------------------------------------------------

local function boot()
    print("[Hypershot] boot :: universe 5995470825 / place " .. tostring(game.PlaceId))
    installNamecall()
    grabNetwork2()
    grabAishiteru()
    if CONFIG.recon.dumpOnLoad then dumpRemotes() end
    drawCrosshair()
    bindInputs()
    track("heartbeat", RunService.Heartbeat:Connect(mainLoop))
    track("rendered",  RunService.RenderStepped:Connect(function() ensureFovCircle() end))
    print("[Hypershot] loaded. RightShift toggles GUI. RMB = aim. LeftAlt = trigger.")
end

-------------------------------------------------------------------------------
-- 19. teardown api
-------------------------------------------------------------------------------

getgenv().HYPERSHOT = {
    CONFIG = CONFIG,
    STATE  = S,
    WINDOW = Window,
    unload = function()
        for name, _ in pairs(S.connections) do untrack(name) end
        for _, e in pairs(S.esp) do killEspEntry(e) end
        S.esp = {}
        if S.fovCircle then pcall(function() S.fovCircle:Remove() end) end
        if Cross then pcall(function() Cross:Remove() end) end
        flyStop()
        for v, orig in pairs(S.localBackup) do
            pcall(function() v.Value = orig end)
        end
        pcall(function() Window:Close() end)
        if oldNamecall then
            pcall(function() hookmm(game, "__namecall", oldNamecall) end)
        end
        print("[Hypershot] unloaded.")
    end,
    dumpRemotes = dumpRemotes,
    log         = function() return S.remoteLog end,
    recap       = function()
        print(("[Hypershot] fire remote = %s"):format(S.fireRemote and S.fireRemote:GetFullName() or "unknown"))
        print(("[Hypershot] fire shape  = %s"):format(S.fireArgShape and HttpService:JSONEncode(S.fireArgShape) or "unknown"))
        print(("[Hypershot] net2        = %s"):format(S.net2 and S.net2:GetFullName() or "missing"))
        print(("[Hypershot] aishiteru   = %s"):format(S.aishiteru and S.aishiteru:GetFullName() or "missing"))
    end,
}

boot()

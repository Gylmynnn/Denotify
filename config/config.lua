--- @type DenotifyConfig
return {
    scale = 1.50,
    default_timeout = 5,

    layout = {
        margin_top = 14,
        margin_right = 14,
        gap = 10,
        max_visible = 5,
    },

    theme = {
        width = 330,
        radius = 14,
        border_width = 1,
        body_max_lines = 1,
        icon_theme = "",

        pad_x = 15,
        header_height = 34,
        header_gap = 15,
        actions_gap = 10,
        bottom_pad = 14,
        icon_size = 45,
        icon_ring = 0,
        text_gap = 12,
        line_gap = 3,
        close_size = 16,
        close_ring = 0,
        button_height = 24,
        button_gap = 3,
        button_radius = 7,

        font = {
            family = "JetBrainsMono Nerd Font", -- daftar dipisah koma, dipakai semua teks
            -- family = "Inter, Noto Sans, Sans",   -- daftar dipisah koma, dipakai semua teks
            header = { size = 14, weight = 600 },
            title  = { size = 13, weight = 700 },
            body   = { size = 13, weight = 400 },
            button = { size = 12, weight = 500 },
        },

        -- Everblush
        colors = {
            bg              = "#141b1e",
            header_bg       = "#1a2124",
            border          = "#232a2d",
            text            = "#dadada",
            text_dim        = "#b3b9b8",
            button_bg       = "#232a2d",
            button_hover_bg = "#2d3437",
            accent          = "#67b0e8",
            accent_low      = "#b3b9b8",
            accent_critical = "#e57474",
        },
    },
}

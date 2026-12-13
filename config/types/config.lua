---@meta

---@class DenotifyFontStyle
---@field size number
---@field weight number

---@class NotifdFontConfig
---@field family string
---@field header DenotifyFontStyle
---@field title DenotifyFontStyle
---@field body DenotifyFontStyle
---@field button DenotifyFontStyle

---@class DenotifyColors
---@field bg string
---@field header_bg string
---@field border string
---@field text string
---@field text_dim string
---@field button_bg string
---@field button_hover_bg string
---@field accent string
---@field accent_low string
---@field accent_critical string

---@class DenotifyTheme
---@field width number
---@field radius number
---@field border_width number
---@field body_max_lines number
---@field icon_theme string
---@field pad_x number 
---@field header_height number
---@field header_gap number
---@field actions_gap number 
---@field bottom_pad number
---@field icon_size number
---@field icon_ring number
---@field text_gap number
---@field line_gap number
---@field close_size number
---@field close_ring number
---@field button_height number
---@field button_gap number
---@field button_radius number
---@field font NotifdFontConfig
---@field colors DenotifyColors

---@class DenotifyLayout
---@field margin_top number
---@field margin_right number
---@field gap number
---@field max_visible number 

---@class DenotifyConfig
---@field scale number 
---@field default_timeout number
---@field layout DenotifyLayout
---@field theme DenotifyTheme

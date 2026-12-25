-- Optional Hyprland 0.55+ integration. Load after desktop defaults.
-- Only Dewtype's compact workspace is floating, with its own chrome.
hl.window_rule({
    name = "dewtype-compact-workspace",
    match = { class = "^dewtype$", initial_title = "^Dewtype · Workspace( — Dewtype)?$" },
    float = true,
    center = true,
    size = {460, 580},
    border_size = 0,
    decorate = false,
    rounding = 16,
})
if hl.plugin and hl.plugin.hyprbars then
    hl.window_rule({
        name = "dewtype-compact-no-hyprbar",
        match = { class = "^dewtype$", title = "^Dewtype · Workspace( — Dewtype)?$" },
        ["hyprbars:no_bar"] = true,
    })
end

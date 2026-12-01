-- The credits run shows the port's own team before the game's.  PoPCredits.CreditList is one flat list, shown a line at a time: a line with " #" is a
-- yellow heading (without the mark), the others are names, and the first entry is an empty one that the run skips.
local relooped_credits = {
    "RELOOPED BY", " ",
    "Developer #", "GMP", " ",
    "QA #", "Persian of Interest", "TGS963", "KillerZom", "CloverGruff", " ",
    "ORIGINAL BY",   -- (the game's own list starts here)
}
overrides.PoPCredits = function(def)
    local list = def.CreditList
    if type(list) ~= "table" then return end
    for i, line in ipairs(relooped_credits) do table.insert(list, i + 1, line) end
end

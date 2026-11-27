target = """\t\to.Properties.OnButtonReleased = function(o)
\t\t\tif o:HasTag("TagGUICustomWidget2D") then
\t\t\t\tif o.InitialPosition ~= false then
\t\t\t\t\to.Position2D = o.InitialPosition
\t\t\t\tend
\t\t\tend
\t\t\tlocal parent = getFlashExtractor(o)
\t\t\tif o.Id and parent.symbols[o.Id] and parent.symbols[o.Id].Properties.OnButtonReleasedTex ~= nil and parent.symbols[o.Id].Properties.OnButtonReleasedTex ~= "" then
\t\t\t\tlocal idleTexture = parent.symbols[o.Id].Properties.OnButtonReleasedTex
\t\t\t\to.TextureTransform = parent.symbols[idleTexture].OriginalTextureTransform
\t\t\tend
\t\tend"""

replacement = """\t\tlocal flash_OnButtonReleased = function(o, ...)
\t\t\tif o:HasTag("TagGUICustomWidget2D") then
\t\t\t\tif o.InitialPosition ~= false then
\t\t\t\t\to.Position2D = o.InitialPosition
\t\t\t\tend
\t\t\tend
\t\t\tlocal parent = getFlashExtractor(o)
\t\t\tif parent and o.Id and parent.symbols and parent.symbols[o.Id] and parent.symbols[o.Id].Properties and parent.symbols[o.Id].Properties.OnButtonReleasedTex ~= nil and parent.symbols[o.Id].Properties.OnButtonReleasedTex ~= "" then
\t\t\t\tlocal idleTexture = parent.symbols[o.Id].Properties.OnButtonReleasedTex
\t\t\t\tif parent.symbols[idleTexture] and parent.symbols[idleTexture].OriginalTextureTransform then
\t\t\t\t\to.TextureTransform = parent.symbols[idleTexture].OriginalTextureTransform
\t\t\t\tend
\t\t\tend
\t\t\tif o.__Class and o.__Class.OnButtonReleased and o.__Class.OnButtonReleased ~= flash_OnButtonReleased then
\t\t\t\to.__Class.OnButtonReleased(o, ...)
\t\t\tend
\t\tend
\t\to.Properties.OnButtonReleased = flash_OnButtonReleased"""

files = [
    'game/data/extracted_Spark2Projects_loose/_FlashImporter/Symbol.lua',
    'game/data/extracted_Spark2Engine/_FlashImporter/Symbol.lua'
]
for path in files:
    with open(path, 'r', encoding='utf-8', errors='ignore') as f:
        content = f.read()
    c_norm = content.replace('\r\n', '\n')
    if target in c_norm:
        c_norm = c_norm.replace(target, replacement, 1)
        with open(path, 'w', encoding='utf-8', newline='\r\n') as f:
            f.write(c_norm)
        print(f'Successfully updated {path}')
    else:
        print(f'Target not found in {path}')

-- Engine globals the port provides, part 5 of 6: MaterialResources and GeometryResources: the materials and meshes the scripts register.
-- (the files of this folder are joined and run as one chunk, "engine/bridge": they share their local variables)
-- MaterialResources
local s_shader_materials = {}
rawset(_G, "__ShaderMaterials", s_shader_materials)
local function make_material_table()
    local t = { {} }
    setmetatable(t, {
        __index = function(tbl, key)
            local sub = {}
            rawset(tbl, key, sub)
            return sub
        end
    })
    return t
end

-- name of each registered table, so an entity given the table back (SetMaterial(MaterialResources_GetShaderMaterial(n)))
-- keeps naming the material
local s_material_names = setmetatable({}, { __mode = "k" })
function __MaterialNameOf(t) return s_material_names[t] end
function MaterialResources_GetShaderMaterial(name)
    if not s_shader_materials[name] then
        local t = make_material_table()
        s_shader_materials[name] = t
        s_material_names[t] = name
    end
    return s_shader_materials[name]
end
function MaterialResources_SetShaderMaterial(desc, name)
    s_shader_materials[name] = desc or make_material_table()
    s_material_names[s_shader_materials[name]] = name
end
function MaterialResources_RemoveShaderMaterial(name)
    s_shader_materials[name] = nil
end

-- GeometryResources
local s_geometries = {}
local s_geom_counter = 0
-- A geometry with vertices is built while the game plays (the sword trails: a ring buffer of vertices and indices that
-- is written a few entries at a time, at VertexOffset / IndexOffset). The renderer draws it from the native copy.
local function push_dynamic_geometry(name, cur)
    local xyz, uv, idx = {}, {}, {}
    local nv, ni = 0, 0
    for k in pairs(cur.Vertices) do if k > nv then nv = k end end
    for k in pairs(cur.Indices) do if k > ni then ni = k end end
    for i = 1, nv do
        local v, t = cur.Vertices[i], cur.UVs[i]
        xyz[#xyz + 1] = v and (v.x or v.X) or 0; xyz[#xyz + 1] = v and (v.y or v.Y) or 0; xyz[#xyz + 1] = v and (v.z or v.Z) or 0
        uv[#uv + 1] = t and (t.x or t.X) or 0; uv[#uv + 1] = t and (t.y or t.Y) or 0
    end
    for i = 1, ni do idx[i] = cur.Indices[i] or 0 end
    __Geom_SetDynamic(name, xyz, uv, idx)
end
function GeometryResources_SetGeometry(geom, name)
    if not name or type(name) ~= "string" or name == "" then
        s_geom_counter = s_geom_counter + 1
        name = "geom_dyn_" .. tostring(s_geom_counter)
    end
    if type(geom) == "table" and geom.Vertices then
        local cur = s_geometries[name]
        local partial = geom.SubGeometryIndex ~= nil or geom.VertexOffset ~= nil or geom.IndexOffset ~= nil
        if type(cur) ~= "table" or not rawget(cur, "__dynamic") or not partial then
            cur = { __dynamic = true, Vertices = {}, UVs = {}, Indices = {}, Material = geom.Material }
            s_geometries[name] = cur
        end
        local vo, io = geom.VertexOffset or 0, geom.IndexOffset or 0
        for i, v in ipairs(geom.Vertices) do cur.Vertices[vo + i] = v end
        if geom.UVs then for i, t in ipairs(geom.UVs) do cur.UVs[vo + i] = t end end
        if geom.Indices then for i, ix in ipairs(geom.Indices) do cur.Indices[io + i] = ix end end
        push_dynamic_geometry(name, cur)
        return name
    end
    s_geometries[name] = geom or {}
    return name
end

function GeometryResources_GetGeometry(name)
    return s_geometries[name] or {}
end

function GeometryResources_RemoveGeometry(name)
    s_geometries[name] = nil
end

function GeometryResources_GetTriMesh(name)
    local geom = s_geometries[name]
    if geom and geom.TriMesh then return geom.TriMesh end
    return { Vertices = {}, Indices = {}, TriMesh = {} }
end

function GeometryResources_BatchGeometries(batchedName, geom)
    s_geometries[batchedName] = geom or {}
    return batchedName
end

function GeometryResources_HasGeometry(name)
    return s_geometries[name] ~= nil
end

rawset(_G, "__Geometries", s_geometries)


# Skin tool: edit a character's model and texture

`tools/skin_tool/skin_tool.py` takes a character out of the game as ordinary files, which you can edit in any program, and puts them back. It needs the
extracted game data ([SETUP.md](../SETUP.md)) and Python 3 with `numpy` and `Pillow`. Run the commands from the project folder.

Your changes are written to `game/data/mods/custom_skins/`. **To see them in the game, switch on the *Custom skins* mod** (off by default;
[MODS.md](MODS.md)). The game's own files are never touched.

Characters are chosen by number; `4` is the princess. Each has two models that share one texture:

* `run`: used during a run;
* `shop`: used on the shop and quest complete screens (a slightly different, more detailed mesh).

## 1. Export

```powershell
python tools/skin_tool/skin_tool.py export --char 4
```

This exports the game's original files. Add `--from-mod` to start from what the mod folder currently holds. **Exporting overwrites your working folder**,
`skin_work/char4/`:

| File | Contents |
| :--- | :--- |
| `char4_texture.png` | the texture, 1024 x 1024 |
| `char4_run.obj`, `char4_shop.obj` (+ `.mtl`) | the models, for any 3D program (y up, metres) |
| `char4_run.glb`, `char4_shop.glb` | the models with skeleton and skin weights, for Blender 2.8+ and other glTF programs |
| `char4_run_uv_guide.png`, `char4_shop_uv_guide.png` | the texture with the outline of every triangle drawn on it: which part of the picture lies where on the body |

## 2. Preview

You can look at your work without the game:

```powershell
python tools/skin_tool/skin_tool.py preview --char 4 --work                       # the files in your working folder
python tools/skin_tool/skin_tool.py preview --char 4 --work --kind shop --watch   # a window that redraws when you save
python tools/skin_tool/skin_tool.py preview --char 4                              # what the game would show now
```

The first line of the output says which model and texture were used. You can also name files with `--obj`, `--glb` and `--png`. In the `--watch` window,
a texture updates when you save it and a model when you export it again.

## 3. Edit

**Texture** (Krita, Photoshop, GIMP ...): paint `char4_texture.png`, using the UV guide as a layer to find your way.

* Keep the size 1024 x 1024 (other sizes work, but the game scales them).
* Keep suitable colour around the painted areas: the game blends a little over their edges.
* Transparent pixels are not supported by the game's character shader.

**Model, in Blender 2.7x:**

1. *File > Import > Wavefront (.obj)* with *Split by Object / Group* off, *Forward -Z*, *Up Y*.
2. Move, sculpt or add geometry, or change the UVs. Keep the head, hands and feet where they are, because the skeleton stays the same.
3. *File > Export > Wavefront (.obj)* with *Include Normals*, *Include UVs*, *Triangulate Faces*, *Forward -Z*, *Up Y*, scale 1.

**Model, in Blender 2.8 or newer:** use the `.glb` file. It has the skeleton, you can paint skin weights, and the weights you export are used as they are.

## 4. Import

```powershell
python tools/skin_tool/skin_tool.py texture --char 4 --png skin_work/char4/char4_texture.png          # the texture only
python tools/skin_tool/skin_tool.py import --char 4 --obj my_run.obj --kind run                       # a model
python tools/skin_tool/skin_tool.py import --char 4 --glb my_shop.glb --kind shop --texture my.png    # a model and a texture
```

* **Weights from an `.obj`:** an `.obj` has no skeleton, so each vertex takes the weights of the nearest vertices of the previous model. Unmoved vertices keep
  theirs exactly; new geometry takes those of its surroundings.
* **Two models:** without `--kind`, the same file replaces both. Because the two meshes differ, usually make your change in each and import them separately.
* **Limits:** at most 4 joints per vertex and 65,535 vertices. The original's baked shading is kept if the number of vertices is unchanged.

## Undo

```powershell
python tools/skin_tool/skin_tool.py reset --char 4 --yes
```

removes your changes to that character.

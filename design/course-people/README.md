# Course characters

Open `CoursePeople.blend` in Blender 5.3 and use Material Preview to see the clothing and skin colours. The eight characters are already posed. Their object locations spread them out for inspection. The game uses each mesh's local coordinates, with X forward and Z up.

The two standing golfers have separate head meshes. Their origins are at the neck joints, which lets the game turn their heads independently. If the neck positions change, copy the pivot values printed by the Blender build into `FOTGScenery::BuildGroups` in `OTGCourseActivity.cpp`.

The game reads the GLBs under `unreal/OpenTeeGolf/CoursePeople` through its existing glTF reader. Each file needs positions, smooth normals, triangle indices and linear vertex colours in COLOR_0. Clothes, equipment and skin share one vertex colour layer. Rider poses are relative to the vehicle origin. Standing poses start at ground level.

To regenerate the scene and all eight GLBs from the project root, run this command in a fresh session. This overwrites the generated files, so save hand edits separately first.

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe' --background --factory-startup --python-exit-code 1 --python design/course-people/build.py
```

The face and neck geometry uses [MakeHuman hm08](https://github.com/makehumancommunity/makehuman/blob/master/makehuman/data/3dobjs/base.obj) and four [macrodetail targets](https://github.com/makehumancommunity/makehuman/tree/master/makehuman/data/targets/macrodetails). The source files retain the original CC0 declarations and author credits. See the [MakeHuman asset FAQ](https://static.makehumancommunity.org/mpfb/faq/can_i_sell_models.html).

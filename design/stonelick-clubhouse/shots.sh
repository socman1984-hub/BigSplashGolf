# every view, two Blenders at a time
B="/c/Program Files/Blender Foundation/Blender 5.3/blender.exe"; W="$(cd "$(dirname "$0")" && pwd -W)"
one() { timeout 80 "$B" --background --factory-startup --python "$W/build_clubhouse.py" -- "$W/mod" "$W" --shots "$1" 2>&1 | grep -E "Error|error|BOX|File"; }
one p1,p2,p3 & one north,top,near & wait
python "$W/compare.py" "$W"

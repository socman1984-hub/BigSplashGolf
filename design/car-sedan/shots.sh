# pictures of the car: shots.sh <folder> <views> [<views>...]; one Blender for each set of views
[ -n "$MODDIR" ] && X=(--mod "$MODDIR" --save "$SAVE")
B="/c/Program Files/Blender Foundation/Blender 5.3/blender.exe"; O="$1"; shift; D="$(cd "$(dirname "$0")" && pwd -W)"
for v in "$@"; do timeout 110 "$B" --background --factory-startup --python "$D/build_car.py" -- "$O" --body "${BODY:-sedan}" --shots "$v" "${X[@]}" 2>&1 | grep -E "Error|error|File \"|line |CAR|EMPTY|MADE|^   [a-z]+ [0-9]+$" & done; wait

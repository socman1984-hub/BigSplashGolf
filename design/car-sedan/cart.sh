# pictures of the golf cart: cart.sh <folder> <views> [more options]
O="$1"; V="$2"; shift 2; D="$(cd "$(dirname "$0")" && pwd -W)"
timeout 110 "/c/Program Files/Blender Foundation/Blender 5.3/blender.exe" --background --factory-startup --python "$D/build_cart.py" -- "$O" --shots "$V" "$@" 2>&1 | grep -E "Error|error|File \"|line |CAR|EMPTY|GAME|^   [a-z]+ [0-9]+$"

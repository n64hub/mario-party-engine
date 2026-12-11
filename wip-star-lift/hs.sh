# usage: bash hs.sh <dump name> <sheet.mjs args after frames.bin...>   runs sheet.mjs on helga in the frame-dump image
d=$1; shift
ssh helga "T=~/rush2049/17968689046010000-tools; I=\$(docker image ls frame-dump --format '{{.Repository}}:{{.Tag}}' | head -1); docker run --rm --user \$(id -u):\$(id -g) -v \$T:/t -v \$T/ops:/ops -v ~/rush2049/frame-dumps/c17968689046010000-$d:/w \$I node /t/t/sheet.mjs /w/out/main/dump/frames.bin $*"

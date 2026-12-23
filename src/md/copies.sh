#!/bin/sh
# copies.sh DIR NM OBJCOPY [PREFIX]: the Mega Drive several times in the program (mdecho.h). The object files of src/md in DIR
# (a new folder; their names start with PREFIX) are copied as mc1_, mc2_..., each name they define changed the same way: each
# copy has its own variables and calls its own functions. mdecho.o, which uses the copies, is not one of them.
set -e
dir=${1:?} nm=${2:?} oc=${3:?} pre=$4
"$nm" -g --defined-only "$dir/$pre"*.o | awk 'NF==3 {print $3}' | sort -u | grep -v '^mde_' > "$dir/names.txt"
set -- "$dir/$pre"*.o
for k in 1 2 3 4 5; do
    awk -v k=$k '{print $1 " mc" k "_" $1}' "$dir/names.txt" > "$dir/names$k.txt"
    for f in "$@"; do
        b=$(basename "$f")
        [ "$b" = "${pre}mdecho.o" ] || "$oc" --redefine-syms="$dir/names$k.txt" "$f" "$dir/mc${k}_$b"
    done
done

#!/bin/sh
# 実際の JoSIM で、書き直す前の MarginX と同じマージンになることを確かめる。
# jtl_legacy.cir は、旧版が実際に計算していた回路（シャント抵抗と波形の書き換え後）。
marginx=$1
source=$2
command -v "${MARGINX_JOSIM:-josim}" > /dev/null || exit 77

work=$(mktemp -d) || exit 1
trap 'rm -rf "$work"' EXIT
cp "$source"/tests/data/jtl_legacy.* "$source"/test_circuits/test_JTL.* "$work" || exit 1
cd "$work" || exit 1
failed=0
expect() { # 名前 下限 上限
    awk -F, -v name="$1" -v low="$2" -v high="$3" '
        { gsub(/ /, "", $1) }
        $1 == name { found = 1; ok = ($2 - low)^2 < 0.01 && ($3 - high)^2 < 0.01; print name, $2, $3 }
        END { exit !(found && ok) }' result_jtl_legacy.csv || { echo "$1: expected $2 $3"; failed=1; }
}

"$marginx" margin jtl_legacy > /dev/null || exit 1
expect J01 -99.90 100
expect J02 -99.90 94.43
expect RB01 -99.61 100
expect RB02 -99.22 100
expect IB01 -99.90 93.55

"$marginx" check test_JTL || failed=1

# 同じシードなら、並列数によらず同じ回路になる
for jobs in 1 8; do
    "$marginx" optimize test_JTL --seed 1 --iterations 5 --samples 20 --jobs $jobs -o "out$jobs" > /dev/null 2>&1 || failed=1
done
cmp out1.cir out8.cir || failed=1
exit $failed

#!/bin/sh
# Tests the dongle part. Usage:
#   sh test/run.sh                                 on the PC only
#   sh test/run.sh <root> [prebuilt]               also in the emulator; <root> = the original system
#                                                  unpacked from your own backup (docs/build.md)
# The emulator tests need qemu-mipsel (or QEMU=/path/to/it) and bubblewrap, and "build.py test" first.
# They run sealed off and without network.
set -e
cd "$(dirname "$0")"
here=$(cd .. && pwd); built=$here/${2:-build}; bad=0
python3 gen.py
python3 test_patch.py
gcc -Wall -Wextra -g -fsanitize=address,undefined -o build/pc_test pc_test.c && build/pc_test
gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -o build/hudlinkd_pc ../hudlinkd.c
link() { echo "== helper: $1"; w=$(mktemp -d); shift; timeout 100 python3 test_link.py "$w" "$@" || bad=1; rm -r "$w"; }
link "PC" build/hudlinkd_pc
if [ -n "$1" ]; then
	root=$(cd "$1" && pwd); QEMU=$(command -v "${QEMU:-qemu-mipsel}")
	link "emulator" "$QEMU" "$built/hudlinkd"
	case "$QEMU" in /usr/bin/*) QEMU=/usr/hostbin/${QEMU#/usr/bin/} ;; esac; export QEMU
	# /usr/bin and /usr/data are free for stand-ins, the PC's own programs are in /usr/hostbin
	sandbox() {
		bwrap --unshare-all --die-with-parent --ro-bind "$HOME" "$HOME" --tmpfs /usr --dir /usr/bin --bind "$t/data" /usr/data \
			--ro-bind /usr/bin /usr/hostbin --ro-bind /usr/lib /usr/lib --ro-bind /usr/lib64 /usr/lib64 \
			--symlink usr/hostbin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 --setenv PATH /usr/hostbin \
			--ro-bind /etc /etc --proc /proc --dev /dev --perms 1777 --tmpfs /tmp --ro-bind "$t/program" /usr/bin/sdDongle \
			--ro-bind "$here" /src --ro-bind "$built" /build --ro-bind "$root" /root_stock sh "$@"
	}
	one() {
		t=$(mktemp -d); mkdir -p "$t/data/lib" "$t/data/log"
		printf '#!/bin/sh\necho "program, preload=$LD_PRELOAD"\n' > "$t/program"
		printf '#!/bin/sh\necho "helper $*" >> /tmp/started\n' > "$t/data/lib/hudlinkd"
		chmod +x "$t/program" "$t/data/lib/hudlinkd"
		r=0; sandbox "$@" > "$t/out" 2>&1 || r=1
		echo "== $*"; cat "$t/out"; rm -r "$t"; return $r
	}
	# all at the same time; the start script needs about a minute
	pids=
	for m in normal own refuse off; do one /src/test/emulator_test.sh $m & pids="$pids $!"; done
	for m in short off junk; do one /src/test/start_test.sh $m & pids="$pids $!"; done
	for p in $pids; do wait $p || bad=1; done
fi
[ $bad = 0 ] && echo "all dongle tests passed" || echo "SOME TESTS FAILED"
exit $bad

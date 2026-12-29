# The start script in the dongle's own shell (emulated), with a stand-in for the program at
# /usr/bin/sdDongle that prints "program, preload=$LD_PRELOAD" and one for the helper in
# /usr/data/lib that adds "helper $*" to /tmp/started. $1 = case; each one has its own sandbox, so
# that the one-minute timer of one start cannot set back the count of another case.
mkdir /tmp/r /tmp/bin; ln -s /root_stock/lib /tmp/r/lib
go() { env -u LANG LC_ALL=C "$QEMU" -L /tmp/r /root_stock/bin/busybox sh /src/sdDongle 2> /dev/null; }
rm -f /usr/data/lib/starts; bad=0
want() { got=$(go); [ "$got" = "$1" ] && echo "ok    $2" || { echo "FAIL  $2: '$got'"; bad=1; }; }
L=/tmp/lib/libhudlog.so
count() { [ "$(cat /usr/data/lib/starts)" = "$1" ] && echo "ok    $2" || { echo "FAIL  $2: $(cat /usr/data/lib/starts)"; bad=1; }; }
case "$1" in
short)
	for i in 1 2 3 4 5 6 7 8; do want "program, preload=$L" "short start $i: add-on on"; done
	want "program, preload=" "start 9: add-on off"
	want "program, preload=" "start 10: still off"
	sleep 1; [ "$(cat /tmp/started)" = "$(yes "helper /tmp/hudlink 7200 /tmp/hudlinkd.txt" | head -8)" ] && echo "ok    helper started eight times: not with the add-on off" || { echo "FAIL  helper: $(cat /tmp/started)"; bad=1; }
	[ -f /usr/data/log/hudlinkd.txt ] && [ ! -L /usr/data/log/hudlinkd.txt ] && echo "ok    ordinary file for the download" || bad=1 ;;
off)
	echo 8 > /usr/data/lib/starts; want "program, preload=" "switched off"
	sleep 55; count 8 "off: count kept for 55 s"
	sleep 6; count 0 "off: count back to 0 after a minute"
	want "program, preload=$L" "next start: add-on on again" ;;
junk)
	echo junk > /usr/data/lib/starts; want "program, preload=$L" "damaged count file"
	count 1 "count written"
	sleep 61; count 0 "count back to 0 after a minute" ;;
esac
exit $bad

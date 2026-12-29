# Inside the sandbox of run.sh: the add-on in the original program, with a fake iPhone.
# $1 = normal, own (the car shows turns itself), refuse (the iPhone refuses), off (without the add-on)
p=/build/libhudlog.so:/src/test/build/fake.so; [ "$1" = off ] && p=/src/test/build/fake.so
timeout 30 "$QEMU" -L /root_stock -E LD_LIBRARY_PATH=/usr/xlib:/usr/lib:/lib -E HUDTEST=$1 -E LD_PRELOAD=$p \
	/root_stock/usr/bin/sdDongle > /tmp/out.txt 2>&1
e=$?
grep -aE "^(ok|FAIL)|also got|SIGBUS|: passed|FAILED" /tmp/out.txt
[ $e = 0 ] || tail -3 /tmp/out.txt
exit $e

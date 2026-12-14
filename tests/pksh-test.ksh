# native shell smoke, no writable temporary files needed
test "$PKSH_VERSION" = "pksh 7.9 (Project9)" || exit 6
x=7
f() { echo $((x+2)); }
test "$(f)" = 9 || exit 1
test -r /hello || exit 2
/bin/echo native-pksh | /bin/cat
false
test $? = 1 || exit 3
cd /etc || exit 4
test "$(pwd)" = /etc || exit 5
exit 0

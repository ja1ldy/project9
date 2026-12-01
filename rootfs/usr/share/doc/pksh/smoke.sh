# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
# run in a writable directory on a disposable test root
umask 077
scratch=pksh-smoke-$$
mkdir "$scratch" || exit 1
cd "$scratch" || exit 1

v=$(printf 'alpha\n\n')
test "$v" = alpha || exit 2
test "$(echo "$(echo nested)")" = nested || exit 3
test "$(echo 'a)b')" = 'a)b' || exit 4
v=$(false)
test "$?" = 1 || exit 5
echo "$(echo once >> count; echo once)" > result
test "$(cat count)" = once || exit 6
test "$(cat result)" = once || exit 7
v='a b'
set -- $v
test "$#" = 2 || exit 8
set -- 'a b' '' c
test "$#" = 3 || exit 9
test "$(printf '<%s>' "$@")" = '<a b><><c>' || exit 10
shift 2
test "$1" = c || exit 11
IFS=,
v=',a,,b,'
set -- $v
test "$#" = 4 || exit 12
test "$1" = '' || exit 13
test "$3" = '' || exit 14
unset IFS
: > b.txt
: > a.txt
: > .hidden.txt
test "$(printf '%s ' *.txt)" = 'a.txt b.txt ' || exit 15
test "$(echo [ab].txt)" = 'a.txt b.txt' || exit 16
set -f
test "$(echo *.txt)" = '*.txt' || exit 17
set +f
printf '  one  two  \n' > input
read v < input || exit 18
test "$v" = 'one  two' || exit 19
printf 'a\\b\n' > input
read -r v < input || exit 20
test "$v" = 'a\b' || exit 21
false &
wait "$!"
test "$?" = 1 || exit 22
: > other 2>/no-such-pksh-directory/file
test "$?" = 1 || exit 23
test "$(printf 'pipe\n' | cat)" = pipe || exit 24
rm count result b.txt a.txt .hidden.txt input other || exit 25
cd .. || exit 26
rmdir "$scratch" || exit 27
echo 'PKSH SMOKE TESTS PASSED'

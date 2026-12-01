# Project9 contributions are under ISC
set -e
fail() { print -u2 -- "oksh smoke failed: $*"; exit 1; }
if [[ $(uname -s) = Project9 ]]; then
  defaults=$(/bin/env -i /bin/pksh -c /bin/env)
  user=$(whoami)
  for entry in TERM=project9 "USER=$user" "LOGNAME=$user" SHELL=/bin/pksh; do
    print -r -- "$defaults" | grep "^$entry\$" >/dev/null || fail "missing exported default $entry"
  done
  print -r -- "$defaults" | grep '^HOME=/' >/dev/null || fail "missing exported home"
  /bin/env -i TERM=xterm /bin/pksh -c /bin/env | grep '^TERM=xterm$' >/dev/null ||
    fail "inherited terminal type"
fi
set -- a b c d e f g h i ten
[[ ${10} = ten && $# = 10 ]] || fail positional
shift 2
[[ $1 = c && $# = 8 ]] || fail shift
function sum { typeset -i n=0; for x in "$@"; do (( n += x )); done; print $n; }
[[ $(sum 2 3 4) = 9 ]] || fail function
set -A words red green blue
[[ ${words[1]} = green ]] || fail array
[[ $((2 + 3 * 4)) = 14 ]] || fail arithmetic
[[ abc123 = +([[:alnum:]]) ]] || fail pattern
case xyz in x*) ;; *) fail case ;; esac
[[ $(print -r -- 'hello world' | cat) = 'hello world' ]] || fail pipeline
[[ $(cat <<'END'
$literal
END
) = '$literal' ]] || fail heredoc
[[ $( ( print subshell ) ) = subshell ]] || fail subshell
f() { return 7; }
if f; then fail status; else [[ $? = 7 ]] || fail status; fi
trap 'caught=yes' USR1
kill -USR1 $$
[[ $caught = yes ]] || fail trap
( exit 9 ) &
p=$!
if wait "$p"; then fail wait; else [[ $? = 9 ]] || fail wait; fi
unalias -a
alias demo='print alias-ok'
[[ $(eval demo) = alias-ok ]] || fail alias
print 'oksh scripting smoke passed'

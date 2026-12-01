# Project9 interactive oksh settings.
#
# EDITOR and VISUAL remain vi for full-screen editors.  Use Emacs line
# editing in pksh so standard terminal cursor keys recall command history.
if [ -n "$OKSH_VERSION" ]; then
  set -o emacs
fi

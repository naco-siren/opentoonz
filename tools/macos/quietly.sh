# On a Mac that somebody works at, what this shell starts from here on gives way
# to everything else: background priority for the processor and the disk.
# Sourced, not run. Not where CI is set; NT_LOUD=1 leaves it as it is.
if [ "$(uname)" = Darwin ] && [ -z "${CI:-}" ] && [ -z "${NT_LOUD:-}" ]; then
  renice 20 $$ > /dev/null 2>&1 || true
  taskpolicy -b -p $$ 2> /dev/null || true
fi

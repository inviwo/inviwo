set pagination off
set print thread-events off
set print pretty on
set print elements 20
set width 0

run

# Preserve the test's exit status, including ordinary test failures.
if !$_isvoid($_exitcode)
    quit $_exitcode
end

echo \n========== Stopped thread ==========\n
bt

# Remove this group if local variables may contain secrets.
echo \n::group::Stopped thread with local variables\n
bt full
echo \n::endgroup::\n

echo \n::group::All threads\n
thread apply all -c bt
echo \n::endgroup::\n

quit 1

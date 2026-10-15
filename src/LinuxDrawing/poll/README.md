# Absolute Trackpad Polling (Linux)

Unfortunately, Linux doesn't have a syscall utility
for tapping into the raw trackpad input, so you need
to read files in /dev/input, which require
permissions to do so. We could make you run the
command with sudo every time you want to run it, but
that is such a horribly bad idea that it isn't worth
considering. We could also make the command be a
setgid binary with the group set to the input group
meaning that if there are any vulnerabilities in the
application, you just get direct access to all inputs
(keylogger, other fun things). So, the final option
is to use a separate program that has a setgid binary
that only handles reading the raw inputs and passes
it along to the main application. This is what the
program in this folder implements, and the root cmake
listing does add this folder as a subdirectory to
do the program compilation. It does require sudo to
do the proper setgid things.

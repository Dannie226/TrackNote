# Updates to the source code

I am doing two major updates to the sourcecode of OpenSSL.

1) I am removing many unnecessary files for building the source code
2) I am adding a CMakeLists.txt file so that way this can be built
using CMake.
3) I updated the configdata.pm.in slightly to stop trying to add stuff
to the apps directory. It simply isn't needed.

This is not intended to be a full resource for building OpenSSL,
go to the base repo for that. I am simply trying to
cut down on the size of the folder that gets pushed to github becase
this gets vendored into the project.
I am leaving most of the licensing info because I don't personally feel
like being sued at this point in time...

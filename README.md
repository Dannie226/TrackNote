# TrackNote

## Installation

- **macOS:** see [Installing TrackNote on macOS](documents/install_macos.md)

- **Linux:** Run the following commands in a folder of your
choice
```bash
git clone https://github.com/Dannie226/TrackNote.git
cd TrackNote
mkdir build
cd build
cmake -S .. -DTRACKNOTE_INSTALL=ON -DCMAKE_BUILD_TYPE=Release
make
sudo make install
```
The first ```make``` command will ask for a sudo password so that way
it can set up the proper permissions on the trackpad polling. It is
recommended to pass in some ```-j``` parameter to the make call because
the app takes a while to build otherwise. Either that, or skip the tests
by just building the ```TrackNote``` target.

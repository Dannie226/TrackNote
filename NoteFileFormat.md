# TrackNote Note File Format

This is a document detailing the file format that the notes are stored in.<br>
<br>
File Format General Info
1) All numbers are stored in Little Endian byte order
2) Unless otherwise stated, all offsets are offsets within it's
segment's data buffer.
3) Magic numbers are all stored as 32-bit unsigned integers (In little endian,
meaning that if you look at the file in a text editor, you will see NKRT at the
beginning of the file)
4) All offsets and lengths are 64-bit unsigned integers
5) Unless otherwise stated, offsets and lengths detail numbers of bytes
6) double means an IEEE 754 double precision floating point number
7) A color is a set of 4 bytes storing the red, green, blue, and
alpha components of a color, in that order
8) A vector is a pair of doubles that holds an x and a y, in that
order. Sometimes this is also interpreted as a width and a height,
but still stored in that order
9) If a length is not explicitly denoted, that means it isn't stored

Note: If a segment says it holds only an array, it is not required to give the
length of the array because you can loop until you have read the full data
segment, and so all the segments that store only an array do not do this.

## Magic
As with most binary file formats, this file has a magic
number right at the start that is 0x54524B4E (TRKN).<br>
There is also a 32-bit number at the start of the file
format denoting the version of the file format. This document
lays out format 1. Because this is the first version, no
previous exists.<br>
The repository will keep the previous version of the file
format, and the note app will have a reader capable of reading
the previous file format. It will always write out files in the
new format. If you don't want that behavior, create a fork, and
add more writers. They will exist in the history.


## Segments

The file's magic number is followed by a number of segments,
each of which will have their own magic number, detailed in
their section of the file format. This is then followed by a
number detailing the length (len) in bytes of the data stored
in this segment. After that, there is a buffer of len bytes.
This is the buffer that offsets are relative to unless stated
otherwise.

### Directory Segment

This segment has a magic number of 0x54524B44 (TRKD), and details
offsets for where you can find the relevant other segments in the
file. For this segment, all offsets are offsets within the file
itself, not within this segments data buffer. This segment is also
guaranteed to be immediately after the file magic and the 32-bit version
number, with no padding, so its magic is at byte 8 and its entries start at
byte 20<br>

This stores an array of the following data:
1) The magic number of the segment this entry points to
2) The offset of the segment within the file

Notes:<br>
 - The directory segment does not always hold an entry for itself, as one does not
need to search the file to find the directory segment (Specifically, it is not invalid for
the directory to hold an entry for itself, but it is not required that the directory
hold an entry for itself).
 - An offset of 0-4 is invalid because that points to the file itself
 - The data at the offset in the file detailed by the entry must have
 the magic number of the entry

### Metadata Segment

This segment has a magic number of 0x54524B4D (TRKM), and just
holds a buffer of data that can be anything. The format here doesn't
state any specific format for the metadata, it can be application specific.
It is recommended that if you do store application specific metadata in the
file, you have a magic number denoting your metadata so that other applications
reading the file don't try to parse the metadata.

### Indexing Segment

This segment has a magic number of 0x54524B49 (TRKI), and details
indexing information about the file. This stores a list of keywords
that can be used for tagging files, or storing other metadata about
what is stored within the files.<br>

This stores an array of the following data:
1) length of the index string
2) a single byte for saying what kind of information is stored within the string (0=tag,
1=handwriting parsed metadata)
3) A UTF-8 encoded string

### Tree Segment

This segment has a magic number of 0x54524B54 (TRKT), and holds the
information about the undo tree stored within the note.<br>

An action is stored as the following:<br>
1) The data detailing the action itself. This is layed out in further sections
2) A 64-bit index detailing which child is the active child in the tree. If the
active index is equal to the number of children, that means tree traversal for
returning to the saved state can be stopped.
3) A 64-bit index detailing which child is the child to be redone to. This is
saved so if an undo happens, that can be recovered
4) A length detailing the number of children this node has
5) A list of the offsets at which you can find the information for the child
actions

Notes:
1) The tree has an action at the start of the data, provided it has data.
2) It is invalid for a node to point at itself or any of it's parents
3) The root of the tree is always an empty action (allows for multiple
different histories that start from nothing)

#### Actions

Actions are stored in the tree using a 16-bit unsigned integer
detailing the type of action it is and have a 64-bit id associated
with them. When doing a creation action, you should get a new id,
and set that with the action when inserting it into the undo tree.
From then on, you can associate movements, resizing, deletion, etc.
with that item id.<br>
Actions can also be on a page, and a layer within a page. These are
stored.<br>
The action is stored as the action number then the item id, then
the page number, then the layer number. These are not explicitly
laid out in the following sections, except to detail what the
action number is.

##### Empty Action

An empty action is stored in the following way:
1) Action number of 0
2) Item id is always 0

##### Stroke Action

A stroke creation is stored in the following way:
1) Action number of 1
2) An offset into the stroke data detailing where the start of the
stroke data is
3) A length detailing the number of points that is included in the
stroke
4) A double detailing the width of the stroke
5) A color detailing the color of the stroke
6) A byte detailing the type of the stroke (0 = pen, 1 = pencil,
2 = brush, 3 = highlighter)

##### Box Action

A box creation action is stored in the following way:
1) Action number of 2
2) A vector detailing the position of the box center
3) A vector detailing the size of the box

##### Ellipse Action

An ellipse creation action is stored in the following way:
1) Action number of 3
2) A vector detailing the position of the ellipse center
3) A vector detailing the size of the ellipse

##### Move Action

A move action is stored in the following way:
1) Action number of 4
2) A vector detailing how much the position changed

The item id links the move action to the thing being moved

##### Resize Action

A resize action is stored in the following way:
1) Action number of 5
2) A vector detailing how much the size changed

The item id links the resize action to the thing being resized

##### Recolor Action

A recolor action is stored in the following way:
1) Action number of 6
2) A color detailing the previous color of the item
3) A color detailing the current color of the item

The item id links the recolor action to the thing being recolored

##### Delete Action

A delete action is stored in the following way:
1) Action number of 7

The item id links the delete action to the thing being deleted

##### Group Action

A group action is stored in the following way:
1) Action number of 8
2) Item id is always 0
3) A number of actions in the group
4) A list of actions that the group contains

A group action is used to group together actions that happen together
(for example, moving multiple things in a select).

##### Text Box Action

A text box change is stored in the following way:
1) Action number of 10
2) The text box before the change
3) The text box after the change

Each text box is stored as:
1) A vector detailing the position of its top left
2) A double detailing the width its text wraps at
3) A double detailing its font size
4) A byte that is 1 if it was resized, and 0 if it fits its text
5) A 64-bit length, then that many bytes of its Markdown text

Empty text means there is no box, so adding a text box has an empty
box before, and removing one has an empty box after. The item id links
the change to the text box, and the page number says which page it is on


### Asset Segment

This segment has a magic number of 0x54524B41 (TRKA), and holds the
information about assets imported into the note. In theory, this
can be any information, so the storage of the asset information is
not detailed here.<br>

An asset header stores the following:
1) A length of the name of the asset
2) The UTF-8 encoded name of the asset
3) 16-bit unsigned integer denoting the type of asset stored
4) An offset where you can find the asset
5) The length of the asset data

The asset segment stores the following:
1) A length detailing how many asset headers are stored
2) A list of asset headers
3) All the asset data

Notes:<br>
 -  It is invalid for an asset header to point within the header block
for it's data.
 - It is invalid for a user supplied asset to have the name of "TrackNote_StrokeData"

#### Stroke Asset

This is a special asset that stores the stroke data for the note
to be used for rendering.
It will be stored in the following way:
1) Asset name will be "TrackNote_StrokeData"
2) Asset type will be 0
3) The asset data will be a list of pairs of doubles for x and y
coordinates of the stroke points

#### Canvas Layout Asset

The optional asset named `TrackNote_CanvasLayout` uses asset type 1. It
keeps page and layer order, empty pages and layers, layer visibility, and
the locations of strokes and text boxes. The undo tree still stores the
content and history. Readers without this asset can reconstruct the
canvas from the undo tree.

All IDs and counts below are unsigned 64-bit integers unless specified
otherwise. The data contains:

1. Page count, followed by each page in display order.
2. For each page, its ID and layer count, followed by its layers in
   bottom-to-top order. Each layer contains its ID, a length-prefixed
   UTF-8 name, a one-byte visibility flag, and a counted list of stroke IDs.
3. After each page's layers, a counted list of that page's text box IDs.
4. After all pages, a count and list of undo item locations. Each entry
   contains the item ID, the page index plus one, and the layer index
   plus two. The last two fields are unsigned 32-bit integers. A page
   value of zero or a layer value of one marks a deleted location.
   A layer value of zero identifies a text box.

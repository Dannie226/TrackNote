# Prompts from Daniel Quednow

## Note copy UI
Daniel:
I need you to implement in the client code the note copy functionality. The server already has an implementation of the copy code, and for this, I have it owned to root, so you cannot edit anything in those folders. You can still read them, just not write to them. All I want you to do is implement the note copy endpoints on the client, and add UI for performing the note copy. With that out of the way, make a plan for how you will go about changing the client code

Codex:
I’ll inspect the server’s copy API and the client’s note UI, then plan the client changes. I’ll only read the server files.
The server has three copy endpoints: owned notes, shared notes, and public notes. Each creates a new note in the signed-in user’s cloud account and returns an empty success response.
The desktop client already lists cloud and shared notes, but has no way to open a public note link. Copying a local note that also exists in the cloud would copy the server’s saved version, so I’ll make that clear in the UI

Codex Questions (Daniel Answer):
How should users access public-note copying in the desktop client? The user should paste the public link or the public id.
Should this feature also copy notes that have never been uploaded? Yes, it should keep them local only. If it is on the cloud, copy it on the cloud, if it is local, keep it local.
What should happen after a copy succeeds? Reload the library page to show the new note.
For a note that exists locally and in the cloud, which copy actions should it's menu offer? Both a local copy and a cloud copy option.
When copying a local note that is open with unsaved edits, what should be copied? The last saved file should be copied. No unsaved edits.

Codex:
I’ll offer both local and cloud copy actions when a note exists in both places. Local copies will use the last saved file without uploading anything. Cloud copies will appear in My Cloud after a refresh, and a separate library action will accept a public link or ID.
I’m checking the existing file import and naming code so local copies preserve the note’s contents and reject names that are already taken.

Proposed Plan

# Client note copying

## Summary

Implement all three server copy endpoints in the desktop client, add library UI for copying cloud/shared/public notes, and support local copies without uploading. Leave server files unchanged.

## Implementation

- Add CopyOwnedNote, CopySharedNote, and CopyPublicNote helpers to the client account layer. POST JSON matching the existing contracts:
  - /notes/copy_owned: file_name, copy_name
  - /notes/copy_shared: file_name, owner, copy_name
  - /notes/copy_public: public_id, copy_name
- Follow existing helpers’ conventions: require sign-in, serialize with the JSON library, accept HTTP 200 with an empty body, and return readable network/server errors.
- Add Library::CopyLocalNote backed by the note-source interface. Copy the last saved content, including drawing history, tags, and comments. Give the copy its destination title, current ownership and creation time; reset favorite/opened state. Reject existing destinations and preserve the original.
- Reuse existing note-file reading/writing and safe-path validation. Disable copying for built-in sample notes.

## UI and behavior

- Add actions to the existing menu used by both library cards and rows:
  - Copy on this computer… for disk notes, including local-only notes.
  - Copy in cloud… for owned cloud notes and notes shared with the user, including viewers.
  - Offer both actions when a note exists locally and in the cloud.
- Add Copy public note… to the library header. Accept a public ID or a link matching the existing https://tracknoteapp.com/public/<id> format.
- Use a shared copy dialog with source/destination details, a name field, Copy/Cancel buttons, progress, and inline errors. Explain that local copies use the last saved file and cloud copies use the server version.
- Default to <original title> (copy); use Public note (copy) for public imports. Append .trkn internally. Keep local and owned-cloud copies in their source folder; place shared/public copies at the cloud root.
- Validate names using existing safe-note rules. Reject known local/cloud destination collisions and suggest a numbered default when needed. Never overwrite.
- Run cloud requests asynchronously and prevent duplicate submissions. On success, refresh and display My Cloud with filters cleared. If refreshing fails, report that copying succeeded and allow refreshing without repeating the copy.
- After a local copy, show its folder in All Notes with filters cleared. Do not automatically open it.
- Capture request values before asynchronous work and discard completion results belonging to a previous signed-in session.

## Validation

- Extend client tests for all endpoint paths, exact JSON fields, escaping, signed-out behavior, network failures, and non-200 responses.
- Test local copies for preserved content/history/comments/tags, independent files, reset metadata, destination collisions, invalid names, and read/write failures.
- Test public-link parsing and copy destination naming.
- Build the client and run the relevant account/library tests.
- Manually verify grid and list menus, local-only copying while signed out, both actions for synced notes, shared viewer copying, public imports, progress/errors, and successful library refresh.

## Defaults and boundaries

- Local copying never uploads or saves changes to the original.
- Cloud copying creates an independent note in the signed-in user’s account; existing sharing permissions and public links are not recreated.
- Keep server responses and limitations as implemented; make no server or web-viewer changes.

Daniel:
The only thing I will ask you to do is change the copy name from appending (copy) to prepending Copy of. However, keep that as a default and let the user still add something else if they so desire.

Codex:
Proposed Plan
 
 
# Client note copying

## Summary

Implement all three server copy endpoints in the desktop client, add library UI for copying cloud/shared/public notes, and support local copies without uploading. Leave server files unchanged.

## Implementation

- Add CopyOwnedNote, CopySharedNote, and CopyPublicNote helpers using the existing POST contracts:
  - /notes/copy_owned: file_name, copy_name
  - /notes/copy_shared: file_name, owner, copy_name
  - /notes/copy_public: public_id, copy_name
- Follow existing sign-in, JSON serialization, and error-handling conventions. Accept HTTP 200 with an empty body.
- Add local copying through the library and note-source interfaces. Preserve saved content, drawing history, tags, and comments; set the destination title, current ownership and creation time; reset favorite/opened state.
- Reuse existing note-file handling and safe-path validation. Reject existing destinations, preserve the original, and disable copying for built-in samples.

## UI and behavior

- Add Copy on this computer… for disk notes and Copy in cloud… for owned cloud notes and shared notes, including viewers. Offer both when available.
- Add Copy public note… to the library header, accepting a public ID or the existing public-link format.
- Use a copy dialog with an editable name, source/destination details, Copy/Cancel buttons, progress, and inline errors.
- Default the editable name to Copy of <original title>, or Copy of Public note for public imports. Users can replace the entire name. For collisions, suggest Copy of <original title> 2, then increment the number. Append .trkn internally.
- Keep local and owned-cloud copies in their source folder; place shared/public copies at the cloud root. Validate names and reject known destination collisions without overwriting.
- Explain that local copying uses the last saved file and cloud copying uses the server version.
- Run cloud requests asynchronously and prevent duplicate submissions. After success, refresh and display My Cloud with filters cleared. Distinguish refresh failures from copy failures so retrying refresh does not repeat the copy.
- After local copying, show the destination folder in All Notes with filters cleared; do not automatically open it.
- Capture request values before asynchronous work and discard results belonging to a previous signed-in session.

## Validation

- Test endpoint paths, JSON fields and escaping, signed-out behavior, network failures, and non-200 responses.
- Test local content preservation, independent files, metadata resets, collisions, invalid names, and read/write failures.
- Test public-link parsing, Copy of defaults, numbered collision suggestions, and custom destination names.
- Build the client, run relevant account/library tests, and manually verify grid/list menus, signed-out local copying, shared viewer copying, public imports, progress/errors, and library refresh.

## Defaults and boundaries

- Local copying never uploads or saves changes to the original.
- Cloud copies belong to the signed-in user; existing sharing permissions and public links are not recreated.
- Make no server or web-viewer changes.

Daniel:
Implement the plan

Codex:
I’ll implement the client endpoints, local copying, and library dialogs with editable “Copy of …” defaults, then build and run the relevant tests.
The copy helpers and dialogs are in place. Local copying reads the saved file and writes a separate note without touching the open editor. Cloud copying uses the three existing server routes.
I’m adding tests for request payloads, public-link parsing, and local content preservation, then checking the full build.
The client build has compiled the new library UI successfully. The all-target build hit an existing Linux input helper that runs sudo; I’ve switched to building the application and relevant tests directly.
The local-copy tests now check that drawing history, tags, and comments survive the copy, and that duplicate or invalid destinations are rejected.
The application build and all four relevant test suites pass. I’m finishing the review of the header layout and refresh messages. Server files remain untouched; I haven’t exercised the UI against a live server.
Implemented local, cloud, shared, and public-note copying, with editable “Copy of …” defaults. Server files are unchanged.
TrackNote builds successfully, and all four relevant test suites pass. Live UI/server testing wasn’t performed. The all-target build encounters an existing Linux helper requiring sudo.

Daniel:
I just built the linux polling helper, so you can continue running tests that you may need to do.

Codex:
I’ll retry the full build now that the polling helper is built, then run the complete test suite.
The full build now succeeds, and all 21 tests pass, including the note-copy tests. Live UI/server testing remains unverified.

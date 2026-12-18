7.	I need to work on making 
As a user, I would like to be able to have my notes be read outloud to me
#
Task Description
Estimated Time
Owner
1
Research text-to-speach
2 hrs
MT
2
Implement English-like correctness to existing handwriting conversion
2 hrs 
MT
3
Implement text-to-speach
2 hrs 
MT
4
Implement text-to-speach speed control
2 hr
MT 
Acceptance Criteria
Given a user converts their handwriting into plain text, there should be a reduction in read errors due to a form of auto correct on misread characters
Given a user presses a button, they should be able to have their notes read aloud to them
Given a user presses a button, they should be able to select speed options
Work as OS agnostic code.
[a version of the note read aloud code]

I tried to run the program now and it claims to be reading, but no sound gets made
[fixed read aloud code]

As a user, I would like to sync my notes to an audio file to read my notes while listening 
#
Task Description
Estimated Time
Owner
1
Set up audio recording
2 hrs 
MT
2
Create an overlay to pause new writing while listening to playback
1 hr
MT
3
Create a way to show the progression of notes at a given timestamp
3.5 hrs 
MT
4
Create a way to click on a given piece of writing and skip to that part of the recording 
3.5 hrs 
MT
Acceptance Criteria
Given that a user presses record, there should be an indication on the button that recording has began
Given that a user presses the button to stop recording, they should be given a scroll that allows them to play, pause, and fast forward/rewind through the recording
Given that a user fast forwards or rewinds to a specific point in the recording, they should be snapped to the piece of writing that was occurring at that timestamp
Given that a user clicks a button, then taps a piece of writing on the screen, the recording should snap to the timestamp of the recording associated with when the writing was done
which files do you need to see to help me make this user story happen
[back and forth asking for and giving the files as well as suggestion of using miniaudio library]

I have audio recording now, but the sync isn't quite right. When I try to use the tap writing to jump, it says "That wasn't written during the recording. Tap something that was written during the recording. When I try to use the "show writing as it was done" function it does not do anything other than prevent me from adding more writing
[An attempt at sync for the audio and writing]

[Screenshot of non-functional note page]
I just tried to run it. The build ran but I got this when I tried to open a note
[fixed version of the editorscreen code]
 


I’m having an issue where the model seemingly isn’t detecting anything. [screenshot and writing recognition code both pasted in]
[Explanation of why the reading wasn’t being done by the model and highlights of what needs to be fixed where. Coupled with a suggested addition of error codes to help figure out why the model wasn’t reading]

"Model says: Failed (code 1): The system cannot find the file C:\Users\mt917\Appdata\Local\Microsoft\WindowsApps\python.exe"
[back and forth about whether or not python and the necessary libraries have actually been downloaded and added to path before help rewriting the script to feed into the library]

Now the individual letters are working and have been thoroughly trained on 10-25 samples of each letter. I tried to get word processing up and running but it’s not reading right. I’ve given it ~100 samples to work from, but the reading is struggling with more than one letter being together. It needs to hit these targets The user should be able to get a page of their handwritten notes, in plain text and should be able to be processed and printed as plain text
•	The user can search through their notes in the plain text format
•	Given a page has no handwriting, when it is processed, then no text should be stored and no error should be shown
•	Given a page has markdown text written onto it, this should show up in the plain text file
•	Given two notes share a topic or keyword, when the user views one of them, then the other should be listed as a related note
[pasted code] 
[a fixed and working version of word reading code]

I’m now trying to take the handwriting processing code and turn it into a snap-to search. [pasted code of old implementation]
The user can search through their notes in the plain text format
Given a page has no handwriting, when it is processed, then no text should be stored and no error should be shown
Given a page has markdown text written onto it, this should show up in the plain text file
Given two notes share a topic or keyword, when the user views one of them, then the other should be listed as a related note 
Given the user lassos a handwritten expression, when they choose “Convert to LaTeX”, then the LaTeX for that expression should be produced
Given an expression was converted, then the result should appear on the canvas next to the handwriting
Given an expression was converted, then the user should be able to copy its LaTeX source
Given the handwriting cannot be recognized, when the user converts it, then an error should be shown and the handwriting kept
Given the user converted an expression, when they undo, then the conversions should be removed
The user should be able to press a button and pop up a menu with a textbox
The user should be able to write text into the textbox and have the camera snap to the first indexed instance of the key word/phrase typed in
The user should be able to easily spot the sought for key word/phrase due to an added highlight over the text. 
The user should be able to see a read out of the confidence levels of the matches. + looks similar to - and (division sign), so we should get returned confidence values
[working version of snap to search]

Now I’m trying to work on processing for LaTex. 20\frac{.}{.}4 latex is currently printing like this when i did 20 divided by 4
The latex needs to be generated on the canvas in the place of the lassoed handwriting as markdown text and needs to come back to the page when I hit Ctrl-Z
[pasted code]
[fixed working version of the latex conversion code]

-- PaperDIY 메모 하나를 메모 앱에 넣거나 고친다. notes_writer.py 가 osascript 로 부른다.
-- 인자: 폴더 이름, 메모 id(새로 만들면 ""), 본문 HTML 파일 경로(UTF-8).
-- 돌려줌: 메모 id 한 줄.
-- 폴더: iCloud 계정의 것을 먼저, 없으면 다른 계정에서 찾고, 어디에도 없으면 기본 계정에 만든다.
-- 고칠 메모가 그 폴더에 없으면(사용자가 지웠거나 옮겼으면) 새로 만든다. 메모를 지우지 않는다.
on run argv
	set folderName to item 1 of argv
	set noteId to item 2 of argv
	set htmlPath to item 3 of argv
	set html to read (POSIX file htmlPath) as «class utf8»
	tell application "Notes"
		set f to missing value
		try
			set f to folder folderName of account "iCloud"
		end try
		if f is missing value then
			repeat with a in accounts
				try
					set f to folder folderName of a
					exit repeat
				end try
			end repeat
		end if
		if f is missing value then
			set f to make new folder at default account with properties {name:folderName}
		end if
		if noteId is not "" then
			set found to (notes of f whose id is noteId)
			if (count of found) > 0 then
				set n to item 1 of found
				set body of n to html
				return id of n
			end if
		end if
		set n to make new note at f with properties {body:html}
		return id of n
	end tell
end run

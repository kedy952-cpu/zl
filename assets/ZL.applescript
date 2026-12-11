-- ZL: double-click a .zl file to run it in Terminal (built by install.sh)
on open theFiles
	repeat with f in theFiles
		my runFile(POSIX path of f)
	end repeat
end open

on run
	set f to choose file with prompt "Calistirilacak ZL dosyasini sec" of type {"org.zl-lang.source", "public.plain-text"}
	my runFile(POSIX path of f)
end run

on runFile(p)
	set d to do shell script "dirname " & quoted form of p
	set waitKey to "/bin/bash -c " & quoted form of "read -n 1 -s -r -p '[ZL] Kapatmak icin bir tusa bas...'"
	set c to "clear; cd " & quoted form of d & " && " & quoted form of "__ZL__" & " run " & quoted form of p & "; echo; " & waitKey & "; exit"
	tell application "Terminal"
		activate
		do script c
	end tell
end runFile

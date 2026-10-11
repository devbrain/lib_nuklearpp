# Chapter 13: dialogs
shot tutorial_13_dialogs 13-save-changes "click 300 200; wait 2; type Hello; wait 2; key Ctrl+N; wait 3" 0 0 720 480
shot tutorial_13_dialogs 13-rename "wait 3; key Alt+E; key R; wait 3; type Letter" 180 160 360 160
shot tutorial_13_dialogs 13-find "wait 3; key Ctrl+F; wait 3; type the; wait 2; key Enter; wait 2; key Enter; wait 3" 160 170 400 140
shot tutorial_13_dialogs 13-about "wait 3; key Alt+H; key A; wait 3" 180 150 360 180
# The selector opens in the current directory: a small one made for the picture
(
    build="$(cd "$build" && pwd)"
    mkdir -p "$tmp/letters/old"
    printf 'Dear Ada,\n' > "$tmp/letters/ada.txt"
    printf 'Dear Grace,\n' > "$tmp/letters/grace.txt"
    cd "$tmp/letters"
    shot tutorial_13_dialogs 13-open "wait 3; key Ctrl+O; wait 5" 72 22 576 436
)
